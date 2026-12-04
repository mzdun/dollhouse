// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <pyxel/app/file_type.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <format>
#include <optional>
#include <string>
#endif

namespace pyxel::app::testing {
	namespace {
		file_type house_type() {
			return {
			    .prog_id = "{0A88FB90-B368-4149-975A-35591F410E16}",
			    .extension = ".house",
			    .description = "Dollhouse project",
			    .executable = L"C:\\Program Files\\Dollhouse\\dollhouse.exe",
			};
		}
	}  // namespace

#ifdef _WIN32
	namespace {
		// the classes of one test, under HKEY_CURRENT_USER, gone with the
		// object; the shell is not told about them
		struct temp_classes {
			std::wstring parent{std::format(L"Software\\dollhouse-tests\\file_type-{}", GetCurrentProcessId())};
			std::string key{std::format("Software\\dollhouse-tests\\file_type-{}\\Classes", GetCurrentProcessId())};

			temp_classes() { RegDeleteTreeW(HKEY_CURRENT_USER, parent.c_str()); }
			~temp_classes() {
				RegDeleteTreeW(HKEY_CURRENT_USER, parent.c_str());
				// only once it is empty, as another run may still use it
				RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\dollhouse-tests");
			}
			temp_classes(temp_classes const&) = delete;
			temp_classes& operator=(temp_classes const&) = delete;

			// a string value; empty name: the default value of the key
			std::optional<std::wstring> get(std::wstring const& path, wchar_t const* name = nullptr) const {
				auto const full = std::format(L"{}\\Classes\\{}", parent, path);
				DWORD bytes{};
				if (RegGetValueW(HKEY_CURRENT_USER, full.c_str(), name, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) !=
				    ERROR_SUCCESS)
					return std::nullopt;
				std::wstring result(bytes / sizeof(wchar_t), L'\0');
				if (RegGetValueW(HKEY_CURRENT_USER, full.c_str(), name, RRF_RT_REG_SZ, nullptr, result.data(),
				                 &bytes) != ERROR_SUCCESS)
					return std::nullopt;
				result.resize(bytes / sizeof(wchar_t));
				while (!result.empty() && result.back() == L'\0')
					result.pop_back();
				return result;
			}

			bool has_value(std::wstring const& path, wchar_t const* name) const {
				auto const full = std::format(L"{}\\Classes\\{}", parent, path);
				return RegGetValueW(HKEY_CURRENT_USER, full.c_str(), name, RRF_RT_ANY, nullptr, nullptr, nullptr) ==
				       ERROR_SUCCESS;
			}

			bool has_key(std::wstring const& path) const {
				auto const full = std::format(L"{}\\Classes\\{}", parent, path);
				HKEY handle{};
				if (RegOpenKeyExW(HKEY_CURRENT_USER, full.c_str(), 0, KEY_READ, &handle) != ERROR_SUCCESS) return false;
				RegCloseKey(handle);
				return true;
			}

			// as another application, or the user, would set it
			void set(std::wstring const& path, wchar_t const* name, std::wstring const& value) const {
				auto const full = std::format(L"{}\\Classes\\{}", parent, path);
				RegSetKeyValueW(HKEY_CURRENT_USER, full.c_str(), name, REG_SZ, value.c_str(),
				                static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
			}
		};

		constexpr auto prog_id = L"{0A88FB90-B368-4149-975A-35591F410E16}";
	}  // namespace

	TEST(file_type, added_for_user) {
		temp_classes const classes{};

		auto const result = register_file_type(house_type(), classes.key);
		ASSERT_EQ(result.status, file_type_status::added) << result.message;
		EXPECT_EQ(result.executable, house_type().executable);

		std::wstring const prog_key{prog_id};
		EXPECT_EQ(classes.get(prog_key), L"Dollhouse project");
		EXPECT_EQ(classes.get(prog_key + L"\\DefaultIcon"), L"C:\\Program Files\\Dollhouse\\dollhouse.exe,0");
		EXPECT_EQ(classes.get(prog_key + L"\\shell\\open\\command"),
		          L"\"C:\\Program Files\\Dollhouse\\dollhouse.exe\" \"%1\"");
		EXPECT_EQ(classes.get(L".house"), prog_key);
		EXPECT_TRUE(classes.has_value(L".house\\OpenWithProgids", prog_id));
	}

	TEST(file_type, icon_file) {
		temp_classes const classes{};
		auto type = house_type();
		type.icon = L"C:\\Program Files\\Dollhouse\\house.ico";

		auto const result = register_file_type(type, classes.key);
		ASSERT_EQ(result.status, file_type_status::added) << result.message;
		EXPECT_EQ(classes.get(std::wstring{prog_id} + L"\\DefaultIcon"), L"C:\\Program Files\\Dollhouse\\house.ico");
	}

