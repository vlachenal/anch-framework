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
#include "oas/detail/yaml.hpp"

#ifdef ANCH_OAS_YAML
#include <algorithm>
#include <format>

#include "oas/detail/helpers.hpp"
#include "yaml/json.hpp"
#include "yaml/readerContext.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::ReaderContext;

namespace {

  /*! Default limits, whatever the default options of the application are (as for JSON documents) */
  constexpr anch::yaml::MappingOptions OPTIONS{};

  /*!
   * Read a document until one of its values
   *
   * \param reader the reader, before the first event of the document
   * \param path the path of the value (JSON Pointer), which must exist
   */
  void
  readUntil(ReaderContext& reader, std::string_view path) {
    reader.next();
    while(!path.empty()) {
      path.remove_prefix(1); // '/'
      const std::size_t size = std::min(path.find('/'), path.size());
      const std::string token = anch::oas::detail::decodePointer(std::string(path.substr(0, size)));
      path.remove_prefix(size);
      if(reader.event() == EventType::BEGIN_ARRAY) {
	reader.next();
	for(std::size_t index = std::stoul(token) ; index > 0 ; --index) {
	  reader.skip();
	  reader.next();
	}
      } else {
	while(reader.next() == EventType::FIELD && reader.text() != token) {
	  reader.skip();
	}
	reader.next();
      }
    }
  }

}

std::string
anch::oas::detail::yamlToJson(std::string_view yaml) {
  // Merge keys (YAML 1.1) are ordinary fields in YAML 1.2: they would be ignored, as any unknown keyword
  ReaderContext reader(yaml, OPTIONS);
  while(reader.next() != EventType::END_STREAM) {
    if(reader.event() == EventType::FIELD && reader.text() == "<<") {
      reader.fail(ErrorCode::UNSUPPORTED, "merge keys ('<<') are not supported");
    }
  }
  return anch::yaml::toJson(yaml, OPTIONS);
}

void
anch::oas::detail::throwYamlError(std::string_view yaml, const anch::json::MappingError& error) {
  ReaderContext reader(yaml, OPTIONS);
  readUntil(reader, error.getPath());
  std::string_view found;
  switch(reader.event()) {
  case EventType::VNULL:
    found = "null";
    break;
  case EventType::TRUE:
  case EventType::FALSE:
    found = "boolean";
    break;
  case EventType::NUMBER:
    found = "number";
    break;
  case EventType::STRING:
    found = "string";
    break;
  default: // object or array: the error can be in one of its values
    break;
  }
  const std::string message = found.empty() ? error.what()
    : std::format("{}{}unexpected {}", error.getPath(), error.getPath().empty() ? "" : ": ", found);
  reader.fail(static_cast<ErrorCode>(error.getErrorCode()), message); // same values in anch-json and anch-yaml
}

#else
#include <stdexcept>

std::string
anch::oas::detail::yamlToJson(std::string_view) {
  throw std::invalid_argument("YAML documents need anch-oas built with anch-yaml (ANCH_BUILD_YAML)");
}

void
anch::oas::detail::throwYamlError(std::string_view, const anch::json::MappingError& error) {
  throw error;
}
#endif
