/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

  This file is part of ANCH Framework.

  ANCH Framework is free software: you can redistribute it and/or modify
  it under the terms of the GNU Lesser General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  ANCH Framework is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public License
  along with ANCH Framework.  If not, see <https://www.gnu.org/licenses/>.
*/
/*
 * OpenAPI validator fuzzer: the first line is a document whose root is a schema, the other ones are a value. The document
 * and the value never make the validation fail ; the same schema inside another one ( allOf, not, items, ...) gives the
 * same result.
 */
#include "json/json.hpp"
#include "json/value.hpp"
#include "oas/validator.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using anch::json::Array;
using anch::json::Object;
using anch::json::Value;
using anch::oas::Direction;
using anch::oas::Validation;
using anch::oas::Validator;
using anch::oas::ValidatorOptions;
using anch::oas::Violation;

namespace {

  std::optional<Value>
  parse(std::string_view text) {
    anch::json::MappingOptions options;
    options.max_depth = 64;
    options.deserialize_max_discard_char = -1; // line break after the value
    try {
      return anch::json::parse(text, options);
    } catch(const std::exception&) {
      return std::nullopt;
    }
  }

  /*! Options of a validator, with enough depth for the schemas which are added around the one of the document */
  ValidatorOptions
  options(std::chrono::milliseconds duration, std::size_t added) {
    ValidatorOptions res;
    res.max_violations = 10'000;
    res.max_depth = 100 + added;
    res.max_duration = duration;
    return res;
  }

  /*! Violations of the value which has a path. The messages can contain other paths: they are only written when asked. */
  std::string
  write(const Validation& validation, const std::string& path, bool messages) {
    std::string res;
    for(const Violation& violation : validation.violations) {
      const std::string pointer = violation.path.pointer();
      if(pointer == path || pointer.starts_with(path + '/')) {
	res += pointer.substr(path.size()) + ' ' + violation.keyword + (messages ? ": " + violation.message : "") + '\n';
      }
    }
    return res;
  }

  /*! Verdict: accepted, refused, or unknown when the value is accepted by an incomplete validation */
  std::string_view
  verdict(const Validation& validation) {
    return !validation.violations.empty() ? "refused" : validation.complete ? "accepted" : "unknown";
  }

  /*!
   * \brief Results of the schema of the document, alone and inside other schemas
   */
  class Checker {
  private:
    const Value& _document;
    const Value& _value;
    Direction _direction;
    Validation _alone;

  public:
    Checker(const Value& document, const Value& value, Direction direction, const Validation& alone):
      _document(document), _value(value), _direction(direction), _alone(alone) {
      // Nothing to do
    }

    /*! The schema gives the same verdict */
    void
    sameVerdict(std::string_view schema, std::size_t added, const Value& value) const {
      const Validation found = validate(schema, added, value);
      check(verdict(found) == verdict(_alone), schema, found);
    }

    void
    sameVerdict(std::string_view schema, std::size_t added) const {
      sameVerdict(schema, added, _value);
    }

    /*! A value which is accepted with certainty is refused by \c not and matches both schemas of \c oneOf . When a keyword is
     * ignored, the value is accepted by all of them. */
    void
    opposite() const {
      constexpr std::string_view NOT = R"({"not":{"$ref":"#"}})";
      const Validation refused = validate(NOT, 2, _value);
      const std::string_view expected = verdict(_alone);
      check((expected == "accepted") ? refused.complete : verdict(refused) == ((expected == "refused") ? "accepted" : expected), NOT, refused);
      constexpr std::string_view BOTH = R"({"oneOf":[{"$ref":"#"},{"$ref":"#"}]})";
      const Validation both = validate(BOTH, 2, _value);
      check(verdict(both) == ((expected == "accepted") ? verdict(refused) : expected), BOTH, both);
    }