	TEST(file_type, icon_resource) {
		temp_classes const classes{};
		auto type = house_type();
		type.icon_id = 101;

		auto const result = register_file_type(type, classes.key);
		ASSERT_EQ(result.status, file_type_status::added) << result.message;
		// by the resource ID, not by the place among the icons
		EXPECT_EQ(classes.get(std::wstring{prog_id} + L"\\DefaultIcon"),
		          L"C:\\Program Files\\Dollhouse\\dollhouse.exe,-101");
	}

	TEST(file_type, running_executable) {
		temp_classes const classes{};
		auto type = house_type();
		type.executable.clear();

		auto const result = register_file_type(type, classes.key);
		ASSERT_EQ(result.status, file_type_status::added) << result.message;
		EXPECT_EQ(result.executable.filename(), L"pyxel-engine-test.exe");
		EXPECT_EQ(classes.get(std::wstring{prog_id} + L"\\shell\\open\\command"),
		          std::format(L"\"{}\" \"%1\"", result.executable.native()));
	}

	TEST(file_type, user_has_it) {
		temp_classes const classes{};
		ASSERT_EQ(register_file_type(house_type(), classes.key).status, file_type_status::added);

		// another executable does not take the ProgID over
		auto type = house_type();
		type.executable = L"D:\\elsewhere\\dollhouse.exe";
		auto const result = register_file_type(type, classes.key);
		EXPECT_EQ(result.status, file_type_status::user);
		EXPECT_TRUE(result.executable.empty());
		EXPECT_EQ(classes.get(std::wstring{prog_id} + L"\\shell\\open\\command"),
		          L"\"C:\\Program Files\\Dollhouse\\dollhouse.exe\" \"%1\"");
	}

	TEST(file_type, removed_for_user) {
		temp_classes const classes{};
		ASSERT_EQ(register_file_type(house_type(), classes.key).status, file_type_status::added);

		auto const result = unregister_file_type(house_type(), classes.key);
		ASSERT_EQ(result.status, file_type_removal::removed) << result.message;
		EXPECT_FALSE(result.machine);
		EXPECT_FALSE(classes.has_key(prog_id));
		// nothing else was there: the keys of the extension go, too
		EXPECT_FALSE(classes.has_key(L".house"));
	}

	TEST(file_type, removal_keeps_the_others) {
		temp_classes const classes{};
		ASSERT_EQ(register_file_type(house_type(), classes.key).status, file_type_status::added);
		// chosen after the registration
		classes.set(L".house", nullptr, L"Other.House");
		classes.set(L".house\\OpenWithProgids", L"Other.House", L"");
		classes.set(L"Other.House", nullptr, L"Other house");

		auto const result = unregister_file_type(house_type(), classes.key);
		ASSERT_EQ(result.status, file_type_removal::removed) << result.message;
		EXPECT_FALSE(classes.has_key(prog_id));
		EXPECT_EQ(classes.get(L".house"), L"Other.House");
		EXPECT_TRUE(classes.has_value(L".house\\OpenWithProgids", L"Other.House"));
		EXPECT_FALSE(classes.has_value(L".house\\OpenWithProgids", prog_id));
		EXPECT_TRUE(classes.has_key(L"Other.House"));
	}

	TEST(file_type, nothing_to_remove) {
		temp_classes const classes{};

		auto const result = unregister_file_type(house_type(), classes.key);
		EXPECT_EQ(result.status, file_type_removal::missing);
		EXPECT_FALSE(result.machine);
	}

	TEST(file_type, added_again) {
		temp_classes const classes{};
		ASSERT_EQ(register_file_type(house_type(), classes.key).status, file_type_status::added);
		ASSERT_EQ(unregister_file_type(house_type(), classes.key).status, file_type_removal::removed);

		auto type = house_type();
		type.executable = L"D:\\elsewhere\\dollhouse.exe";
		ASSERT_EQ(register_file_type(type, classes.key).status, file_type_status::added);
		EXPECT_EQ(classes.get(std::wstring{prog_id} + L"\\shell\\open\\command"),
		          L"\"D:\\elsewhere\\dollhouse.exe\" \"%1\"");
	}
#else
	TEST(file_type, unsupported) {
		auto const result = register_file_type(house_type(), "Software\\dollhouse-tests\\Classes");
		EXPECT_EQ(result.status, file_type_status::unsupported);
	}

	TEST(file_type, unsupported_removal) {
		auto const result = unregister_file_type(house_type(), "Software\\dollhouse-tests\\Classes");
		EXPECT_EQ(result.status, file_type_removal::unsupported);
	}
#endif
}  // namespace pyxel::app::testing
