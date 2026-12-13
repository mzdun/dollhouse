// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <SDL3/SDL_video.h>
#include <dlfcn.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "font_lookup.hpp"
#include "system_font.hpp"

// Neither X11 nor Wayland knows a UI font; the desktop does. GNOME and KDE
// both tell it through the Settings interface of the XDG Desktop Portal,
// on the session bus, under X11 and Wayland alike. fontconfig turns the
// name into a file.
//
// Both libdbus and fontconfig are loaded on the first use, as SDL loads
// libdbus: nothing to build against, and without either of them, the UI
// keeps the font of its own. Both stay loaded until the process ends.
// fontconfig is asked through a configuration of its own, destroyed after
// the lookup: the global one would stay allocated until FcFini(), which
// is not for a library to call, and LeakSanitizer reports it.
namespace pyxel::sdl3 {
	namespace {
		template <typename Function>
		bool load(void* library, char const* name, Function*& function) {
			function = reinterpret_cast<Function*>(dlsym(library, name));
			return function != nullptr;
		}

		// ===================================================================
		// libdbus, the parts of its ABI used here (dbus/dbus-*.h)

		struct DBusConnection;
		struct DBusMessage;
		using dbus_bool_t = std::uint32_t;

		struct DBusError {
			char const* name;
			char const* message;
			unsigned int dummy1 : 1;
			unsigned int dummy2 : 1;
			unsigned int dummy3 : 1;
			unsigned int dummy4 : 1;
			unsigned int dummy5 : 1;
			void* padding1;
		};

		struct DBusMessageIter {
			void* dummy1;
			void* dummy2;
			std::uint32_t dummy3;
			int dummy4;
			int dummy5;
			int dummy6;
			int dummy7;
			int dummy8;
			int dummy9;
			int dummy10;
			int dummy11;
			int pad1;
			void* pad2;
			void* pad3;
		};

		constexpr int dbus_bus_session = 0;
		constexpr int dbus_type_string = 's';
		constexpr int dbus_type_double = 'd';
		constexpr int dbus_type_variant = 'v';
		// the portal may need to start first
		constexpr int portal_timeout_ms = 1000;

		// GCOV_EXCL_START -- what the desktop answers, and if there is one to ask,
		// depends on the machine running the tests, not on the tests
		struct dbus_library {
			dbus_bool_t (*threads_init_default)();
			void (*error_init)(DBusError*);
			void (*error_free)(DBusError*);
			DBusConnection* (*bus_get_private)(int, DBusError*);
			void (*connection_set_exit_on_disconnect)(DBusConnection*, dbus_bool_t);
			void (*connection_close)(DBusConnection*);
			void (*connection_unref)(DBusConnection*);
			DBusMessage* (*message_new_method_call)(char const*, char const*, char const*, char const*);
			void (*message_unref)(DBusMessage*);
			DBusMessage* (*send_with_reply_and_block)(DBusConnection*, DBusMessage*, int, DBusError*);
			void (*iter_init_append)(DBusMessage*, DBusMessageIter*);
			dbus_bool_t (*iter_append_basic)(DBusMessageIter*, int, void const*);
			dbus_bool_t (*iter_init)(DBusMessage*, DBusMessageIter*);
			int (*iter_get_arg_type)(DBusMessageIter*);
			void (*iter_recurse)(DBusMessageIter*, DBusMessageIter*);
			void (*iter_get_basic)(DBusMessageIter*, void*);

