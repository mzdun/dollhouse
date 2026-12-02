// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace pyxel::detail {
	class activation_queue;
	struct claim_listener;
}  // namespace pyxel::detail

namespace pyxel::app {
	// What a run, which found its document taken, hands over to the run
	// holding it, so the OS lets that one take the focus. On Linux, the
	// activation token the desktop gave the new run (XDG_ACTIVATION_TOKEN on
	// Wayland, DESKTOP_STARTUP_ID on X11), if it gave one; on Windows,
	// nothing: the new run lets the holder take the focus with
	// AllowSetForegroundWindow() instead.
	struct activation {
		std::string token{};

		bool operator==(activation const&) const = default;
	};

	enum class claim_status {
		// nothing claimed: no document, or the system could not tell, so the
		// run goes on as if it held the document
		unclaimed,
		// this run holds the document
		owned,
		// another run holds it, and was asked to come to the front
		activated,
		// another run holds it, but did not answer in time (it is stopped
		// in a debugger, for instance)
		unanswered,
	};

	// The claim of a run on a document (a model, a project), so that a second
	// run on the same document brings the first one to the front, instead of
	// showing it again: the two would overwrite each other's storage kept
	// between runs. The claim lasts as long as the object; the system drops
	// it with the process, also when the process crashes.
	//
	// The documents are compared by their canonical paths, without the case
	// on Windows. The claim is a name the system gives to one process at a
	// time, and which is also the channel to that process: a named pipe on
	// Windows (the first instance of the pipe is the claim) and a Unix socket
	// in the abstract namespace on Linux. Both are made for the user running
	// the process, and talk to the processes of that user alone; elsewhere,
	// every claim is unclaimed.
	class document_claim {
	public:
		// how long a run waits for the holder to answer
		static constexpr std::chrono::milliseconds default_timeout{2000};

		// unclaimed
		document_claim() noexcept;
		~document_claim();
		document_claim(document_claim&&) noexcept;
		document_claim& operator=(document_claim&&) noexcept;
		document_claim(document_claim const&) = delete;
		document_claim& operator=(document_claim const&) = delete;

		// Claims the document for this run or, if another run holds it,
		// asks that one to come to the front. `app` tells the applications
		// apart, e.g. "inspector": each one claims documents of its own.
		static document_claim claim(std::string_view app,
		                            std::filesystem::path const& document,
		                            std::chrono::milliseconds timeout = default_timeout);

		claim_status status() const noexcept { return status_; }

		// The last activation another run asked for since the previous
		// call; nothing, if none did. Called on the main thread, while the
		// claim takes the requests on a thread of its own.
		std::optional<activation> take_activation();

	private:
		document_claim(claim_status status,
		               std::unique_ptr<detail::claim_listener> listener,
		               std::shared_ptr<detail::activation_queue> queue) noexcept;

		claim_status status_{claim_status::unclaimed};
		std::shared_ptr<detail::activation_queue> queue_{};
		// last: its thread stops, before the queue is let go
		std::unique_ptr<detail::claim_listener> listener_{};
	};
}  // namespace pyxel::app
