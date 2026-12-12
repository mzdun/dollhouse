// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <sddl.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "claim.hpp"

namespace pyxel::detail {
	namespace {
		using clock = std::chrono::steady_clock;

		struct handle_closer {
			void operator()(HANDLE handle) const noexcept { CloseHandle(handle); }
		};
		using handle_ptr = std::unique_ptr<std::remove_pointer_t<HANDLE>, handle_closer>;
		static_assert(sizeof(handle_ptr) == sizeof(HANDLE));

		handle_ptr own_handle(HANDLE handle) noexcept {
			return handle_ptr{handle == INVALID_HANDLE_VALUE ? nullptr : handle};
		}

		struct local_freer {
			void operator()(void* ptr) const noexcept { LocalFree(ptr); }
		};
		using security_ptr = std::unique_ptr<void, local_freer>;
		static_assert(sizeof(security_ptr) == sizeof(void*));

		handle_ptr manual_event() { return handle_ptr{CreateEventW(nullptr, TRUE, FALSE, nullptr)}; }

		std::wstring widen(std::string_view text) {
			if (text.empty()) return {};
			auto const size = static_cast<int>(text.size());
			auto const length = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
			std::wstring result(static_cast<size_t>(length), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, text.data(), size, result.data(), length);
			return result;
		}

		std::string narrow(std::wstring_view text) {
			if (text.empty()) return {};
			auto const size = static_cast<int>(text.size());
			auto const length = WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
			std::string result(static_cast<size_t>(length), '\0');
			WideCharToMultiByte(CP_UTF8, 0, text.data(), size, result.data(), length, nullptr, nullptr);
			return result;
		}

		// the TOKEN_USER of the process; empty, if it cannot be read
		std::vector<std::byte> token_user(HANDLE process) {
			HANDLE raw{};
			if (!OpenProcessToken(process, TOKEN_QUERY, &raw)) return {};
			handle_ptr const token{raw};
			DWORD size{};
			GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size);
			std::vector<std::byte> result(size);
			if (size == 0 || !GetTokenInformation(token.get(), TokenUser, result.data(), size, &size)) return {};
			return result;
		}

		PSID sid_of(std::vector<std::byte>& user) noexcept {
			return reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid;  // NOLINT
		}

		// the SID of the user running this process, e.g. "S-1-5-21-...";
		// empty, if it cannot be read
		std::wstring user_sid() {
			auto user = token_user(GetCurrentProcess());
			if (user.empty()) return {};
			LPWSTR text{};
			if (!ConvertSidToStringSidW(sid_of(user), &text)) return {};
			security_ptr const owned{text};
			return text;
		}

