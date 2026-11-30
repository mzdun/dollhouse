// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <assimp/IOStream.hpp>
#include <assimp/IOSystem.hpp>
#include <cstddef>
#include <cstring>
#include <string>

// the file system the gltf2-pyxel exporter gives Assimp's glTF 2 exporter,
// to keep the JSON document in memory
namespace pyxel::io::gltf2 {
	// writes into a string owned by someone else; Assimp's glTF 2 writer
	// deletes its streams, instead of closing them
	class memory_stream final : public Assimp::IOStream {
	public:
		explicit memory_stream(std::string& data) : data_{data} { data_.clear(); }

		size_t Read(void*, size_t, size_t) override { return 0; }

		size_t Write(void const* buffer, size_t size, size_t count) override {
			if (size == 0 || count == 0) return 0;
			auto const bytes = size * count;
			if (position_ + bytes > data_.size()) data_.resize(position_ + bytes);
			std::memcpy(data_.data() + position_, buffer, bytes);
			position_ += bytes;
			return count;
		}

		aiReturn Seek(size_t offset, aiOrigin origin) override {
			size_t base = 0;
			switch (origin) {
				case aiOrigin_SET:
					break;
				case aiOrigin_CUR:
					base = position_;
					break;
				case aiOrigin_END:
					base = data_.size();
					break;
				default:
					return aiReturn_FAILURE;
			}
			if (base + offset > data_.size()) return aiReturn_FAILURE;
			position_ = base + offset;
			return aiReturn_SUCCESS;
		}

		size_t Tell() const override { return position_; }
		size_t FileSize() const override { return data_.size(); }
		void Flush() override {}

	private:
		std::string& data_;
		size_t position_{};
	};

	// The file system of the exporter, except for the `.gltf` file itself,
	// which goes to `json`; the `.bin` files of the buffers are written
	// as they are
	class json_capture final : public Assimp::IOSystem {
	public:
		json_capture(Assimp::IOSystem& io, char const* path, std::string& json) : io_{io}, path_{path}, json_{json} {}

		bool Exists(char const* file) const override { return io_.Exists(file); }
		char getOsSeparator() const override { return io_.getOsSeparator(); }

		Assimp::IOStream* Open(char const* file, char const* mode) override {
			if (io_.ComparePaths(file, path_.c_str())) return new memory_stream{json_};
			return io_.Open(file, mode);
		}

		void Close(Assimp::IOStream* file) override {
			if (dynamic_cast<memory_stream*>(file)) {
				delete file;
				return;
			}
			io_.Close(file);
		}

		bool ComparePaths(char const* one, char const* second) const override { return io_.ComparePaths(one, second); }
		bool PushDirectory(std::string const& path) override { return io_.PushDirectory(path); }
		std::string const& CurrentDirectory() const override { return io_.CurrentDirectory(); }
		size_t StackSize() const override { return io_.StackSize(); }
		bool PopDirectory() override { return io_.PopDirectory(); }
		bool CreateDirectory(std::string const& path) override { return io_.CreateDirectory(path); }
		bool ChangeDirectory(std::string const& path) override { return io_.ChangeDirectory(path); }
		bool DeleteFile(std::string const& file) override { return io_.DeleteFile(file); }

	private:
		Assimp::IOSystem& io_;
		std::string path_;
		std::string& json_;
	};
}  // namespace pyxel::io::gltf2
