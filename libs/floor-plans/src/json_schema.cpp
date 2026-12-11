// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <plans/json_schema.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "house_schema.hpp"
#include "yaml.hpp"

namespace plans {
	using namespace std::literals;

	namespace {
		using yaml::kind;
		using yaml::view;

		constexpr std::array annotations{"$schema"sv, "$id"sv,         "$defs"sv,   "$comment"sv,
		                                 "title"sv,   "description"sv, "default"sv, "examples"sv};

		// keywords holding one schema
		constexpr std::array single_schemas{"additionalProperties"sv,
		                                    "unevaluatedProperties"sv,
		                                    "propertyNames"sv,
		                                    "items"sv,
		                                    "not"sv,
		                                    "if"sv,
		                                    "then"sv,
		                                    "else"sv};
		// keywords holding a list of schemas
		constexpr std::array schema_lists{"prefixItems"sv, "allOf"sv, "anyOf"sv, "oneOf"sv};
		// keywords holding a map of schemas
		constexpr std::array schema_maps{"properties"sv, "$defs"sv};
		// keywords with a value of their own
		constexpr std::array assertions{"$ref"sv,
		                                "type"sv,
		                                "const"sv,
		                                "enum"sv,
		                                "required"sv,
		                                "minProperties"sv,
		                                "maxProperties"sv,
		                                "minItems"sv,
		                                "maxItems"sv,
		                                "minLength"sv,
		                                "maxLength"sv,
		                                "pattern"sv,
		                                "minimum"sv,
		                                "maximum"sv,
		                                "exclusiveMinimum"sv,
		                                "exclusiveMaximum"sv,
		                                "multipleOf"sv};

		bool contains(auto const& list, std::string_view name) { return std::ranges::find(list, name) != list.end(); }

		// the name of a property, as JSON Pointer writes it
		std::string unescape_pointer(std::string_view part) {
			std::string result{};
			for (size_t index = 0; index < part.size(); ++index) {
				if (part[index] == '~' && index + 1 < part.size()) {
					result.push_back(part[index + 1] == '1' ? '/' : '~');
					++index;
					continue;
				}
				result.push_back(part[index]);
			}
			return result;
		}

		std::string type_name(std::string_view type) {
			if (type == "integer"sv) return "an integer"s;
			if (type == "number"sv) return "a number"s;
			if (type == "string"sv) return "a string"s;
			if (type == "object"sv) return "a map"s;
			if (type == "array"sv) return "a list"s;
			if (type == "boolean"sv) return "`true` or `false`"s;
			return "null"s;
		}

		bool has_type(kind actual, std::string_view type) {
			switch (actual) {
				case kind::null:
					return type == "null"sv;
				case kind::boolean:
					return type == "boolean"sv;
				case kind::integer:
					return type == "integer"sv || type == "number"sv;
				case kind::number:
					return type == "number"sv;
				case kind::string:
					return type == "string"sv;
				case kind::object:
					return type == "object"sv;
				case kind::array:
					return type == "array"sv;
			}
			return false;  // GCOV_EXCL_LINE
		}

		// "a", "a or b", "a, b or c"
		std::string join_or(std::vector<std::string> const& items) {
			std::string result{};
			for (size_t index = 0; index < items.size(); ++index) {
				if (index > 0) result += index + 1 == items.size() ? " or "sv : ", "sv;
				result += items[index];
			}
			return result;
		}

		std::string join_and(std::vector<std::string> const& items) {
			std::string result{};
			for (size_t index = 0; index < items.size(); ++index) {
				if (index > 0) result += index + 1 == items.size() ? " and "sv : ", "sv;
				result += items[index];
			}
			return result;
		}

		std::string quoted(std::string_view text) { return std::format("`{}`", text); }

		std::string number_text(double value) { return std::format("{}", value); }

		size_t code_points(std::string_view text) {
			return static_cast<size_t>(std::ranges::count_if(text, [](char c) { return (c & 0xC0) != 0x80; }));
		}

		bool is_bool_schema(ryml::ConstNodeRef const& schema) { return !schema.is_map(); }

		// the children of rapidyaml are not a range of the standard library
		bool any_child(ryml::ConstNodeRef const& parent, auto&& predicate) {
			for (auto const item : parent.children()) {
				if (predicate(item)) return true;
			}
			return false;
		}

