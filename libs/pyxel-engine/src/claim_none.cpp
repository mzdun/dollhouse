// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <memory>
#include <string>

#include "claim.hpp"

// No claims on this system yet: every run goes on as if it held its document.
namespace pyxel::detail {
	own_result try_own(std::string const&, std::shared_ptr<activation_queue> const&) { return {}; }

	ask_status ask_owner(std::string const&, app::activation const&, std::chrono::milliseconds) {
		return ask_status::failed;
	}

	app::activation own_activation() { return {}; }

	std::string document_key(std::filesystem::path const& document) {
		std::error_code ec{};
		auto path = std::filesystem::weakly_canonical(document, ec);
		if (ec) path = std::filesystem::absolute(document, ec);
		return path.string();
	}
}  // namespace pyxel::detail
