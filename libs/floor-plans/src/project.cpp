// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <array>
#include <format>
#include <functional>
#include <memory>
#include <plans/paths.hpp>
#include <plans/project.hpp>
#include <ryml_std.hpp>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plans {
	using namespace std::literals;

	namespace {
		// what the error callback of rapidyaml throws, which must not
		// return
		struct yaml_failure {
			std::string message{};
			ryml::Location where{};
		};

		[[noreturn]] void on_parse_error(ryml::csubstr message, ryml::ErrorDataParse const& data, void*) {
			throw yaml_failure{.message = std::string{message.str, message.len}, .where = data.ymlloc};
		}

		// the others are not about the YAML, but about using rapidyaml
		// wrong; still, nothing may return from an error callback
		// GCOV_EXCL_START
		[[noreturn]] void on_basic_error(ryml::csubstr message, ryml::ErrorDataBasic const&, void*) {
			throw yaml_failure{.message = std::string{message.str, message.len}};
		}

		[[noreturn]] void on_visit_error(ryml::csubstr message, ryml::ErrorDataVisit const&, void*) {
			throw yaml_failure{.message = std::string{message.str, message.len}};
		}
		// GCOV_EXCL_STOP

		ryml::Callbacks callbacks() {
			ryml::Callbacks result{};
			result.set_error_basic(on_basic_error).set_error_parse(on_parse_error).set_error_visit(on_visit_error);
			return result;
		}

		std::string_view view(ryml::csubstr text) noexcept { return {text.str, text.len}; }

		// rapidyaml counts the lines and the columns from 0
		location located(std::filesystem::path const& file, ryml::Location const& where) {
			return {.file = file, .line = where.line + 1, .column = where.col + 1};
		}

		constexpr std::string_view utf8_bom{"\xEF\xBB\xBF"};
	}  // namespace

	struct source_file::parser {
		explicit parser(ryml::Callbacks const& cb)
		    : handler{cb}, engine{&handler, ryml::ParserOptions{}.locations(true)} {}

		ryml::EventHandlerTree handler;
		ryml::Parser engine;
	};

	source_file::source_file(std::filesystem::path path, std::string text)
	    : path_{std::move(path)}
	    , name_{generic_utf8(path_)}
	    , text_{std::move(text)}
	    , parser_{std::make_unique<parser>(callbacks())}
	    , tree_{callbacks()} {
		if (text_.starts_with(utf8_bom)) text_.erase(0, utf8_bom.size());

		try {
			ryml::parse_in_place(&parser_->engine, ryml::to_csubstr(name_), ryml::to_substr(text_), &tree_);
		} catch (yaml_failure const& failure) {
			throw parse_error{.message = failure.message, .where = located(path_, failure.where)};
		}

		auto top = tree_.crootref();
		if (top.is_stream()) {
			auto const documents = top.num_children();
			if (documents > 1) {
				throw parse_error{
				    .message = "the file holds more than one YAML document",
				    .where = where(top.child(1)),
				};
			}
			// invalid, with no documents
			top = top.first_child();
		}
		root_ = top;
	}

	source_file::~source_file() = default;

	location source_file::where(ryml::ConstNodeRef const& node) const {
		if (node.invalid() || node.tree() != &tree_) return {.file = path_};
		return located(path_, tree_.location(parser_->engine, node.id()));
	}

	bool project::has_errors() const noexcept {
		return std::ranges::any_of(diagnostics, [](auto const& item) { return item.level == severity::error; });
	}

	namespace {
		// the sections whose entries have a `name`
		struct named_section {
			std::string_view key;
			// how the messages call an entry
			std::string_view what;
			std::vector<named_entry> project::* list;
		};

		constexpr std::array named_sections{
		    named_section{"walls"sv, "wall"sv, &project::walls},
		    named_section{"rooms"sv, "room"sv, &project::rooms},
		    named_section{"materials"sv, "material"sv, &project::materials},
		    named_section{"cameras"sv, "camera"sv, &project::cameras},
		};

		constexpr std::array top_values{"$schema"sv, "version"sv, "title"sv, "north"sv};

		// the text of a scalar, or nothing for a null, a mapping or a list
		std::optional<std::string> scalar(ryml::ConstNodeRef const& node) {
			if (node.invalid() || !node.has_val() || node.val_is_null()) return std::nullopt;
			return std::string{view(node.val())};
		}

		class reader {
		public:
			reader(file_system const& files, project& out) : files_{files}, out_{out} {}

			void read_root(std::filesystem::path const& root) {
				auto const path = root.lexically_normal();
				auto result = files_.read(path);
				switch (result.status) {
					case read_status::found:
					case read_status::other_case:
						break;
					case read_status::missing:
						error({.file = path}, "cannot find the project file");
						return;
					case read_status::unreadable:
						error({.file = path}, "cannot read the project file");
						return;
				}
				read_text(path, std::move(result.text));
			}

		private:
			struct open_file {
				std::string key;
				std::filesystem::path path;
			};

			void error(location where, std::string message) {
				out_.diagnostics.push_back(
				    {.level = severity::error, .where = std::move(where), .message = std::move(message)});
			}

			void warning(location where, std::string message) {
				out_.diagnostics.push_back(
				    {.level = severity::warning, .where = std::move(where), .message = std::move(message)});
			}

			void read_text(std::filesystem::path const& path, std::string text) {
				std::unique_ptr<source_file> file{};
				try {
					file = std::make_unique<source_file>(path, std::move(text));
				} catch (parse_error const& failure) {
					error(failure.where, failure.message);
					return;
				}

				seen_.insert(generic_utf8(path));
				auto const root = file->root();
				if (root.readable() && root.is_map()) {
					open_.push_back({.key = generic_utf8(path), .path = path});
					read_includes(*file);
					open_.pop_back();
					combine(*file);
				}
				out_.files.push_back(std::move(file));
			}

			void read_includes(source_file const& file) {
				auto const list = file.root().find_child("include");
				if (list.invalid() || !list.is_seq()) return;

				for (auto const item : list.children()) {
					auto const text = scalar(item);
					if (!text) continue;
					auto const where = file.where(item);

					auto const relative = project_path(*text);
					if (!relative) {
						error(where, std::format("`{}`: {}", *text, relative.error()));
						continue;
					}

					auto const path = (file.directory() / *relative).lexically_normal();
					auto const key = generic_utf8(path);
					if (auto const it = std::ranges::find(open_, key, &open_file::key); it != open_.end()) {
						std::string chain{};
						for (auto link = it; link != open_.end(); ++link)
							chain += std::format("`{}` -> ", generic_utf8(link->path));
						error(where, std::format("including `{}` makes a cycle: {}`{}`", key, chain, key));
						continue;
					}

					auto result = files_.read(file.directory(), *relative);
					switch (result.status) {
						case read_status::found:
							break;
						case read_status::missing:
							error(where, std::format("cannot find `{}`", key));
							continue;
						case read_status::unreadable:
							error(where, std::format("cannot read `{}`", key));
							continue;
						case read_status::other_case:
							if (result.actual.empty())
								error(where, std::format("cannot find `{}` with `{}` named in this case; paths are "
								                         "case-sensitive",
								                         key, result.asked));
							else
								error(where, std::format("cannot find `{}`: `{}` is named `{}`; paths are "
								                         "case-sensitive",
								                         key, result.asked, result.actual));
							continue;
					}

					if (seen_.contains(key)) {
						warning(where, std::format("`{}` is read again; its entries are added once more", key));
					}
					read_text(path, std::move(result.text));
				}
			}

			void combine(source_file const& file) {
				for (auto const item : file.root().children()) {
					if (!item.has_key()) continue;
					auto const key = view(item.key());

					if (std::ranges::find(top_values, key) != top_values.end()) {
						out_.top.insert_or_assign(std::string{key}, entry{&file, item});
						continue;
					}
					if (key == "defaults"sv) {
						if (!item.is_map()) continue;
						for (auto const value : item.children())
							out_.defaults.insert_or_assign(std::string{view(value.key())}, entry{&file, value});
						continue;
					}
					if (key == "sky-box"sv) {
						out_.sky_box = entry{&file, item};
						continue;
					}
					if (key == "nodes"sv) {
						if (!item.is_seq()) continue;
						for (auto const node : item.children())
							out_.nodes.push_back({&file, node});
						continue;
					}
					if (key == "models"sv) {
						if (!item.is_map()) continue;
						for (auto const model : item.children())
							add(out_.models, "model"sv, std::string{view(model.key())}, {&file, model});
						continue;
					}

					auto const section = std::ranges::find(named_sections, key, &named_section::key);
					if (section == named_sections.end() || !item.is_seq()) continue;
					for (auto const value : item.children()) {
						std::string name{};
						if (value.is_map()) name = scalar(value.find_child("name")).value_or(std::string{});
						add(out_.*(section->list), section->what, std::move(name), {&file, value});
					}
				}
			}

			// a name already in the section replaces the earlier entry in
			// its place
			void add(std::vector<named_entry>& list, std::string_view what, std::string name, entry value) {
				if (!name.empty()) {
					auto const it = std::ranges::find(list, name, &named_entry::name);
					if (it != list.end()) {
						warning(value.where(), std::format("the {} `{}` replaces the one at {}", what, name,
						                                   to_string(it->value.where())));
						it->value = value;
						return;
					}
				}
				list.push_back({.name = std::move(name), .value = value});
			}

			file_system const& files_;
			project& out_;
			// the files being read, the root first, to find the cycles
			std::vector<open_file> open_{};
			std::set<std::string, std::less<>> seen_{};
		};
	}  // namespace

	project read_project(file_system const& files, std::filesystem::path const& root) {
		project result{};
		reader{files, result}.read_root(root);
		return result;
	}
}  // namespace plans
