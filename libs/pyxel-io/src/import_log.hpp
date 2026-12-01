// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <pyxel/io/import.hpp>
#include <vector>

namespace pyxel::io::import_log {
	// Keeps what Assimp logs on this thread, while it lives, in `out`. The
	// logger of Assimp is global: the first capture sets one of ours, which
	// hands each message to the capture of the thread logging it, so the
	// imports on other threads keep their messages apart. A logger set by
	// someone else stays, and nothing is captured.
	class capture {
	public:
		explicit capture(std::vector<log_line>& out);
		~capture();

		capture(capture const&) = delete;
		capture& operator=(capture const&) = delete;

	private:
		std::vector<log_line>* previous_;
	};
}  // namespace pyxel::io::import_log
