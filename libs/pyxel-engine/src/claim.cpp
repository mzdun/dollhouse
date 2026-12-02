// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "claim.hpp"

#include <algorithm>
#include <format>
#include <memory>
#include <string>
#include <thread>
#include <utility>

namespace pyxel::detail {
	void activation_queue::push(app::activation activation) {
		std::lock_guard lock{mutex_};
		last_ = std::move(activation);
	}

	std::optional<app::activation> activation_queue::take() {
		std::lock_guard lock{mutex_};
		return std::exchange(last_, std::nullopt);
	}

	claim_listener::~claim_listener() = default;

	std::uint64_t fnv1a(std::string_view text) noexcept {
		std::uint64_t hash = 0xcbf2'9ce4'8422'2325;
		for (auto const ch : text) {
			hash ^= static_cast<unsigned char>(ch);
			hash *= 0x0000'0100'0000'01b3;
		}
		return hash;
	}

	std::string claim_name(std::string_view app, std::string_view key) {
		static constexpr std::size_t max_app = 32;

		std::string result{};
		for (auto const ch : app.substr(0, max_app)) {
			auto const allowed = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
			                     ch == '-' || ch == '_';
			result.push_back(allowed ? ch : '_');
		}
		return std::format("{}.{:016x}", result, fnv1a(key));
	}

	namespace {
		constexpr std::string_view request = "activate";

		bool has_control(std::string_view text) {
			return std::ranges::any_of(text,
			                           [](char ch) { return static_cast<unsigned char>(ch) < 0x20 || ch == 0x7f; });
		}
	}  // namespace

	std::string activation_line(app::activation const& activation) {
		if (has_control(activation.token) || activation.token.size() + request.size() + 2 > max_line)
			return std::format("{} \n", request);
		return std::format("{} {}\n", request, activation.token);
	}

	std::optional<app::activation> parse_activation(std::string_view line) {
		if (!line.starts_with(request)) return std::nullopt;
		line.remove_prefix(request.size());
		if (line.empty()) return app::activation{};
		if (line.front() != ' ' || has_control(line)) return std::nullopt;
		return app::activation{.token = std::string{line.substr(1)}};
	}
}  // namespace pyxel::detail

namespace pyxel::app {
	document_claim::document_claim() noexcept = default;
	document_claim::~document_claim() = default;
	document_claim::document_claim(document_claim&&) noexcept = default;
	document_claim& document_claim::operator=(document_claim&&) noexcept = default;

	document_claim::document_claim(claim_status status,
	                               std::unique_ptr<detail::claim_listener> listener,
	                               std::shared_ptr<detail::activation_queue> queue) noexcept
	    : status_{status}, queue_{std::move(queue)}, listener_{std::move(listener)} {}

	document_claim document_claim::claim(std::string_view app,
	                                     std::filesystem::path const& document,
	                                     std::chrono::milliseconds timeout) {
		// the holder may let the name go between the two steps, or (on Linux)
		// may have it, but not listen on it yet; both take another round
		static constexpr int rounds = 5;
		static constexpr std::chrono::milliseconds between_rounds{20};

		auto const name = detail::claim_name(app, detail::document_key(document));
		auto const mine = detail::own_activation();
		auto queue = std::make_shared<detail::activation_queue>();

		for (int round = 0; round < rounds; ++round) {
			if (round > 0) std::this_thread::sleep_for(between_rounds);

			auto owning = detail::try_own(name, queue);
			if (owning.status == detail::own_status::owned)
				return {claim_status::owned, std::move(owning.listener), std::move(queue)};
			if (owning.status == detail::own_status::failed) return {};

			switch (detail::ask_owner(name, mine, timeout)) {
				case detail::ask_status::activated:
					return {claim_status::activated, nullptr, nullptr};
				case detail::ask_status::unanswered:
					return {claim_status::unanswered, nullptr, nullptr};
				case detail::ask_status::failed:
					return {};
				case detail::ask_status::gone:
					break;
			}
		}
		return {};
	}

	std::optional<activation> document_claim::take_activation() {
		if (!queue_) return std::nullopt;
		return queue_->take();
	}
}  // namespace pyxel::app
