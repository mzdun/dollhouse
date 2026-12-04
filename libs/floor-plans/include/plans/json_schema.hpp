// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <memory>
#include <ryml.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace plans {
	struct schema_error {
		std::string message{};
	};

	// A JSON Schema of draft 2020-12, checking the YAML of the project
	// files as rapidyaml reads it, so every error keeps its place in the
	// file. A scalar of YAML is typed by the core schema of YAML 1.2: `8`
	// is an integer, `'8'` a string.
	//
	// Only the keywords the house schema needs are checked: `$ref` (within
	// the schema), `type`, `const`, `enum`, `properties`,
	// `additionalProperties`, `unevaluatedProperties`, `required`,
	// `minProperties`, `maxProperties`, `propertyNames`, `prefixItems`,
	// `items`, `minItems`, `maxItems`, `minLength`, `maxLength`, `pattern`,
	// `minimum`, `maximum`, `exclusiveMinimum`, `exclusiveMaximum`,
	// `multipleOf`, `allOf`, `anyOf`, `oneOf`, `not`, `if`, `then` and
	// `else`. The annotations (`$schema`, `$id`, `$defs`, `$comment`,
	// `title`, `description`, `default` and `examples`) are skipped. A
	// schema using any other keyword is refused, so that a check is never
	// left out without a word.
	class json_schema {
	public:
		struct error {
			// the value that is wrong; an entry of a mapping is found by its
			// key
			ryml::ConstNodeRef node{};
			// names the value by its path in the file, e.g.
			// "`walls[0].length` must be larger than 0"
			std::string message{};
		};

		// throws schema_error for a text that is not JSON, a `$ref` leading
		// nowhere, a `pattern` that is not a regular expression, a `const`
		// or an `enum` that is not a scalar, or a keyword not checked here
		explicit json_schema(std::string_view json);
		~json_schema();

		json_schema(json_schema&&) noexcept;
		json_schema& operator=(json_schema&&) noexcept;

		// the errors of `instance`, in the order of the document and of
		// the keywords
		std::vector<error> validate(ryml::ConstNodeRef const& instance) const;

	private:
		struct impl;
		std::unique_ptr<impl> impl_;
	};

	// schemas/house.schema.json, built into the library
	json_schema const& house_schema();
}  // namespace plans