			bool load_all(void* library) {
				return load(library, "dbus_threads_init_default", threads_init_default) &&
				       load(library, "dbus_error_init", error_init) && load(library, "dbus_error_free", error_free) &&
				       load(library, "dbus_bus_get_private", bus_get_private) &&
				       load(library, "dbus_connection_set_exit_on_disconnect", connection_set_exit_on_disconnect) &&
				       load(library, "dbus_connection_close", connection_close) &&
				       load(library, "dbus_connection_unref", connection_unref) &&
				       load(library, "dbus_message_new_method_call", message_new_method_call) &&
				       load(library, "dbus_message_unref", message_unref) &&
				       load(library, "dbus_connection_send_with_reply_and_block", send_with_reply_and_block) &&
				       load(library, "dbus_message_iter_init_append", iter_init_append) &&
				       load(library, "dbus_message_iter_append_basic", iter_append_basic) &&
				       load(library, "dbus_message_iter_init", iter_init) &&
				       load(library, "dbus_message_iter_get_arg_type", iter_get_arg_type) &&
				       load(library, "dbus_message_iter_recurse", iter_recurse) &&
				       load(library, "dbus_message_iter_get_basic", iter_get_basic);
			}

			// null, if the library is not there
			static dbus_library const* get() {
				static auto const* loaded = []() -> dbus_library const* {
					static dbus_library result{};
					auto* library = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
					if (!library || !result.load_all(library) || !result.threads_init_default()) return nullptr;
					return &result;
				}();
				return loaded;
			}
		};

		struct close_connection {
			void operator()(DBusConnection* connection) const noexcept {
				auto const* dbus = dbus_library::get();
				dbus->connection_close(connection);
				dbus->connection_unref(connection);
			}
		};
		struct unref_message {
			void operator()(DBusMessage* message) const noexcept { dbus_library::get()->message_unref(message); }
		};
		using connection_ptr = std::unique_ptr<DBusConnection, close_connection>;
		using message_ptr = std::unique_ptr<DBusMessage, unref_message>;
		static_assert(sizeof(connection_ptr) == sizeof(DBusConnection*));
		static_assert(sizeof(message_ptr) == sizeof(DBusMessage*));

		struct error_guard {
			dbus_library const* dbus;
			DBusError error{};
			explicit error_guard(dbus_library const* lib) : dbus{lib} { dbus->error_init(&error); }
			error_guard(error_guard const&) = delete;
			error_guard& operator=(error_guard const&) = delete;
			~error_guard() { dbus->error_free(&error); }
		};

		// org.freedesktop.portal.Settings, on a connection of its own, so
		// nothing is shared with the one of SDL
		class portal_settings {
		public:
			portal_settings() {
				if (!dbus_) return;
				error_guard error{dbus_};
				connection_.reset(dbus_->bus_get_private(dbus_bus_session, &error.error));
				// a private connection to a bus ends the process, when the
				// bus goes away, unless told otherwise
				if (connection_) dbus_->connection_set_exit_on_disconnect(connection_.get(), 0);
			}

			std::optional<std::string> string(char const* name_space, char const* key) const {
				std::optional<std::string> result{};
				read(name_space, key, dbus_type_string, [&](DBusMessageIter* value) {
					char const* text = nullptr;
					dbus_->iter_get_basic(value, static_cast<void*>(&text));
					if (text) result.emplace(text);
				});
				return result;
			}

			std::optional<double> number(char const* name_space, char const* key) const {
				std::optional<double> result{};
				read(name_space, key, dbus_type_double, [&](DBusMessageIter* value) {
					double number{};
					dbus_->iter_get_basic(value, static_cast<void*>(&number));
					result = number;
				});
				return result;
			}

