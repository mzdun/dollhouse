// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <ShlObj.h>
#include <Windows.h>

#include <format>
#include <memory>
#include <optional>
#include <pyxel/app/file_type.hpp>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

namespace pyxel::app {
	namespace {
		struct key_closer {
			void operator()(HKEY key) const noexcept { RegCloseKey(key); }
		};
		using key_ptr = std::unique_ptr<std::remove_pointer_t<HKEY>, key_closer>;
		static_assert(sizeof(key_ptr) == sizeof(HKEY));

		std::wstring widen(std::string_view text) {
			if (text.empty()) return {};
			auto const size = static_cast<int>(text.size());
			auto const length = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
			std::wstring result(static_cast<size_t>(length), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, text.data(), size, result.data(), length);
			return result;
		}

		bool has_key(HKEY root, std::wstring const& path) {
			HKEY key{};
			if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
			key_ptr const owned{key};
			return true;
		}

		std::filesystem::path running_executable() {
			std::wstring buffer(MAX_PATH, L'\0');
			for (;;) {
				auto const length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
				if (length == 0) return {};
				if (length < buffer.size()) {
					buffer.resize(length);
					return buffer;
				}
				buffer.resize(buffer.size() * 2);
			}
		}

		// creates the key, if it is not there; no name sets the default
		// value of the key
		LSTATUS set_string(HKEY root, std::wstring const& path, wchar_t const* name, std::wstring const& value) {
			auto const bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
			return RegSetKeyValueW(root, path.c_str(), name, REG_SZ, value.c_str(), bytes);
		}

		LSTATUS set_none(HKEY root, std::wstring const& path, std::wstring const& name) {
			return RegSetKeyValueW(root, path.c_str(), name.c_str(), REG_NONE, nullptr, 0);
		}

		file_type_result failure(DWORD error) {
			return {.status = file_type_status::failed,
			        .message = std::system_category().message(static_cast<int>(error))};
		}
	}  // namespace

	file_type_result register_file_type(file_type const& type, std::string_view classes) {
		auto const root = widen(classes);
		auto const prog_id = widen(type.prog_id);
		auto const prog_key = std::format(L"{}\\{}", root, prog_id);

		if (has_key(HKEY_LOCAL_MACHINE, prog_key)) return {.status = file_type_status::machine};
		if (has_key(HKEY_CURRENT_USER, prog_key)) return {.status = file_type_status::user};

		auto executable = type.executable.empty() ? running_executable() : type.executable;
		if (executable.empty()) return failure(GetLastError());

		// a negative index is the resource ID of the icon, not its place
		// among the icons of the executable
		auto const icon = !type.icon.empty() ? type.icon.native()
		                  : type.icon_id     ? std::format(L"{},-{}", executable.native(), *type.icon_id)
		                                     : std::format(L"{},0", executable.native());
		auto const command = std::format(L"\"{}\" \"%1\"", executable.native());
		auto const extension_key = std::format(L"{}\\{}", root, widen(type.extension));

		// the ProgID first, so the extension never names a missing one; the
		// command last of the ProgID, as it is what a half-written one
		// would lack
		auto status = set_string(HKEY_CURRENT_USER, prog_key, nullptr, widen(type.description));
		if (status == ERROR_SUCCESS) status = set_string(HKEY_CURRENT_USER, prog_key + L"\\DefaultIcon", nullptr, icon);
		if (status == ERROR_SUCCESS)
			status = set_string(HKEY_CURRENT_USER, prog_key + L"\\shell\\open\\command", nullptr, command);
		// listed in "Open with", whatever the user chose
		if (status == ERROR_SUCCESS)
			status = set_none(HKEY_CURRENT_USER, extension_key + L"\\OpenWithProgids", prog_id);
		// the default, unless the user chose another one in the shell
		if (status == ERROR_SUCCESS) status = set_string(HKEY_CURRENT_USER, extension_key, nullptr, prog_id);
		if (status != ERROR_SUCCESS) return failure(static_cast<DWORD>(status));

		// the shell reads the associations again
		if (classes == default_classes_key) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
		return {.status = file_type_status::added, .executable = std::move(executable)};
	}

	namespace {
		// a key which is not there, or a value, is removed already
		bool gone(LSTATUS status) noexcept {
			return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
		}

		std::optional<std::wstring> default_string(HKEY root, std::wstring const& path) {
			DWORD bytes{};
			if (RegGetValueW(root, path.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS)
				return std::nullopt;
			std::wstring result(bytes / sizeof(wchar_t), L'\0');
			if (RegGetValueW(root, path.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, result.data(), &bytes) !=
			    ERROR_SUCCESS)
				return std::nullopt;
			result.resize(bytes / sizeof(wchar_t));
			while (!result.empty() && result.back() == L'\0')
				result.pop_back();
			return result;
		}

		// RegDeleteKeyW takes the values of the key with it, so the key goes
		// only with no values and no subkeys left; something else put them
		// there
		LSTATUS delete_if_empty(HKEY root, std::wstring const& path) {
			HKEY key{};
			auto status = RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key);
			if (status != ERROR_SUCCESS) return status;
			DWORD subkeys{};
			DWORD values{};
			{
				key_ptr const owned{key};
				status = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &subkeys, nullptr, nullptr, &values, nullptr,
				                          nullptr, nullptr, nullptr);
			}
			if (status != ERROR_SUCCESS || subkeys != 0 || values != 0) return status;
			return RegDeleteKeyW(root, path.c_str());
		}

		file_type_removal_result removal_failure(LSTATUS error, bool machine) {
			return {.status = file_type_removal::failed,
			        .machine = machine,
			        .message = std::system_category().message(static_cast<int>(error))};
		}
	}  // namespace

	file_type_removal_result unregister_file_type(file_type const& type, std::string_view classes) {
		auto const root = widen(classes);
		auto const prog_id = widen(type.prog_id);
		auto const prog_key = std::format(L"{}\\{}", root, prog_id);
		auto const extension_key = std::format(L"{}\\{}", root, widen(type.extension));
		auto const open_with_key = extension_key + L"\\OpenWithProgids";

		auto const machine = has_key(HKEY_LOCAL_MACHINE, prog_key);
		if (!has_key(HKEY_CURRENT_USER, prog_key)) return {.status = file_type_removal::missing, .machine = machine};

		// the extension first, so it never names a missing ProgID; another
		// default, chosen after the registration, stays
		LSTATUS status{ERROR_SUCCESS};
		if (default_string(HKEY_CURRENT_USER, extension_key) == prog_id)
			status = RegDeleteKeyValueW(HKEY_CURRENT_USER, extension_key.c_str(), nullptr);
		if (gone(status)) status = RegDeleteKeyValueW(HKEY_CURRENT_USER, open_with_key.c_str(), prog_id.c_str());
		if (gone(status)) status = delete_if_empty(HKEY_CURRENT_USER, open_with_key);
		if (gone(status)) status = delete_if_empty(HKEY_CURRENT_USER, extension_key);
		if (gone(status)) status = RegDeleteTreeW(HKEY_CURRENT_USER, prog_key.c_str());
		if (!gone(status)) return removal_failure(status, machine);

		// the shell reads the associations again
		if (classes == default_classes_key) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
		return {.status = file_type_removal::removed, .machine = machine};
	}
}  // namespace pyxel::app
