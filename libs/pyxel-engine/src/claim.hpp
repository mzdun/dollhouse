// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <pyxel/app/claim.hpp>
#include <string>
#include <string_view>

// The parts of pyxel::app::document_claim, which differ between the systems,
// are in claim_win32.cpp, claim_linux.cpp and claim_none.cpp; the rest, with
// the protocol, is in claim.cpp.
//
// The protocol: the asking run connects to the name and sends one line,
// "activate <token>\n" (the token may be empty); the holder answers "ok\n"
// and closes the connection.
namespace pyxel::detail {
	// The activations other runs asked for: pushed by the listener thread,
	// taken by the main one. Only the last one is kept; the window comes to
	// the front once, however many runs asked.
	class activation_queue {
	public:
		void push(app::activation activation);
		std::optional<app::activation> take();

	private:
		std::mutex mutex_{};
		std::optional<app::activation> last_{};
	};

	// The thread taking the requests to an owned claim; stops with the
	// object and lets the claim go.
	struct claim_listener {
		virtual ~claim_listener();
	};

	enum class own_status {
		owned,
		// another process has the name
		taken,
		failed,
	};

	struct own_result {
		own_status status{own_status::failed};
		// with owned
		std::unique_ptr<claim_listener> listener{};
	};

	// Takes the name for this process, if no other has it; the listener of
	// an owned name pushes the activations to the queue.
	own_result try_own(std::string const& name, std::shared_ptr<activation_queue> const& queue);

	enum class ask_status {
		activated,
		// the holder let the name go, before it could be asked
		gone,
		unanswered,
		failed,
	};

	// Asks the holder of the name to come to the front.
	ask_status ask_owner(std::string const& name, app::activation const& mine, std::chrono::milliseconds timeout);

	// what this run hands over to the holder (see app::activation)
	app::activation own_activation();

	// the canonical path of the document, as compared between the runs:
	// UTF-8, and in upper case on Windows
	std::string document_key(std::filesystem::path const& document);

	// "<app>.<hash of the key>", with the app name cut down to letters,
	// digits, `-` and `_`; the systems put the user in front of it
	std::string claim_name(std::string_view app, std::string_view key);

	// 64-bit FNV-1a
	std::uint64_t fnv1a(std::string_view text) noexcept;

	inline constexpr std::size_t max_line = 4096;
	inline constexpr std::string_view answer = "ok";

	// the request, with its "\n"; a token with a control character in it is
	// left out
	std::string activation_line(app::activation const& activation);
	// a request without its "\n"; nothing, if it is not one
	std::optional<app::activation> parse_activation(std::string_view line);
}  // namespace pyxel::detail