		// A value to check: a node, or the key of an entry of a mapping,
		// for `propertyNames`.
		struct instance {
			ryml::ConstNodeRef node{};
			// in the file, for the paths of the values inside
			std::string path{};
			// in the messages
			std::string subject{};
			bool is_key{false};

			kind type() const { return is_key ? kind::string : yaml::kind_of(node); }
			std::string_view text() const { return is_key ? view(node.key()) : view(node.val()); }
			std::optional<double> number() const { return is_key ? std::nullopt : yaml::number(node); }

			instance child(ryml::ConstNodeRef const& item, std::string const& child_path) const {
				return {.node = item, .path = child_path, .subject = quoted(child_path)};
			}

			instance property(ryml::ConstNodeRef const& item) const {
				auto const key = view(item.key());
				return child(item, path.empty() ? std::string{key} : std::format("{}.{}", path, key));
			}

			instance element(ryml::ConstNodeRef const& item, size_t index) const {
				return child(item, std::format("{}[{}]", path, index));
			}

			instance key_of(ryml::ConstNodeRef const& item) const {
				return {
				    .node = item,
				    .path = path,
				    .subject = std::format("the key `{}` of {}", view(item.key()), subject),
				    .is_key = true,
				};
			}
		};

		using errors = std::vector<json_schema::error>;
		using names = std::set<std::string, std::less<>>;
	}  // namespace

	struct json_schema::impl {
		explicit impl(std::string_view json) : tree{yaml::callbacks()} {
			try {
				ryml::EventHandlerTree handler{yaml::callbacks()};
				ryml::Parser parser{&handler};
				ryml::parse_json_in_arena(&parser, ryml::csubstr{json.data(), json.size()}, &tree);
			} catch (yaml::failure const& failure) {
				throw schema_error{.message = std::format("the schema is not JSON: {}", failure.message)};
			}
			root = tree.crootref();
			prepare(root);
		}

		ryml::Tree tree;
		ryml::ConstNodeRef root{};
		std::map<std::string, ryml::ConstNodeRef, std::less<>> refs{};
		std::map<std::string, std::regex, std::less<>> patterns{};

		// checks the keywords, resolves the references and compiles the
		// patterns of `schema` and the schemas inside it
		void prepare(ryml::ConstNodeRef const& schema) {
			if (is_bool_schema(schema)) {
				if (!yaml::boolean(schema)) throw schema_error{.message = "a schema must be a map, `true` or `false`"s};
				return;
			}

			for (auto const keyword : schema.children()) {
				auto const name = view(keyword.key());
				if (contains(single_schemas, name)) {
					prepare(keyword);
				} else if (contains(schema_lists, name)) {
					for (auto const item : keyword.children())
						prepare(item);
				} else if (contains(schema_maps, name)) {
					for (auto const item : keyword.children())
						prepare(item);
				} else if (name == "$ref"sv) {
					resolve(view(keyword.val()));
				} else if (name == "pattern"sv) {
					compile(view(keyword.val()));
				} else if (name == "const"sv) {
					check_scalar(keyword);
				} else if (name == "enum"sv) {
					for (auto const item : keyword.children())
						check_scalar(item);
				} else if (!contains(assertions, name) && !contains(annotations, name)) {
					throw schema_error{.message = std::format("the schema uses `{}`, which is not checked", name)};
				}
			}
		}

		void resolve(std::string_view ref) {
			if (refs.contains(ref)) return;
			if (!ref.starts_with('#'))
				throw schema_error{.message = std::format("`{}` points outside the schema", ref)};

			auto target = root;
			auto pointer = ref.substr(1);
			while (!pointer.empty()) {
				if (pointer.front() != '/')
					throw schema_error{.message = std::format("`{}` is not a JSON Pointer", ref)};
				pointer.remove_prefix(1);
				auto const slash = pointer.find('/');
				auto const part = unescape_pointer(pointer.substr(0, slash));
				pointer = slash == std::string_view::npos ? std::string_view{} : pointer.substr(slash);

				auto const next = target.is_map() ? target.find_child(ryml::to_csubstr(part)) : ryml::ConstNodeRef{};
				if (next.invalid()) throw schema_error{.message = std::format("`{}` leads nowhere", ref)};
				target = next;
			}
			refs.emplace(std::string{ref}, target);
		}