		private:
			// Settings.Read answers with the value in a variant, in a
			// variant on the older versions of the portal
			template <typename Callback>
			void read(char const* name_space, char const* key, int type, Callback&& on_value) const {
				if (!connection_) return;

				message_ptr call{dbus_->message_new_method_call("org.freedesktop.portal.Desktop",
				                                                "/org/freedesktop/portal/desktop",
				                                                "org.freedesktop.portal.Settings", "Read")};
				if (!call) return;
				DBusMessageIter args{};
				dbus_->iter_init_append(call.get(), &args);
				if (!dbus_->iter_append_basic(&args, dbus_type_string, static_cast<void const*>(&name_space)) ||
				    !dbus_->iter_append_basic(&args, dbus_type_string, static_cast<void const*>(&key)))
					return;

				error_guard error{dbus_};
				message_ptr reply{
				    dbus_->send_with_reply_and_block(connection_.get(), call.get(), portal_timeout_ms, &error.error)};
				if (!reply) return;

				DBusMessageIter outer{};
				if (!dbus_->iter_init(reply.get(), &outer)) return;
				DBusMessageIter levels[3]{};
				auto* current = &outer;
				for (auto& level : levels) {
					if (dbus_->iter_get_arg_type(current) != dbus_type_variant) break;
					dbus_->iter_recurse(current, &level);
					current = &level;
				}
				if (dbus_->iter_get_arg_type(current) == type) on_value(current);
			}

			dbus_library const* dbus_{dbus_library::get()};
			connection_ptr connection_{};
		};
		// GCOV_EXCL_STOP

		// ===================================================================
		// fontconfig, the parts of its ABI used here (fontconfig.h)

		struct FcPattern;
		struct FcConfig;
		using FcBool = int;
		using FcChar8 = unsigned char;
		constexpr int fc_match_pattern = 0;
		constexpr int fc_result_match = 0;
		constexpr int fc_slant_italic = 100;

		struct fontconfig_library {
			FcConfig* (*config_load)();
			void (*config_destroy)(FcConfig*);
			FcPattern* (*pattern_create)();
			void (*pattern_destroy)(FcPattern*);
			FcBool (*pattern_add_string)(FcPattern*, char const*, FcChar8 const*);
			FcBool (*pattern_add_double)(FcPattern*, char const*, double);
			FcBool (*pattern_add_integer)(FcPattern*, char const*, int);
			FcBool (*config_substitute)(FcConfig*, FcPattern*, int);
			void (*default_substitute)(FcPattern*);
			// not in 2.15, there in 2.17; FcDefaultSubstitute() of the versions
			// with it loads the global configuration
			void (*config_set_default_substitute)(FcConfig*, FcPattern*);
			FcPattern* (*font_match)(FcConfig*, FcPattern*, int*);
			int (*pattern_get_string)(FcPattern const*, char const*, int, FcChar8**);
			int (*pattern_get_integer)(FcPattern const*, char const*, int, int*);
			// since 2.11.91; without it, the weight is not asked for
			int (*weight_from_open_type)(int);

			bool load_all(void* library) {
				load(library, "FcWeightFromOpenType", weight_from_open_type);
				load(library, "FcConfigSetDefaultSubstitute", config_set_default_substitute);
				return load(library, "FcInitLoadConfigAndFonts", config_load) &&
				       load(library, "FcConfigDestroy", config_destroy) &&
				       load(library, "FcPatternCreate", pattern_create) &&
				       load(library, "FcPatternDestroy", pattern_destroy) &&
				       load(library, "FcPatternAddString", pattern_add_string) &&
				       load(library, "FcPatternAddDouble", pattern_add_double) &&
				       load(library, "FcPatternAddInteger", pattern_add_integer) &&
				       load(library, "FcConfigSubstitute", config_substitute) &&
				       load(library, "FcDefaultSubstitute", default_substitute) &&
				       load(library, "FcFontMatch", font_match) &&
				       load(library, "FcPatternGetString", pattern_get_string) &&
				       load(library, "FcPatternGetInteger", pattern_get_integer);
			}

			static fontconfig_library const* get() {
				static auto const* loaded = []() -> fontconfig_library const* {
					static fontconfig_library result{};
					auto* library = dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL);
					if (!library || !result.load_all(library)) return nullptr;
					return &result;
				}();
				return loaded;
			}
		};

		struct destroy_pattern {
			void operator()(FcPattern* pattern) const noexcept { fontconfig_library::get()->pattern_destroy(pattern); }
		};
		using pattern_ptr = std::unique_ptr<FcPattern, destroy_pattern>;
		static_assert(sizeof(pattern_ptr) == sizeof(FcPattern*));

