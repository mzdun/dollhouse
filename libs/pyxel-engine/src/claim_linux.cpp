// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <format>
#include <memory>
#include <string>
#include <thread>
#include <utility>

#include "claim.hpp"

namespace pyxel::detail {
	namespace {
		using clock = std::chrono::steady_clock;

		// An owned file descriptor, closed with the object.
		class file_descriptor {
		public:
			file_descriptor() = default;
			explicit file_descriptor(int fd) noexcept : fd_{fd} {}
			file_descriptor(file_descriptor const&) = delete;
			file_descriptor& operator=(file_descriptor const&) = delete;
			file_descriptor(file_descriptor&& other) noexcept : fd_{std::exchange(other.fd_, -1)} {}
			file_descriptor& operator=(file_descriptor&& other) noexcept {
				if (this != &other) reset(std::exchange(other.fd_, -1));
				return *this;
			}
			~file_descriptor() { reset(); }

			void reset(int fd = -1) noexcept {
				if (fd_ >= 0) ::close(fd_);
				fd_ = fd;
			}
			int get() const noexcept { return fd_; }
			explicit operator bool() const noexcept { return fd_ >= 0; }

		private:
			int fd_{-1};
		};

		// "\0pyxel.<uid>.<name>": a name in the abstract namespace, with no
		// file behind it, which the system lets go with the last socket bound
		// to it; the uid tells the users apart, as the name is seen by every
		// process in the network namespace
		struct socket_address {
			sockaddr_un address{};
			socklen_t size{};

			explicit socket_address(std::string const& name) {
				auto const text = std::format("pyxel.{}.{}", ::getuid(), name);
				address.sun_family = AF_UNIX;
				// sun_path[0] stays '\0'
				auto const length = std::min(text.size(), sizeof(address.sun_path) - 1);
				std::memcpy(address.sun_path + 1, text.data(), length);
				size = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1 + length);
			}

			sockaddr const* get() const noexcept { return reinterpret_cast<sockaddr const*>(&address); }
		};