		void compile(std::string_view pattern) {
			if (patterns.contains(pattern)) return;
			try {
				patterns.emplace(std::string{pattern}, std::regex{pattern.begin(), pattern.end()});
			} catch (std::regex_error const& failure) {
				throw schema_error{.message =
				                       std::format("`{}` is not a regular expression: {}", pattern, failure.what())};
			}
		}

		static void check_scalar(ryml::ConstNodeRef const& value) {
			if (value.is_map() || value.is_seq())
				throw schema_error{.message = "a `const` or an `enum` value must be a scalar"s};
		}

		ryml::ConstNodeRef target(ryml::ConstNodeRef const& ref) const { return refs.find(view(ref.val()))->second; }

		static bool same(instance const& in, ryml::ConstNodeRef const& value) {
			auto const actual = in.type();
			auto const expected = yaml::kind_of(value);
			auto const numeric = [](kind type) { return type == kind::integer || type == kind::number; };
			if (numeric(actual) && numeric(expected)) return in.number() == yaml::number(value);
			if (actual != expected) return false;
			if (actual == kind::null) return true;
			if (actual == kind::boolean) return yaml::boolean(in.node) == yaml::boolean(value);
			return in.text() == view(value.val());
		}

		static std::string literal(ryml::ConstNodeRef const& value) {
			if (yaml::kind_of(value) == kind::null) return "null"s;
			return quoted(view(value.val()));
		}

		// --- the shape of a schema, for the messages of `oneOf` ---

		// the schema deciding the shape: through the references of a
		// schema with no `type`, `const` or `enum` of its own
		ryml::ConstNodeRef shaping(ryml::ConstNodeRef schema) const {
			while (schema.is_map() && !schema.has_child("type") && !schema.has_child("const") &&
			       !schema.has_child("enum") && schema.has_child("$ref")) {
				schema = target(schema["$ref"]);
			}
			return schema;
		}

		// the shapes a schema allows, or nothing for any shape
		std::optional<std::vector<std::string>> shape_names(ryml::ConstNodeRef const& branch) const {
			auto const schema = shaping(branch);
			if (!schema.is_map()) return std::nullopt;

			std::vector<std::string> result{};
			if (auto const type = schema.find_child("type"); !type.invalid()) {
				if (type.is_seq()) {
					for (auto const item : type.children())
						result.push_back(type_name(view(item.val())));
				} else {
					result.push_back(type_name(view(type.val())));
				}
			} else if (auto const value = schema.find_child("const"); !value.invalid()) {
				result.push_back(literal(value));
			} else if (auto const values = schema.find_child("enum"); !values.invalid()) {
				for (auto const item : values.children())
					result.push_back(literal(item));
			} else {
				// a branch of any shape always fits, and none_matches() does
				// not get here
				return std::nullopt;  // GCOV_EXCL_LINE
			}
			return result;
		}

		bool fits_shape(ryml::ConstNodeRef const& branch, instance const& in) const {
			auto const schema = shaping(branch);
			if (!schema.is_map()) return yaml::boolean(schema).value_or(true);

			if (auto const type = schema.find_child("type"); !type.invalid()) return matches_type(type, in);
			if (auto const value = schema.find_child("const"); !value.invalid()) return same(in, value);
			if (auto const values = schema.find_child("enum"); !values.invalid()) {
				return any_child(values, [&](auto const& item) { return same(in, item); });
			}
			return true;
		}

		static bool matches_type(ryml::ConstNodeRef const& type, instance const& in) {
			auto const actual = in.type();
			if (!type.is_seq()) return has_type(actual, view(type.val()));
			return any_child(type, [&](auto const& item) { return has_type(actual, view(item.val())); });
		}

		// --- validation ---

		// Adds the errors of `in` against `schema` to `out`; the names
		// of the properties evaluated by the schema go to `evaluated`, for
		// `unevaluatedProperties` of the schemas around it.
		bool check(ryml::ConstNodeRef const& schema, instance const& in, errors& out, names& evaluated) const {
			auto const before = out.size();
			if (is_bool_schema(schema)) {
				if (!*yaml::boolean(schema))
					out.push_back({in.node, std::format("{} is not allowed here", in.subject)});
				return out.size() == before;
			}

			for (auto const keyword : schema.children()) {
				auto const name = view(keyword.key());
				if (name != "unevaluatedProperties"sv) apply(name, keyword, schema, in, out, evaluated);
			}
			if (auto const rest = schema.find_child("unevaluatedProperties"); !rest.invalid())
				unevaluated(rest, in, out, evaluated);
			return out.size() == before;
		}