		struct destroy_config {
			void operator()(FcConfig* config) const noexcept { fontconfig_library::get()->config_destroy(config); }
		};
		using config_ptr = std::unique_ptr<FcConfig, destroy_config>;
		static_assert(sizeof(config_ptr) == sizeof(FcConfig*));

		// the configuration and the fonts, as the system has them; empty
		// without fontconfig
		config_ptr load_config() {
			auto const* fc = fontconfig_library::get();
			return config_ptr{fc ? fc->config_load() : nullptr};
		}

		struct matched_font {
			std::string family{};
			std::filesystem::path file{};
			// of the font in a collection
			std::uint32_t index{};
		};

		std::optional<matched_font> match(FcConfig* config, fonts::request const& request) {
			auto const* fc = fontconfig_library::get();

			pattern_ptr pattern{fc->pattern_create()};
			if (!pattern) return std::nullopt;
			auto const* family = reinterpret_cast<FcChar8 const*>(request.family.c_str());
			if (!fc->pattern_add_string(pattern.get(), "family", family) ||
			    !fc->pattern_add_double(pattern.get(), "size", request.points))
				return std::nullopt;  // GCOV_EXCL_LINE -- out of memory
			if (fc->weight_from_open_type)
				fc->pattern_add_integer(pattern.get(), "weight", fc->weight_from_open_type(request.weight));
			if (request.italic) fc->pattern_add_integer(pattern.get(), "slant", fc_slant_italic);

			if (!fc->config_substitute(config, pattern.get(), fc_match_pattern)) return std::nullopt;
			// GCOV_EXCL_START -- one or the other, by the version of fontconfig installed
			if (fc->config_set_default_substitute)
				fc->config_set_default_substitute(config, pattern.get());
			else
				fc->default_substitute(pattern.get());
			// GCOV_EXCL_STOP

			int result{};
			pattern_ptr found{fc->font_match(config, pattern.get(), &result)};
			if (!found || result != fc_result_match) return std::nullopt;

			FcChar8* file = nullptr;
			FcChar8* name = nullptr;
			int index = 0;
			if (fc->pattern_get_string(found.get(), "file", 0, &file) != fc_result_match || !file) return std::nullopt;
			if (fc->pattern_get_string(found.get(), "family", 0, &name) != fc_result_match || !name)
				name = const_cast<FcChar8*>(family);  // GCOV_EXCL_LINE -- a match has a family
			fc->pattern_get_integer(found.get(), "index", 0, &index);

			return matched_font{
			    .family = reinterpret_cast<char const*>(name),
			    .file = reinterpret_cast<char const*>(file),
			    // the upper bits are the named instance of a variable font;
			    // stb_truetype draws the default one, whatever they say
			    .index = static_cast<std::uint32_t>(index) & 0xFFFFu,
			};
		}

		// ===================================================================
		// the desktop

		// GCOV_EXCL_START -- what the desktop answers, and if there is one to ask,
		// depends on the machine running the tests, not on the tests
		bool desktop_is(std::string_view name) {
			auto const* desktops = std::getenv("XDG_CURRENT_DESKTOP");
			if (!desktops) return false;
			// a list, separated by colons, e.g. "ubuntu:GNOME"
			for (std::string_view rest{desktops}; !rest.empty();) {
				auto const colon = rest.find(':');
				if (rest.substr(0, colon) == name) return true;
				if (colon == std::string_view::npos) break;
				rest.remove_prefix(colon + 1);
			}
			return false;
		}
		// GCOV_EXCL_STOP

		std::optional<std::string> read_text(std::filesystem::path const& path) {
			std::ifstream file{path, std::ios::binary};
			if (!file) return std::nullopt;
			// not through std::istreambuf_iterator: inlined at -O2 and up, it
			// trips GCC's -Wnull-dereference inside <streambuf>
			std::ostringstream buffer{};
			buffer << file.rdbuf();
			return std::move(buffer).str();
		}