		// the process runs for the same user, as this one
		bool same_user(DWORD pid) {
			auto const process = handle_ptr{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)};
			if (!process) return false;
			auto theirs = token_user(process.get());
			auto mine = token_user(GetCurrentProcess());
			return !theirs.empty() && !mine.empty() && EqualSid(sid_of(theirs), sid_of(mine));
		}

		// \\.\pipe\pyxel.<user SID>.<session>.<name>: the pipes are seen by
		// the whole machine, so the name tells the users and their sessions
		// apart; the security of the pipe keeps the other users out
		std::wstring pipe_path(std::wstring const& sid, std::string const& name) {
			DWORD session{};
			ProcessIdToSessionId(GetCurrentProcessId(), &session);
			return LR"(\\.\pipe\pyxel.)" + sid + L"." + std::to_wstring(session) + L"." + widen(name);
		}

		// the user alone has access to the pipe; the default would let
		// everyone read it
		security_ptr pipe_security(std::wstring const& sid) {
			auto const sddl = L"D:P(A;;GA;;;" + sid + L")";
			PSECURITY_DESCRIPTOR descriptor{};
			if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor,
			                                                          nullptr))
				return {};
			return security_ptr{descriptor};
		}

		handle_ptr create_pipe(std::wstring const& path, PSECURITY_DESCRIPTOR security, bool first) {
			static constexpr DWORD buffer_size = 4096;
			SECURITY_ATTRIBUTES attributes{
			    .nLength = sizeof(SECURITY_ATTRIBUTES), .lpSecurityDescriptor = security, .bInheritHandle = FALSE};
			DWORD const open_mode =
			    PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0);
			return own_handle(CreateNamedPipeW(
			    path.c_str(), open_mode, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
			    PIPE_UNLIMITED_INSTANCES, buffer_size, buffer_size, 0, &attributes));
		}

		DWORD remaining_ms(clock::time_point deadline) {
			auto const left = std::chrono::ceil<std::chrono::milliseconds>(deadline - clock::now()).count();
			return left <= 0 ? 0 : static_cast<DWORD>(left);
		}

		// Waits for an overlapped operation, which ReadFile(), WriteFile()
		// or ConnectNamedPipe() returned `started` for, until the deadline
		// or the stop event; cancels it, if it does not finish by then.
		bool finish(HANDLE file,
		            OVERLAPPED& overlapped,
		            BOOL started,
		            clock::time_point deadline,
		            HANDLE stop,
		            DWORD& transferred) {
			if (!started) {
				auto const error = GetLastError();
				// a client connected before ConnectNamedPipe()
				if (error == ERROR_PIPE_CONNECTED) return true;
				if (error != ERROR_IO_PENDING) return false;

				std::array const events{overlapped.hEvent, stop};
				auto const count = stop ? DWORD{2} : DWORD{1};
				auto const timeout = deadline == clock::time_point::max() ? INFINITE : remaining_ms(deadline);
				if (WaitForMultipleObjects(count, events.data(), FALSE, timeout) != WAIT_OBJECT_0) {
					CancelIoEx(file, &overlapped);
					GetOverlappedResult(file, &overlapped, &transferred, TRUE);
					return false;
				}
			}
			return GetOverlappedResult(file, &overlapped, &transferred, FALSE) != FALSE;
		}

		// a line, without its "\n"; nothing, if none came by the deadline
		std::optional<std::string> read_line(HANDLE pipe, HANDLE event, HANDLE stop, clock::time_point deadline) {
			std::string line{};
			std::array<char, 512> chunk{};
			while (line.size() < max_line) {
				OVERLAPPED overlapped{.hEvent = event};
				DWORD read{};
				auto const started =
				    ReadFile(pipe, chunk.data(), static_cast<DWORD>(chunk.size()), nullptr, &overlapped);
				if (!finish(pipe, overlapped, started, deadline, stop, read) || read == 0) return std::nullopt;
				line.append(chunk.data(), read);
				if (auto const end = line.find('\n'); end != std::string::npos) {
					line.resize(end);
					return line;
				}
			}
			return std::nullopt;
		}

		bool write_all(HANDLE pipe, std::string_view text, HANDLE event, HANDLE stop, clock::time_point deadline) {
			while (!text.empty()) {
				OVERLAPPED overlapped{.hEvent = event};
				DWORD written{};
				auto const started =
				    WriteFile(pipe, text.data(), static_cast<DWORD>(text.size()), nullptr, &overlapped);
				if (!finish(pipe, overlapped, started, deadline, stop, written) || written == 0) return false;
				text.remove_prefix(written);
			}
			return true;
		}

		// until the other end lets the pipe go, the deadline or the stop
		// event; whatever comes in the meantime is not needed
		void wait_for_close(HANDLE pipe, HANDLE event, HANDLE stop, clock::time_point deadline) {
			std::array<char, 64> chunk{};
			while (true) {
				OVERLAPPED overlapped{.hEvent = event};
				DWORD read{};
				auto const started =
				    ReadFile(pipe, chunk.data(), static_cast<DWORD>(chunk.size()), nullptr, &overlapped);
				if (!finish(pipe, overlapped, started, deadline, stop, read)) return;
			}
		}

		class pipe_listener final : public claim_listener {
		public:
			pipe_listener(std::wstring path,
			              security_ptr security,
			              handle_ptr first,
			              std::shared_ptr<activation_queue> queue)
			    : path_{std::move(path)}
			    , security_{std::move(security)}
			    , queue_{std::move(queue)}
			    , stop_{manual_event()}
			    , io_{manual_event()}
			    , thread_{[this, pipe = std::move(first)]() mutable { run(std::move(pipe)); }} {}

			~pipe_listener() override {
				SetEvent(stop_.get());
				thread_.join();
			}

			pipe_listener(pipe_listener const&) = delete;
			pipe_listener& operator=(pipe_listener const&) = delete;

		private:
			void run(handle_ptr pipe) {
				while (pipe) {
					OVERLAPPED overlapped{.hEvent = io_.get()};
					ResetEvent(io_.get());
					DWORD ignored{};
					auto const started = ConnectNamedPipe(pipe.get(), &overlapped);
					if (!finish(pipe.get(), overlapped, started, clock::time_point::max(), stop_.get(), ignored)) {
						// stopped; otherwise, the client may have left already
						if (WaitForSingleObject(stop_.get(), 0) == WAIT_OBJECT_0) return;
						DisconnectNamedPipe(pipe.get());
						continue;
					}

					// the next instance first, so the name is never free,
					// while the process runs; without it, the claim goes with
					// the instance served now
					auto next = create_pipe(path_, security_.get(), false);
					serve(pipe.get());
					DisconnectNamedPipe(pipe.get());
					pipe = std::move(next);
				}
			}

			void serve(HANDLE pipe) {
				auto const deadline = clock::now() + app::document_claim::default_timeout;
				auto const line = read_line(pipe, io_.get(), stop_.get(), deadline);
				if (!line) return;
				auto activation = parse_activation(*line);
				if (!activation) return;
				queue_->push(std::move(*activation));
				if (!write_all(pipe, std::string{answer} + "\n", io_.get(), stop_.get(), deadline)) return;
				// DisconnectNamedPipe() throws away what the client has not
				// read yet, the answer included: the client closes the pipe,
				// once it has it
				wait_for_close(pipe, io_.get(), stop_.get(), deadline);
			}

			std::wstring path_;
			security_ptr security_;
			std::shared_ptr<activation_queue> queue_;
			handle_ptr stop_;
			handle_ptr io_;
			// last: it uses everything above
			std::thread thread_;
		};
	}  // namespace

	own_result try_own(std::string const& name, std::shared_ptr<activation_queue> const& queue) {
		auto const sid = user_sid();
		if (sid.empty()) return {};
		auto security = pipe_security(sid);
		if (!security) return {};

		auto path = pipe_path(sid, name);
		auto first = create_pipe(path, security.get(), true);
		if (!first) {
			// the first instance is there already: another process has it
			auto const error = GetLastError();
			return {.status = error == ERROR_ACCESS_DENIED || error == ERROR_PIPE_BUSY ? own_status::taken
			                                                                           : own_status::failed};
		}
		return {
		    .status = own_status::owned,
		    .listener = std::make_unique<pipe_listener>(std::move(path), std::move(security), std::move(first), queue)};
	}

	ask_status ask_owner(std::string const& name, app::activation const& mine, std::chrono::milliseconds timeout) {
		auto const sid = user_sid();
		if (sid.empty()) return ask_status::failed;
		auto const path = pipe_path(sid, name);
		auto const deadline = clock::now() + timeout;

		handle_ptr pipe{};
		while (!pipe) {
			pipe = own_handle(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
			                              FILE_FLAG_OVERLAPPED, nullptr));
			if (pipe) break;

			auto const error = GetLastError();
			if (error == ERROR_FILE_NOT_FOUND) return ask_status::gone;
			// every instance is serving another run
			if (error != ERROR_PIPE_BUSY) return ask_status::failed;
			auto const left = remaining_ms(deadline);
			if (left == 0) return ask_status::unanswered;
			if (!WaitNamedPipeW(path.c_str(), left)) {
				if (GetLastError() == ERROR_FILE_NOT_FOUND) return ask_status::gone;
				return ask_status::unanswered;
			}
		}

		// a pipe of the same name made by another user is not the holder
		ULONG pid{};
		if (!GetNamedPipeServerProcessId(pipe.get(), &pid) || !same_user(pid)) return ask_status::failed;

		// this run was just started by the user, so it may take the focus;
		// it lets the holder take it instead
		AllowSetForegroundWindow(pid);

		auto const event = manual_event();
		if (!event) return ask_status::failed;
		if (!write_all(pipe.get(), activation_line(mine), event.get(), nullptr, deadline))
			return ask_status::unanswered;
		auto const line = read_line(pipe.get(), event.get(), nullptr, deadline);
		if (!line) return ask_status::unanswered;
		return *line == answer ? ask_status::activated : ask_status::failed;
	}

	app::activation own_activation() { return {}; }

	std::string document_key(std::filesystem::path const& document) {
		std::error_code ec{};
		auto path = std::filesystem::weakly_canonical(document, ec);
		if (ec) path = std::filesystem::absolute(document, ec);
		std::wstring text = path.native();

		// the final path, through the links, the substituted drives and the
		// short names; for an existing file only
		auto const file = own_handle(CreateFileW(text.c_str(), FILE_READ_ATTRIBUTES,
		                                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
		                                         OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
		if (file) {
			std::wstring final_path(MAX_PATH, L'\0');
			auto length = GetFinalPathNameByHandleW(file.get(), final_path.data(),
			                                        static_cast<DWORD>(final_path.size()), FILE_NAME_NORMALIZED);
			if (length >= final_path.size()) {
				final_path.resize(length);
				length = GetFinalPathNameByHandleW(file.get(), final_path.data(), static_cast<DWORD>(final_path.size()),
				                                   FILE_NAME_NORMALIZED);
			}
			if (length > 0 && length < final_path.size()) {
				final_path.resize(length);
				text = std::move(final_path);
			}
		}

		// the file systems of Windows do not tell the case apart, as a rule
		if (!text.empty()) {
			auto const size = static_cast<int>(text.size());
			std::wstring upper(text.size(), L'\0');
			if (LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, text.c_str(), size, upper.data(), size, nullptr,
			                  nullptr, 0) == size)
				text = std::move(upper);
		}
		return narrow(text);
	}
}  // namespace pyxel::detail