		bool check(ryml::ConstNodeRef const& schema, instance const& in, errors& out) const {
			names ignored{};
			return check(schema, in, out, ignored);
		}

		void apply(std::string_view name,
		           ryml::ConstNodeRef const& keyword,
		           ryml::ConstNodeRef const& schema,
		           instance const& in,
		           errors& out,
		           names& evaluated) const {
			auto const type = in.type();

			if (name == "$ref"sv) {
				check(target(keyword), in, out, evaluated);
			} else if (name == "type"sv) {
				if (!matches_type(keyword, in)) {
					std::vector<std::string> expected{};
					if (keyword.is_seq()) {
						for (auto const item : keyword.children())
							expected.push_back(type_name(view(item.val())));
					} else {
						expected.push_back(type_name(view(keyword.val())));
					}
					out.push_back({in.node, std::format("{} must be {}", in.subject, join_or(expected))});
				}
			} else if (name == "const"sv) {
				if (!same(in, keyword))
					out.push_back({in.node, std::format("{} must be {}", in.subject, literal(keyword))});
			} else if (name == "enum"sv) {
				auto const is_value = [&](auto const& item) { return same(in, item); };
				if (!any_child(keyword, is_value)) {
					std::vector<std::string> expected{};
					for (auto const item : keyword.children())
						expected.push_back(literal(item));
					out.push_back({in.node, std::format("{} must be {}", in.subject, join_or(expected))});
				}
			} else if (name == "allOf"sv) {
				for (auto const branch : keyword.children())
					check(branch, in, out, evaluated);
			} else if (name == "anyOf"sv || name == "oneOf"sv) {
				choice(name == "oneOf"sv, keyword, in, out, evaluated);
			} else if (name == "not"sv) {
				errors ignored{};
				if (check(keyword, in, ignored)) out.push_back({in.node, negation(keyword, in)});
			} else if (name == "if"sv) {
				errors ignored{};
				names condition{};
				if (check(keyword, in, ignored, condition)) {
					evaluated.insert(condition.begin(), condition.end());
					if (auto const then = schema.find_child("then"); !then.invalid()) check(then, in, out, evaluated);
				} else if (auto const otherwise = schema.find_child("else"); !otherwise.invalid()) {
					check(otherwise, in, out, evaluated);
				}
			} else if (type == kind::object) {
				object(name, keyword, schema, in, out, evaluated);
			} else if (type == kind::array) {
				array(name, keyword, schema, in, out);
			} else if (type == kind::string) {
				string(name, keyword, schema, in, out);
			} else if (type == kind::integer || type == kind::number) {
				numeric(name, keyword, in, out);
			}
		}

		void object(std::string_view name,
		            ryml::ConstNodeRef const& keyword,
		            ryml::ConstNodeRef const& schema,
		            instance const& in,
		            errors& out,
		            names& evaluated) const {
			if (name == "properties"sv) {
				for (auto const item : in.node.children()) {
					auto const property = keyword.find_child(item.key());
					if (property.invalid()) continue;
					evaluated.insert(std::string{view(item.key())});
					check(property, in.property(item), out);
				}
			} else if (name == "additionalProperties"sv) {
				auto const known = schema.find_child("properties");  // GCOV_EXCL_LINE
				for (auto const item : in.node.children()) {
					if (!known.invalid() && known.has_child(item.key())) continue;
					evaluated.insert(std::string{view(item.key())});
					other_property(keyword, in, item, out);
				}
			} else if (name == "required"sv) {
				for (auto const property : keyword.children()) {
					if (!in.node.has_child(property.val()))
						out.push_back({in.node, std::format("{} needs `{}`", in.subject, view(property.val()))});
				}
			} else if (name == "minProperties"sv || name == "maxProperties"sv) {
				auto const limit = *yaml::number(keyword);
				auto const count = static_cast<double>(in.node.num_children());
				auto const minimum = name == "minProperties"sv;
				if (minimum ? count < limit : count > limit) {
					out.push_back(
					    {in.node, std::format("{} must have at {} {} {}", in.subject, minimum ? "least"sv : "most"sv,
					                          number_text(limit), limit == 1 ? "property"sv : "properties"sv)});
				}
			} else if (name == "propertyNames"sv) {
				for (auto const item : in.node.children())
					check(keyword, in.key_of(item), out);
			}
		}