    /*! The schema gives the same violations for the values which have the given paths */
    void
    sameViolations(std::string_view schema, std::size_t added, const Value& value, const std::vector<std::string>& paths) const {
      const Validation found = validate(schema, added, value);
      check(found.violations.size() == _alone.violations.size() * paths.size() && found.complete == _alone.complete
	    && std::ranges::all_of(paths, [this, &found](const std::string& path) {
	      return write(found, path, path.empty()) == write(_alone, "", path.empty());
	    }),
	    schema, found);
    }

    void
    sameViolations(std::string_view schema, std::size_t added) const {
      sameViolations(schema, added, _value, {""});
    }

  private:
    Validation
    validate(std::string_view schema, std::size_t added, const Value& value) const {
      return Validator(_document, options(std::chrono::hours(1), added)).validate(anch::json::parse(schema), value, _direction);
    }

    void
    check(bool same, std::string_view schema, const Validation& found) const {
      if(!same) {
	std::cerr << schema << ": " << verdict(found) << (found.complete ? "" : ", not complete") << '\n' << write(found, "", true)
		  << "schema alone: " << verdict(_alone) << (_alone.complete ? "" : ", not complete") << '\n' << write(_alone, "", true);
	std::abort();
      }
    }
  };

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  const std::string_view content(reinterpret_cast<const char*>(data), size);
  const std::size_t end = std::min(content.find('\n'), size);
  const std::optional<Value> document = parse(content.substr(0, end));
  const std::optional<Value> value = parse(content.substr(std::min(end + 1, size)));
  if(!document || !value) {
    return 0;
  }
  const auto direction = static_cast<Direction>(size % 3);
  // The schema false is applied after the one of the document: it always refuses the value, except when a limit is reached
  Validation alone = Validator(*document, options(std::chrono::milliseconds(20), 2))
    .validate(anch::json::parse(R"({"allOf":[{"$ref":"#"},false]})"), *value, direction);
  if(alone.violations.empty() || alone.violations.back().keyword != "false" || !alone.violations.back().path.segments().empty()) {
    if(alone.complete) {
      std::abort();
    }
    return 0;
  }
  alone.violations.pop_back();
  const Checker checker(*document, *value, direction, alone);
  checker.sameViolations(R"({"$ref":"#"})", 1);
  checker.sameViolations(R"({"allOf":[{"allOf":[{"$ref":"#"}]}]})", 3);
  checker.sameViolations(R"({"$ref":"#","unevaluatedProperties":true,"unevaluatedItems":true})", 1);
  checker.sameVerdict(R"({"anyOf":[{"$ref":"#"},{"$ref":"#"}]})", 2);
  checker.sameVerdict(R"({"oneOf":[{"$ref":"#"},false]})", 2);
  checker.opposite();
  checker.sameVerdict(R"({"not":{"not":{"$ref":"#"}}})", 3);
  checker.sameVerdict(R"({"if":{"$ref":"#"},"else":false})", 2);
  checker.sameVerdict(R"({"contains":{"$ref":"#"}})", 2, Array{*value});
  checker.sameViolations(R"({"items":{"$ref":"#"}})", 2, Array{*value, *value}, {"/0", "/1"});
  checker.sameViolations(R"({"properties":{"a":{"$ref":"#"}},"patternProperties":{"^b$":{"$ref":"#"}},"additionalProperties":{"$ref":"#"}})", 2,
			 Object{{"a", *value}, {"b", *value}, {"c", *value}}, {"/a", "/b", "/c"});
  // The value read again is the same one
  const Value copy = anch::json::parse(anch::json::serialize(*value));
  checker.sameViolations(R"({"$ref":"#"})", 1, copy, {""});
  const Validation same = Validator(Value(Object{{"items", Object{{"const", *value}, {"enum", Array{copy}}}}, {"uniqueItems", true}}))
    .validate(anch::json::parse(R"({"$ref":"#"})"), Array{copy, *value});
  if(same.violations.size() != 1 || same.violations[0].keyword != "uniqueItems") {
    std::cerr << "The value is not equal to itself:\n" << write(same, "", true);
    std::abort();
  }
  return 0;
}
