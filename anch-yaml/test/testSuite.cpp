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
 * YAML Test Suite (yaml-test-suite.json, see yaml-test-suite.txt)
 */
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "json/json.hpp"
#include "ut/unit.hpp"
#include "values.hpp"
#include "yaml/json.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::MappingError;
using anch::yaml::ReaderContext;

namespace {

  /*! Case of the suite */
  struct Case {
    std::string id;
    std::string name;
    std::string yaml;
    /*! The text is invalid */
    bool error = false;
    /*! Values of the documents (empty for a valid text whose value is not in the suite) */
    std::vector<std::string> json;
  };

  /*! Valid texts which are refused */
  const std::map<std::string, ErrorCode> REFUSED = {
    // Object or array used as the name of a field
    {"4FJ6", ErrorCode::UNSUPPORTED},
    {"6BFJ", ErrorCode::INVALID_FORMAT}, // the two anchors, of the object and of its first name, are found before
    {"6PBE", ErrorCode::UNSUPPORTED},
    {"9MMW", ErrorCode::UNSUPPORTED},
    {"KK5P", ErrorCode::UNSUPPORTED},
    {"LX3P", ErrorCode::UNSUPPORTED},
    {"M2N8/00", ErrorCode::UNSUPPORTED},
    {"M2N8/01", ErrorCode::UNSUPPORTED},
    {"M5DY", ErrorCode::UNSUPPORTED},
    {"Q9WF", ErrorCode::UNSUPPORTED},
    {"RZP5", ErrorCode::UNSUPPORTED},
    {"SBG9", ErrorCode::UNSUPPORTED},
    {"V9D5", ErrorCode::UNSUPPORTED},
    {"X38W", ErrorCode::UNSUPPORTED},
    {"XW4D", ErrorCode::UNSUPPORTED},
    // Names of fields which are both empty
    {"2JQS", ErrorCode::DUPLICATED_FIELD}
  };

  /*! Invalid texts in which an object or an array used as the name of a field is found before the error */
  const std::set<std::string> COLLECTION_NAMES = {"C2SP", "Y79Y/007", "Y79Y/009"};

}

template<>
struct anch::Mapping<Case> {
  static void
  registerObject(anch::ObjectMapper<Case> auto& mapper) {
    mapper
      .registerField("id", &Case::id)
      .registerField("name", &Case::name)
      .registerField("yaml", &Case::yaml)
      .registerField("error", &Case::error)
      .registerField("json", &Case::json)
      ;
  }
};

namespace {

  /*! Check a case: the text is given as a view, and as a stream which is read by small parts */
  void
  check(const Case& item, bool stream) {
    std::istringstream input(item.yaml);
    anch::yaml::MappingOptions options;
    options.buffer_size = 7;
    const auto read = [&]() {
      if(stream) {
	ReaderContext reader(input, options);
	return anch::yaml::test::documents(reader);
      }
      ReaderContext reader(item.yaml);
      return anch::yaml::test::documents(reader);
    };
    const auto refused = REFUSED.find(item.id);
    try {
      const std::vector<std::string> found = read();
      anch::ut::assertThat(!item.error && refused == REFUSED.end(), "{} ({}) should be refused", item.id, item.name);
      anch::ut::assertThat(found.size() == item.json.size(), "{} ({}): {} documents expected, {} found", item.id,
			   item.name, item.json.size(), found.size());
      for(std::size_t i = 0 ; i < found.size() ; ++i) {
	anch::ut::assertThat(found[i] == item.json[i], "{} ({}), document {}: '{}' expected, '{}' found", item.id,
			     item.name, i, item.json[i], found[i]);
      }
    } catch(const MappingError& err) {
      anch::ut::assertThat(item.error || refused != REFUSED.end(), "{} ({}): {}", item.id, item.name, err.what());
      ErrorCode code = COLLECTION_NAMES.contains(item.id) ? ErrorCode::UNSUPPORTED : ErrorCode::INVALID_FORMAT;
      if(refused != REFUSED.end()) {
	code = refused->second;
      }
      anch::ut::assertThat(err.getErrorCode() == code, "{} ({}): unexpected error code ({})", item.id, item.name,
			   err.what());
    }
  }

  /*! Check the conversion of a case to JSON, which has one document only */
  void
  convert(const Case& item) {
    std::string found;
    try {
      found = anch::yaml::toJson(item.yaml);
    } catch(const MappingError& err) {
      anch::ut::assertThat(item.error || REFUSED.contains(item.id) || item.json.size() > 1, "{} ({}): {}", item.id,
			   item.name, err.what());
      return;
    }
    anch::ut::assertThat(!item.error && !REFUSED.contains(item.id) && item.json.size() <= 1,
			 "{} ({}) should be refused", item.id, item.name);
    const std::string expected = item.json.empty() ? "null" : item.json.front();
    anch::ut::assertThat(found == expected, "{} ({}): '{}' expected, '{}' found", item.id, item.name, expected, found);
  }

  void
  testSuite(const std::function<void(const Case&)>& test) {
    std::ifstream input("yaml-test-suite.json");
    anch::json::MappingOptions options;
    options.deserialize_max_discard_char = -1; // one case by line
    std::vector<Case> cases;
    anch::json::deserialize(cases, input, options);
    anch::ut::assertThat(cases.size() == 402, "{} cases have been read", cases.size());
    for(const Case& item : cases) {
      test(item);
    }
  }

}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH YAML test suite")
    .description("Read the cases of the YAML Test Suite")
    .add("view", []() { testSuite([](const Case& item) { check(item, false); }); })
    .add("stream", []() { testSuite([](const Case& item) { check(item, true); }); })
    .add("json", []() { testSuite(convert); });
}