		// GCOV_EXCL_START -- what the desktop answers, and if there is one to ask,
		// depends on the machine running the tests, not on the tests
		std::optional<fonts::request> from_kdeglobals() {
			std::filesystem::path config{};
			if (auto const* home = std::getenv("XDG_CONFIG_HOME"); home && *home)
				config = home;
			else if (auto const* user = std::getenv("HOME"); user && *user)
				config = std::filesystem::path{user} / ".config";
			else
				return std::nullopt;

			auto const text = read_text(config / "kdeglobals");
			if (!text) return std::nullopt;
			auto const font = fonts::ini_value(*text, "General", "font");
			return font ? fonts::from_qt(*font) : std::nullopt;
		}

		struct desktop_font {
			fonts::request request;
			// the text scaling of GNOME
			double scale{1.0};
		};

		// the portal first, the KDE one before the GNOME one on KDE (with
		// both portals there, the GNOME settings may be the defaults); then
		// kdeglobals, without the portal
		std::optional<desktop_font> font_of_desktop() {
			portal_settings const portal{};

			auto const gnome = [&]() -> std::optional<desktop_font> {
				auto const name = portal.string("org.gnome.desktop.interface", "font-name");
				auto request = name ? fonts::from_pango(*name) : std::nullopt;
				if (!request) return std::nullopt;
				// On X11, SDL takes the scale of the display from Xft/DPI,
				// which GNOME multiplies by the text scaling already; on
				// Wayland, the scale is the one of the display alone
				desktop_font result{.request = std::move(*request)};
				auto const* driver = SDL_GetCurrentVideoDriver();
				if (driver && std::string_view{driver} == "wayland") {
					auto const factor = portal.number("org.gnome.desktop.interface", "text-scaling-factor");
					if (factor && *factor > 0) result.scale = *factor;
				}
				return result;
			};
			auto const kde = [&]() -> std::optional<desktop_font> {
				auto const font = portal.string("org.kde.kdeglobals.General", "font");
				auto request = font ? fonts::from_qt(*font) : std::nullopt;
				if (!request) return std::nullopt;
				return desktop_font{.request = std::move(*request)};
			};

			auto const on_kde = desktop_is("KDE");
			if (auto result = on_kde ? kde() : gnome()) return result;
			if (auto result = on_kde ? gnome() : kde()) return result;
			if (auto request = from_kdeglobals()) return desktop_font{.request = std::move(*request)};
			return std::nullopt;
		}
		// GCOV_EXCL_STOP

		std::optional<app::font_file> load_font(FcConfig* config, desktop_font const& wanted) {
			auto const found = match(config, wanted.request);
			if (!found) return std::nullopt;

			auto const text = read_text(found->file);
			if (!text) return std::nullopt;
			std::vector<std::uint8_t> data(text->begin(), text->end());

			auto const metrics = fonts::read_metrics(data, found->index);
			if (!metrics) return std::nullopt;

			return app::font_file{
			    .name = found->family,
			    .data = std::move(data),
			    .size = fonts::imgui_size(*metrics, wanted.request.points, wanted.scale),
			    .index = found->index,
			};
		}
	}  // namespace

	std::optional<app::font_file> system_ui_font() {
		auto const config = load_config();
		if (!config) return std::nullopt;

		// GCOV_EXCL_START -- the font of the desktop, or the fallback, by the
		// desktop of the machine running the tests
		if (auto const wanted = font_of_desktop()) {
			if (auto result = load_font(config.get(), *wanted)) return result;
		}
		// the sans serif font of fontconfig, when the desktop does not
		// tell, or the font it tells about cannot be drawn
		return load_font(config.get(), {.request = {.family = "sans-serif", .points = fonts::default_points}});
		// GCOV_EXCL_STOP
	}
}  // namespace pyxel::sdl3