		void unevaluated(ryml::ConstNodeRef const& keyword, instance const& in, errors& out, names& evaluated) const {
			if (in.type() != kind::object) return;
			for (auto const item : in.node.children()) {
				auto const key = view(item.key());
				if (evaluated.contains(key)) continue;
				evaluated.insert(std::string{key});
				other_property(keyword, in, item, out);
			}
		}

		// a property matched by `additionalProperties` or
		// `unevaluatedProperties`
		void other_property(ryml::ConstNodeRef const& keyword,
		                    instance const& in,
		                    ryml::ConstNodeRef const& item,
		                    errors& out) const {
			if (is_bool_schema(keyword) && !*yaml::boolean(keyword)) {
				out.push_back({item, std::format("{} has an unknown property `{}`",
				                                 in.path.empty() ? "the file"s : in.subject, view(item.key()))});
				return;
			}
			check(keyword, in.property(item), out);
		}

		void array(std::string_view name,
		           ryml::ConstNodeRef const& keyword,
		           ryml::ConstNodeRef const& schema,
		           instance const& in,
		           errors& out) const {
			if (name == "prefixItems"sv) {
				auto const count = std::min(keyword.num_children(), in.node.num_children());
				for (size_t index = 0; index < count; ++index)
					check(keyword[index], in.element(in.node[index], index), out);
			} else if (name == "items"sv) {
				auto const prefix = schema.find_child("prefixItems");
				size_t const first = prefix.invalid() ? 0 : prefix.num_children();
				for (size_t index = first; index < in.node.num_children(); ++index)
					check(keyword, in.element(in.node[index], index), out);
			} else if (name == "minItems"sv || name == "maxItems"sv) {
				auto const limit = *yaml::number(keyword);
				auto const count = static_cast<double>(in.node.num_children());
				auto const minimum = name == "minItems"sv;
				if (minimum ? count < limit : count > limit) {
					out.push_back(
					    {in.node, std::format("{} must have at {} {} {}", in.subject, minimum ? "least"sv : "most"sv,
					                          number_text(limit), limit == 1 ? "item"sv : "items"sv)});
				}
			}
		}

		void string(std::string_view name,
		            ryml::ConstNodeRef const& keyword,
		            ryml::ConstNodeRef const& schema,
		            instance const& in,
		            errors& out) const {
			if (name == "minLength"sv || name == "maxLength"sv) {
				auto const limit = *yaml::number(keyword);
				auto const length = static_cast<double>(code_points(in.text()));
				auto const minimum = name == "minLength"sv;
				if (minimum && limit == 1 && length < 1) {
					out.push_back({in.node, std::format("{} must not be empty", in.subject)});
				} else if (minimum ? length < limit : length > limit) {
					out.push_back(
					    {in.node, std::format("{} must be at {} {} {} long", in.subject, minimum ? "least"sv : "most"sv,
					                          number_text(limit), limit == 1 ? "character"sv : "characters"sv)});
				}
			} else if (name == "pattern"sv) {
				auto const text = in.text();
				auto const& regex = patterns.find(view(keyword.val()))->second;
				if (!std::regex_search(text.begin(), text.end(), regex)) {
					auto message = std::format("{} does not match `{}`", in.subject, view(keyword.val()));
					if (auto const description = schema.find_child("description"); !description.invalid())
						message += std::format(" ({})", view(description.val()));
					out.push_back({in.node, std::move(message)});
				}
			}
		}

		static void numeric(std::string_view name, ryml::ConstNodeRef const& keyword, instance const& in, errors& out) {
			constexpr std::array limits{"minimum"sv, "exclusiveMinimum"sv, "maximum"sv, "exclusiveMaximum"sv,
			                            "multipleOf"sv};
			if (!contains(limits, name)) return;

			auto const value = *in.number();
			auto const limit = *yaml::number(keyword);
			std::string_view broken{};
			if (name == "minimum"sv && value < limit) broken = "at least"sv;
			if (name == "exclusiveMinimum"sv && value <= limit) broken = "larger than"sv;
			if (name == "maximum"sv && value > limit) broken = "at most"sv;
			if (name == "exclusiveMaximum"sv && value >= limit) broken = "smaller than"sv;
			if (name == "multipleOf"sv) {
				auto const ratio = value / limit;
				if (std::abs(ratio - std::round(ratio)) > 1e-9) broken = "a multiple of"sv;
			}
			if (!broken.empty())
				out.push_back({in.node, std::format("{} must be {} {}", in.subject, broken, number_text(limit))});
		}

