// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "import_log.hpp"

#include <assimp/DefaultLogger.hpp>
#include <assimp/Logger.hpp>
#include <vector>

namespace pyxel::io::import_log {
	namespace {
		thread_local std::vector<log_line>* current = nullptr;

		class logger final : public Assimp::Logger {
		public:
			// the messages go to the captures only
			bool attachStream(Assimp::LogStream*, unsigned) override { return false; }
			bool detachStream(Assimp::LogStream*, unsigned) override { return false; }

		private:
			void OnDebug(char const* message) override { add(log_line::debug, message); }
			void OnVerboseDebug(char const* message) override { add(log_line::verbose, message); }
			void OnInfo(char const* message) override { add(log_line::info, message); }
			void OnWarn(char const* message) override { add(log_line::warning, message); }
			void OnError(char const* message) override { add(log_line::error, message); }

			static void add(log_line::kind level, char const* message) {
				if (current) current->push_back({.level = level, .text = message ? message : ""});
			}
		};

		// Assimp deletes the logger in DefaultLogger::kill(), if anyone
		// calls it; otherwise, it lives as long as the program
		void install() {
			static bool const installed = [] {
				if (!Assimp::DefaultLogger::isNullLogger()) return false;
				Assimp::DefaultLogger::set(new logger{});
				return true;
			}();
			static_cast<void>(installed);
		}
	}  // namespace

	capture::capture(std::vector<log_line>& out) : previous_{current} {
		install();
		current = &out;
	}

	capture::~capture() { current = previous_; }
}  // namespace pyxel::io::import_log
