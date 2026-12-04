// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <format>
#include <plans/json_schema.hpp>
#include <plans/project.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace plans::testing {
	using ::testing::ElementsAre;
	using ::testing::HasSubstr;
	using ::testing::IsEmpty;

	namespace {
		// "<line>:<column>: <message>" for each error of `yaml`
		std::vector<std::string> check(std::string_view schema, std::string_view yaml) {
			json_schema const validator{schema};
			source_file const file{"test.yaml", std::string{yaml}};
			std::vector<std::string> result{};
			for (auto const& item : validator.validate(file.root())) {
				auto const where = file.where(item.node);
				result.push_back(std::format("{}:{}: {}", where.line, where.column, item.message));
			}
			return result;
		}

		// the messages alone
		std::vector<std::string> messages(std::string_view schema, std::string_view yaml) {
			json_schema const validator{schema};
			source_file const file{"test.yaml", std::string{yaml}};
			std::vector<std::string> result{};
			for (auto const& item : validator.validate(file.root()))
				result.push_back(item.message);
			return result;
		}

		std::string refusal(std::string_view schema) {
			try {
				json_schema const validator{schema};
			} catch (schema_error const& error) {
				return error.message;
			}
			return "<accepted>";
		}
	}  // namespace

	TEST(json_schema, house_schema_is_read) { EXPECT_NO_THROW(house_schema()); }

	TEST(json_schema, refused_schemas) {
		EXPECT_THAT(refusal("{"), HasSubstr("the schema is not JSON"));
		EXPECT_EQ("the schema uses `uniqueItems`, which is not checked", refusal(R"({"uniqueItems": true})"));
		EXPECT_EQ("`#/$defs/x` leads nowhere", refusal(R"({"$ref": "#/$defs/x"})"));
		EXPECT_EQ("`#/type/x` leads nowhere", refusal(R"({"type": "string", "not": {"$ref": "#/type/x"}})"));
		EXPECT_EQ("`other.json` points outside the schema", refusal(R"({"$ref": "other.json"})"));
		EXPECT_EQ("`#x` is not a JSON Pointer", refusal(R"({"$ref": "#x"})"));
		EXPECT_THAT(refusal(R"({"pattern": "(("})"), HasSubstr("`((` is not a regular expression"));
		EXPECT_EQ("a `const` or an `enum` value must be a scalar", refusal(R"({"const": [1]})"));
		EXPECT_EQ("a `const` or an `enum` value must be a scalar", refusal(R"({"enum": [{}]})"));
		EXPECT_EQ("a schema must be a map, `true` or `false`", refusal(R"({"not": 1})"));
		EXPECT_EQ("<accepted>", refusal(R"({"$defs": {"a/b": {}, "c~d": {}}, "allOf": [{"$ref": "#/$defs/a~1b"},
		                                     {"$ref": "#/$defs/c~0d"}, {"$ref": "#"}]})"));
	}

	TEST(json_schema, yaml_types) {
		auto const integer = R"({"type": "integer"})";
		EXPECT_THAT(messages(integer, "8"), IsEmpty());
		EXPECT_THAT(messages(integer, "-8.0"), IsEmpty());
		EXPECT_THAT(messages(integer, "+0x1F"), ElementsAre("the file must be an integer"));
		EXPECT_THAT(messages(integer, "0x1F"), IsEmpty());
		EXPECT_THAT(messages(integer, "0o17"), IsEmpty());
		EXPECT_THAT(messages(integer, "0o18"), ElementsAre("the file must be an integer"));
		EXPECT_THAT(messages(integer, "0x"), ElementsAre("the file must be an integer"));
		EXPECT_THAT(messages(integer, "'8'"), ElementsAre("the file must be an integer"));
		EXPECT_THAT(messages(integer, "\"8\""), ElementsAre("the file must be an integer"));
		EXPECT_THAT(messages(integer, "8.5"), ElementsAre("the file must be an integer"));

		auto const number = R"({"type": "number"})";
		for (auto const text : {"8", "-.5", "+1.", "1e3", "1.5E-3", ".inf", "-.Inf", ".NaN", "1e999"})
			EXPECT_THAT(messages(number, text), IsEmpty()) << text;
		for (auto const text : {"1.2.3", "e3", "1e", ".", "-", "1e+", "|\n  8\n", ">\n  8\n", "eight"})
			EXPECT_THAT(messages(number, text), ElementsAre("the file must be a number")) << text;

		auto const boolean = R"({"type": "boolean"})";
		for (auto const text : {"true", "True", "TRUE", "false", "False", "FALSE"})
			EXPECT_THAT(messages(boolean, text), IsEmpty()) << text;
		for (auto const text : {"yes", "'true'", "1"})
			EXPECT_THAT(messages(boolean, text), ElementsAre("the file must be `true` or `false`")) << text;

		auto const null = R"({"type": "null"})";
		for (auto const text : {"~", "null", "key: ~\n"}) {
			auto const yaml = std::string{text};
			if (yaml.starts_with("key"))
				EXPECT_THAT(messages(R"({"properties": {"key": {"type": "null"}}})", yaml), IsEmpty());
			else
				EXPECT_THAT(messages(null, yaml), IsEmpty()) << text;
		}
		EXPECT_THAT(messages(null, "'~'"), ElementsAre("the file must be null"));

		EXPECT_THAT(messages(R"({"type": ["string", "array"]})", "{}"),
		            ElementsAre("the file must be a string or a list"));
		EXPECT_THAT(messages(R"({"type": ["string", "array"]})", "[]"), IsEmpty());
		EXPECT_THAT(messages(R"({"type": "object"})", "[]"), ElementsAre("the file must be a map"));
	}

	TEST(json_schema, const_and_enum) {
		auto const schema = R"({"properties": {
			"version": {"const": 1},
			"flag": {"const": true},
			"empty": {"const": null},
			"side": {"enum": ["left", "right"]},
			"three": {"enum": ["a", 2, false]}
		}})";
		EXPECT_THAT(messages(schema, "{version: 1.0, flag: True, empty: ~, side: left, three: 2}"), IsEmpty());
		EXPECT_THAT(messages(schema, "{version: '1', flag: false, empty: 0, side: up, three: b}"),
		            ElementsAre("`version` must be `1`", "`flag` must be `true`", "`empty` must be null",
		                        "`side` must be `left` or `right`", "`three` must be `a`, `2` or `false`"));
		EXPECT_THAT(messages(schema, "{flag: yes}"), ElementsAre("`flag` must be `true`"));
	}

	TEST(json_schema, objects) {
		auto const schema = R"({
			"type": "object",
			"properties": {
				"walls": {
					"type": "array",
					"items": {
						"type": "object",
						"properties": {"name": {"type": "string"}, "length": {"type": "number"}},
						"required": ["name", "length"],
						"additionalProperties": false
					}
				},
				"models": {
					"propertyNames": {"type": "string", "minLength": 1},
					"additionalProperties": {"type": "string"},
					"minProperties": 1,
					"maxProperties": 2
				},
				"one": {"maxProperties": 1}
			},
			"additionalProperties": false
		})";
		EXPECT_THAT(
		    check(schema, R"(walls:
  - name: W1
    lenght: 10
  - name: W2
    length: ten
models:
  "": a
  door: [b]
  window: c
one: {a: 1, b: 2}
title: x
)"),
		    ElementsAre("2:5: `walls[0]` needs `length`", "3:5: `walls[0]` has an unknown property `lenght`",
		                "5:5: `walls[1].length` must be a number", "7:4: the key `` of `models` must not be empty",
		                "8:3: `models.door` must be a string", "6:1: `models` must have at most 2 properties",
		                "10:1: `one` must have at most 1 property", "11:1: the file has an unknown property `title`"));
		EXPECT_THAT(messages(schema, "models: {}"), ElementsAre("`models` must have at least 1 property"));
	}

	TEST(json_schema, unevaluated_properties) {
		auto const schema = R"({
			"$defs": {"base": {"properties": {"name": {"type": "string"}, "model": {}}}},
			"$ref": "#/$defs/base",
			"properties": {"room": {}, "model": false},
			"if": {"required": ["kind"]},
			"then": {"properties": {"kind": {}}},
			"unevaluatedProperties": {"type": "number"}
		})";
		EXPECT_THAT(messages(schema, "{name: a, room: b, kind: c, extra: 1}"), IsEmpty());
		EXPECT_THAT(messages(schema, "{model: m, extra: x}"),
		            ElementsAre("`model` is not allowed here", "`extra` must be a number"));
		EXPECT_THAT(messages(R"({"unevaluatedProperties": false})", "{a: 1}"),
		            ElementsAre("the file has an unknown property `a`"));
		EXPECT_THAT(messages(R"({"unevaluatedProperties": false})", "[1]"), IsEmpty());
	}

	TEST(json_schema, arrays) {
		auto const schema = R"({
			"type": "array",
			"prefixItems": [{"type": "number"}, {"type": "string"}],
			"items": {"type": "boolean"},
			"minItems": 2,
			"maxItems": 3
		})";
		EXPECT_THAT(messages(schema, "[1, a]"), IsEmpty());
		EXPECT_THAT(messages(schema, "[1, a, true]"), IsEmpty());
		EXPECT_THAT(messages(schema, "[a, 1, 2, x]"),
		            ElementsAre("`[0]` must be a number", "`[1]` must be a string", "`[2]` must be `true` or `false`",
		                        "`[3]` must be `true` or `false`", "the file must have at most 3 items"));
		EXPECT_THAT(messages(schema, "[1]"), ElementsAre("the file must have at least 2 items"));
		EXPECT_THAT(messages(R"({"minItems": 1})", "[]"), ElementsAre("the file must have at least 1 item"));
		EXPECT_THAT(messages(R"({"items": {"type": "string"}})", "{a: [1, x]}"), IsEmpty());
		EXPECT_THAT(messages(R"({"properties": {"a": {"items": {"type": "string"}}}})", "{a: [x, 1]}"),
		            ElementsAre("`a[1]` must be a string"));
	}

	TEST(json_schema, strings) {
		auto const schema = R"json({"properties": {
			"name": {"minLength": 1, "maxLength": 3},
			"long": {"minLength": 2, "maxLength": 1},
			"path": {"pattern": "^(?![/\\\\])", "description": "Relative path."},
			"bare": {"pattern": "^[^/]+$"}
		}})json";
		EXPECT_THAT(messages(schema, "{name: żół, path: a/b, bare: x}"), IsEmpty());
		EXPECT_THAT(
		    messages(schema, "{name: '', long: x, path: /a, bare: a/b}"),
		    ElementsAre("`name` must not be empty", "`long` must be at least 2 characters long",
		                "`path` does not match `^(?![/\\\\])` (Relative path.)", "`bare` does not match `^[^/]+$`"));
		EXPECT_THAT(messages(schema, "{name: abcd, long: xy, path: '\\a'}"),
		            ElementsAre("`name` must be at most 3 characters long", "`long` must be at most 1 character long",
		                        "`path` does not match `^(?![/\\\\])` (Relative path.)"));
		EXPECT_THAT(messages(R"({"minLength": 1})", "1"), IsEmpty());
	}

	TEST(json_schema, numbers) {
		auto const schema = R"({"properties": {
			"min": {"minimum": 0},
			"max": {"maximum": 1},
			"over": {"exclusiveMinimum": 0},
			"under": {"exclusiveMaximum": 180},
			"right": {"multipleOf": 90},
			"half": {"multipleOf": 0.5}
		}})";
		EXPECT_THAT(messages(schema, "{min: 0, max: 1, over: 0.1, under: 179.9, right: -270, half: 2.5}"), IsEmpty());
		EXPECT_THAT(messages(schema, "{min: -1, max: 1.5, over: 0, under: 180, right: 45, half: 0.3}"),
		            ElementsAre("`min` must be at least 0", "`max` must be at most 1", "`over` must be larger than 0",
		                        "`under` must be smaller than 180", "`right` must be a multiple of 90",
		                        "`half` must be a multiple of 0.5"));
		EXPECT_THAT(messages(schema, "{min: x}"), IsEmpty());
	}

	TEST(json_schema, one_of) {
		auto const schema = R"({
			"$defs": {
				"point": {"type": "array", "items": {"type": "number"}, "minItems": 2, "maxItems": 2},
				"named": {"$ref": "#/$defs/point"}
			},
			"properties": {
				"origin": {"oneOf": [
					{"$ref": "#/$defs/named"},
					{"type": "object", "properties": {"from": {"type": "string"}}, "required": ["from"]}
				]},
				"strip": {"oneOf": [{"const": "none"}, {"type": "object"}]},
				"side": {"oneOf": [{"type": "number"}, {"enum": ["left", "right"]}]},
				"any": {"oneOf": [{"required": ["a"]}, {"minProperties": 3}]},
				"sky": {"oneOf": [{"required": ["cube"]}, {"required": ["cross"]}, {"required": ["hdri"]}]},
				"some": {"anyOf": [{"type": "string"}, {"type": "number"}]},
				"many": {"oneOf": [{"type": "number"}, {"type": "integer"}]},
				"never": {"oneOf": [false, {"type": "string"}]},
				"shaped": {"oneOf": [{"type": "string"}, {"minLength": 3}]}
			}
		})";
		EXPECT_THAT(messages(schema, "{origin: [1, 2], strip: none, side: left, sky: {cube: x}, some: 1, many: 1.5}"),
		            IsEmpty());
		EXPECT_THAT(messages(schema, "{origin: {from: W1}, strip: {}, side: 90, any: {a: 1}}"), IsEmpty());
		EXPECT_THAT(messages(schema, "{origin: [1, 2, 3], strip: some, side: up}"),
		            ElementsAre("`origin` must have at most 2 items", "`strip` must be `none` or a map",
		                        "`side` must be a number, `left` or `right`"));
		EXPECT_THAT(messages(schema, "{origin: {}, any: {b: 1}}"),
		            ElementsAre("`origin` needs `from`", "`any` needs `a`"));
		EXPECT_THAT(messages(schema, "{origin: x, some: [], many: 1, never: 1}"),
		            ElementsAre("`origin` must be a list or a map", "`some` must be a string or a number",
		                        "`many` matches more than one of its forms", "`never` must be a string"));
		EXPECT_THAT(messages(schema, "{sky: {cube: a, hdri: b}, any: {a: 1, b: 2, c: 3}}"),
		            ElementsAre("`sky` must have only one of `cube`, `cross` or `hdri`",
		                        "`any` matches more than one of its forms"));
		EXPECT_THAT(messages(schema, "{sky: {}}"), ElementsAre("`sky` needs `cube`"));
		EXPECT_THAT(messages(schema, "{shaped: 1}"), IsEmpty());
		EXPECT_THAT(messages(schema, "{never: []}"), ElementsAre("`never` must be a string"));
	}

	TEST(json_schema, not_and_if) {
		auto const schema = R"({"properties": {
			"tiles": {"not": {"required": ["offset.x", "offset.y"]}},
			"one": {"not": {"required": ["a"]}},
			"other": {"not": {"type": "string"}},
			"wall": {
				"if": {"properties": {"invisible": {"const": true}}, "required": ["invisible"]},
				"then": {"properties": {"width": false}},
				"else": {"required": ["width"]}
			}
		}})";
		EXPECT_THAT(messages(schema, "{tiles: {offset.x: 1}, one: {}, other: 1, wall: {width: 1}}"), IsEmpty());
		EXPECT_THAT(messages(schema, "{tiles: {offset.x: 1, offset.y: 2}, one: {a: 1}, other: x}"),
		            ElementsAre("`tiles` must not have `offset.x` and `offset.y` together", "`one` must not have `a`",
		                        "`other` must not match the form it has"));
		EXPECT_THAT(messages(schema, "{wall: {invisible: true, width: 1}}"),
		            ElementsAre("`wall.width` is not allowed here"));
		EXPECT_THAT(messages(schema, "{wall: {invisible: false}}"), ElementsAre("`wall` needs `width`"));
		EXPECT_THAT(messages(R"({"if": {"type": "string"}, "then": {"minLength": 2}})", "a"),
		            ElementsAre("the file must be at least 2 characters long"));
		EXPECT_THAT(messages(R"({"if": {"type": "string"}})", "a"), IsEmpty());
	}

	TEST(json_schema, one_of_type_lists) {
		EXPECT_THAT(messages(R"({"oneOf": [{"type": ["string", "number"]}, {"type": "object"}]})", "[]"),
		            ElementsAre("the file must be a string, a number or a map"));
	}

	TEST(json_schema, moved) {
		json_schema first{R"({"type": "string"})"};
		json_schema second{std::move(first)};
		first = std::move(second);
		source_file const file{"test.yaml", "1"};
		EXPECT_EQ(1u, first.validate(file.root()).size());
	}

	TEST(json_schema, boolean_schemas) {
		EXPECT_THAT(messages("true", "{a: 1}"), IsEmpty());
		EXPECT_THAT(messages("false", "{a: 1}"), ElementsAre("the file is not allowed here"));
	}
}  // namespace plans::testing