		void choice(bool exactly_one,
		            ryml::ConstNodeRef const& keyword,
		            instance const& in,
		            errors& out,
		            names& evaluated) const {
			std::vector<errors> results{};
			std::vector<size_t> valid{};
			for (auto const branch : keyword.children()) {
				errors branch_errors{};
				names branch_evaluated{};
				if (check(branch, in, branch_errors, branch_evaluated)) {
					valid.push_back(results.size());
					evaluated.insert(branch_evaluated.begin(), branch_evaluated.end());
				}
				results.push_back(std::move(branch_errors));
			}

			if (valid.empty()) {
				none_matches(keyword, in, results, out);
			} else if (exactly_one && valid.size() > 1) {
				out.push_back({in.node, many_match(keyword, in)});
			}
		}

		// the errors of the branch that fits best, or the shapes allowed,
		// when the value fits none of them
		void none_matches(ryml::ConstNodeRef const& keyword,
		                  instance const& in,
		                  std::vector<errors>& results,
		                  errors& out) const {
			errors* best = nullptr;
			size_t index = 0;
			for (auto const branch : keyword.children()) {
				auto& branch_errors = results[index++];
				if (!fits_shape(branch, in)) continue;
				if (!best || branch_errors.size() < best->size()) best = &branch_errors;
			}
			if (best) {
				out.insert(out.end(), std::make_move_iterator(best->begin()), std::make_move_iterator(best->end()));
				return;
			}

			std::vector<std::string> shapes{};
			for (auto const branch : keyword.children()) {
				for (auto& shape : shape_names(branch).value_or(std::vector<std::string>{})) {
					if (!contains(shapes, shape)) shapes.push_back(std::move(shape));
				}
			}
			out.push_back({in.node, std::format("{} must be {}", in.subject, join_or(shapes))});
		}

		// e.g. "`sky-box` must have only one of `cube`, `cross` or `hdri`",
		// for branches of `required` alone
		static std::string many_match(ryml::ConstNodeRef const& keyword, instance const& in) {
			std::vector<std::string> properties{};
			for (auto const branch : keyword.children()) {
				auto const required = branch.is_map() ? branch.find_child("required") : ryml::ConstNodeRef{};
				if (required.invalid() || branch.num_children() != 1)
					return std::format("{} matches more than one of its forms", in.subject);
				for (auto const property : required.children())
					properties.push_back(quoted(view(property.val())));
			}
			return std::format("{} must have only one of {}", in.subject, join_or(properties));
		}

		// e.g. "`tiles` must not have both `offset.x` and `offset.y`", for a
		// `not` of `required` alone
		static std::string negation(ryml::ConstNodeRef const& keyword, instance const& in) {
			auto const required = keyword.is_map() ? keyword.find_child("required") : ryml::ConstNodeRef{};
			if (required.invalid() || keyword.num_children() != 1)
				return std::format("{} must not match the form it has", in.subject);

			std::vector<std::string> properties{};
			for (auto const property : required.children())
				properties.push_back(quoted(view(property.val())));
			if (properties.size() == 1) return std::format("{} must not have {}", in.subject, properties.front());
			return std::format("{} must not have {} together", in.subject, join_and(properties));
		}
	};

	json_schema::json_schema(std::string_view json) : impl_{std::make_unique<impl>(json)} {}
	json_schema::~json_schema() = default;
	json_schema::json_schema(json_schema&&) noexcept = default;
	json_schema& json_schema::operator=(json_schema&&) noexcept = default;

	std::vector<json_schema::error> json_schema::validate(ryml::ConstNodeRef const& instance_node) const {
		errors result{};
		impl_->check(impl_->root, {.node = instance_node, .subject = "the file"s}, result);
		return result;
	}

	json_schema const& house_schema() {
		static json_schema const schema{schemas::house};
		return schema;
	}
}  // namespace plans
