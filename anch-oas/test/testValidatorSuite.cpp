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
 * JSON Schema Test Suite (json-schema-test-suite.json, see json-schema-test-suite.txt)
 */
#include <cstddef>
#include <fstream>
#include <set>
#include <string>

#include "json/json.hpp"
#include "json/value.hpp"
#include "oas/validator.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::json::Value;
using anch::oas::Validation;
using anch::oas::Validator;

namespace {

  /*! Groups whose references need the identifiers of the schemas ( \c $id ), which are ignored: some values are not refused */
  const std::set<std::string> IDENTIFIERS = {
    "Location-independent identifier with absolute URI",
    "Location-independent identifier with base URI change in subschema",
    "same $anchor with different base uri",
    "Reference an anchor with a non-relative URI",
    "URN base URI with URN and anchor ref",
    "A $dynamicRef resolves to the first $dynamicAnchor still in scope that is encountered when the schema is evaluated (2020)",
    "A $dynamicRef with intermediate scopes that don't include a matching $dynamicAnchor does not affect dynamic scope resolution (2020)",
    "after leaving a dynamic scope, it is not used by a $dynamicRef (2020)",
    "$dynamicRef skips over intermediate resources - direct reference (2020)",
    "$dynamicRef avoids the root of each schema, but scopes are still registered (2020)",
    "A $ref to a $dynamicAnchor ignores a $dynamicAnchor of the same name in the dynamic scope",
    "A $dynamicRef without anchor in fragment behaves identical to $ref",
    "A $dynamicRef that initially resolves to a schema with a matching $dynamicAnchor resolves to the first $dynamicAnchor in the dynamic scope",
    "multiple dynamic paths to the $dynamicRef keyword (2020)",
    "refs with relative uris and defs",
    "relative refs with absolute uris and defs",
    "$id must be resolved against nearest parent, not just immediate parent",
    "order of evaluation: $id and $ref",
    "order of evaluation: $id and $ref on nested schema",
    "simple URN base URI with $ref via the URN",
    "simple tag URI base URI with $ref via the tag URI",
    "simple base URI using an arbitrary URI scheme with $ref to that URI",
    "URN base URI with URN and JSON pointer ref",
    "ref with absolute-path-reference",
    "URN ref with nested pointer ref",
    "$ref with a parent directory segment",
    "$ref with two parent directory segments",
    "$ref ending in a parent directory segment",
    "$ref ending in a current directory segment",
    "$ref with only a query",
    "$ref with a network-path reference",
    "$ref against a base URI with an authority and an empty path",
    "unevaluatedItems with $dynamicRef (2020-12)",
    "unevaluatedProperties with $dynamicRef (2020)"
  };

  /*! Groups which are not completely checked: patterns with Unicode properties */
  const std::set<std::string> UNICODE_PROPERTIES = {
    "pattern with Unicode property escape requires unicode mode",
    "patternProperties with Unicode property escape"
  };

}

void
testSuite() {
  std::ifstream input("json-schema-test-suite.json");
  anch::json::MappingOptions options;
  options.deserialize_max_discard_char = -1;
  const Value groups = anch::json::parse(input, options);
  std::string errors;
  std::size_t count = 0;
  for(const Value& group : *groups.array()) {
    const std::string& name = *group.find("name")->text();
    const Validator validator(*group.find("schema"));
    bool accepted = false; // a value which must be refused is accepted
    bool complete = true;
    for(const Value& test : *group.find("tests")->array()) {
      const Validation res = validator.validate(validator.document(), *test.find("value"));
      const bool valid = *test.find("valid")->boolean();
      if(valid ? !res.violations.empty() : (res.violations.empty() && res.complete && !IDENTIFIERS.contains(name))) {
	errors += "\n" + *group.find("keyword")->text() + ", " + name + ", " + *test.find("name")->text() + (valid ? ": refused" : ": accepted");
      }
      accepted = accepted || (!valid && res.violations.empty() && res.complete);
      complete = complete && res.complete;
      ++count;
    }
    if(complete == UNICODE_PROPERTIES.contains(name) || (IDENTIFIERS.contains(name) && !accepted)) {
      errors += "\n" + *group.find("keyword")->text() + ", " + name + (complete ? ": complete" : ": not complete");
    }
  }
  anch::ut::assertThat(errors.empty(), "Unexpected results:{}", errors);
  anch::ut::assertThat(count == 1209, "{} tests", count);
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("Validator: JSON Schema Test Suite")
    .description("Mandatory tests of the draft 2020-12")
    .add("suite", testSuite);
}