		file_descriptor new_socket() { return file_descriptor{::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0)}; }

		// the other end runs for the same user as this process
		bool same_user(int fd) {
			ucred credentials{};
			socklen_t size = sizeof(credentials);
			if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &size) != 0) return false;
			return credentials.uid == ::getuid();
		}

		// waits for `events` on the socket, until the deadline or the stop
		// descriptor; false, if they did not come
		bool wait_for(int fd, short events, clock::time_point deadline, int stop) {
			while (true) {
				auto const left = std::chrono::ceil<std::chrono::milliseconds>(deadline - clock::now()).count();
				if (left <= 0) return false;
				std::array fds{pollfd{.fd = fd, .events = events, .revents = 0},
				               pollfd{.fd = stop, .events = POLLIN, .revents = 0}};
				auto const count = stop >= 0 ? nfds_t{2} : nfds_t{1};
				auto const ready = ::poll(fds.data(), count, static_cast<int>(left));
				if (ready < 0 && errno == EINTR) continue;
				if (ready <= 0 || fds[1].revents != 0) return false;
				return fds[0].revents != 0;
			}
		}

		// a line, without its "\n"; nothing, if none came by the deadline
		std::optional<std::string> read_line(int fd, clock::time_point deadline, int stop) {
			std::string line{};
			std::array<char, 512> chunk{};
			while (line.size() < max_line) {
				if (!wait_for(fd, POLLIN, deadline, stop)) return std::nullopt;
				auto const read = ::recv(fd, chunk.data(), chunk.size(), MSG_DONTWAIT);
				if (read < 0 && (errno == EINTR || errno == EAGAIN)) continue;
				if (read <= 0) return std::nullopt;
				line.append(chunk.data(), static_cast<size_t>(read));
				if (auto const end = line.find('\n'); end != std::string::npos) {
					line.resize(end);
					return line;
				}
			}
			// GCOV_EXCL_START
			[[unlikely]];
			return std::nullopt;
			// GCOV_EXCL_STOP
		}

		bool write_all(int fd, std::string_view text, clock::time_point deadline, int stop) {
			while (!text.empty()) {
				if (!wait_for(fd, POLLOUT, deadline, stop)) return false;
				auto const written = ::send(fd, text.data(), text.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
				if (written < 0 && (errno == EINTR || errno == EAGAIN)) continue;
				if (written <= 0) return false;
				text.remove_prefix(static_cast<size_t>(written));
			}
			return true;
		}

		class socket_listener final : public claim_listener {
		public:
			socket_listener(file_descriptor socket, file_descriptor stop, std::shared_ptr<activation_queue> queue)
			    : socket_{std::move(socket)}
			    , stop_{std::move(stop)}
			    , queue_{std::move(queue)}
			    , thread_{[this] { run(); }} {}

			~socket_listener() override {
				std::uint64_t const one = 1;
				[[maybe_unused]] auto const written = ::write(stop_.get(), &one, sizeof(one));
				thread_.join();
			}

			socket_listener(socket_listener const&) = delete;
			socket_listener& operator=(socket_listener const&) = delete;

		private:
			void run() {
				while (true) {
					std::array fds{pollfd{.fd = socket_.get(), .events = POLLIN, .revents = 0},
					               pollfd{.fd = stop_.get(), .events = POLLIN, .revents = 0}};
					auto const ready = ::poll(fds.data(), fds.size(), -1);
					if (ready < 0) {
						// GCOV_EXCL_START
						if (errno == EINTR) {
							[[unlikely]];
							continue;
						}
						// GCOV_EXCL_STOP
						return;
					}
					if (fds[1].revents != 0) return;
					if ((fds[0].revents & POLLIN) == 0) continue;

					file_descriptor client{::accept4(socket_.get(), nullptr, nullptr, SOCK_CLOEXEC)};
					if (client && same_user(client.get())) serve(client.get());
				}
			}

			void serve(int client) {
				auto const deadline = clock::now() + app::document_claim::default_timeout;
				auto const line = read_line(client, deadline, stop_.get());
				if (!line) return;
				auto activation = parse_activation(*line);
				if (!activation) return;
				queue_->push(std::move(*activation));
				write_all(client, std::string{answer} + "\n", deadline, stop_.get());
			}

			file_descriptor socket_;
			file_descriptor stop_;
			std::shared_ptr<activation_queue> queue_;
			// last: it uses everything above
			std::thread thread_;
		};
	}  // namespace

	own_result try_own(std::string const& name, std::shared_ptr<activation_queue> const& queue) {
		auto socket = new_socket();
		if (!socket) return {};
		socket_address const address{name};
		if (::bind(socket.get(), address.get(), address.size) != 0)
			return {.status = errno == EADDRINUSE ? own_status::taken : own_status::failed};
		if (::listen(socket.get(), SOMAXCONN) != 0) return {};

		file_descriptor stop{::eventfd(0, EFD_CLOEXEC)};
		if (!stop) return {};
		return {.status = own_status::owned,
		        .listener = std::make_unique<socket_listener>(std::move(socket), std::move(stop), queue)};
	}

	ask_status ask_owner(std::string const& name, app::activation const& mine, std::chrono::milliseconds timeout) {
		auto const deadline = clock::now() + timeout;
		auto socket = new_socket();
		if (!socket) return ask_status::failed;

		// a holder, which does not accept, blocks the connect() once its
		// backlog is full; the timeout ends it
		// in the types of timeval, which differ between systems
		auto const seconds = std::chrono::duration_cast<std::chrono::duration<time_t>>(timeout);
		auto const micro =
		    std::chrono::duration_cast<std::chrono::duration<suseconds_t, std::micro>>(timeout - seconds);
		timeval const limit{.tv_sec = seconds.count(), .tv_usec = micro.count()};
		::setsockopt(socket.get(), SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));

		socket_address const address{name};
		while (::connect(socket.get(), address.get(), address.size) != 0) {
			// GCOV_EXCL_START
			[[unlikely]];
			if (errno == EINTR) continue;
			// nothing bound to the name, or bound, but not listening yet
			if (errno == ECONNREFUSED || errno == ENOENT) return ask_status::gone;
			if (errno == EAGAIN || errno == ETIMEDOUT) return ask_status::unanswered;
			return ask_status::failed;
			// GCOV_EXCL_STOP
		}

		// a name of another user (see socket_address) is not the holder
		if (!same_user(socket.get())) return ask_status::failed;

		if (!write_all(socket.get(), activation_line(mine), deadline, -1)) return ask_status::unanswered;
		auto const line = read_line(socket.get(), deadline, -1);
		if (!line) return ask_status::unanswered;
		return *line == answer ? ask_status::activated : ask_status::failed;
	}

	app::activation own_activation() {
		for (auto const* variable : {"XDG_ACTIVATION_TOKEN", "DESKTOP_STARTUP_ID"}) {
			if (auto const* token = std::getenv(variable); token && *token) return {.token = token};
		}
		return {};
	}

	std::string document_key(std::filesystem::path const& document) {
		std::error_code ec{};
		auto path = std::filesystem::weakly_canonical(document, ec);
		if (ec) path = std::filesystem::absolute(document, ec);
		return path.string();
	}
}  // namespace pyxel::detail
