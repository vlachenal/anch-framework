/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
 * XML schemas reader fuzzer: a schema read from a document is written and read again to the same model.
 */
#include "xml/mappingError.hpp"
#include "xml/xsd/schema.hpp"

#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  const std::string content(reinterpret_cast<const char*>(data), size);
  anch::xml::MappingOptions options;
  options.max_depth = 64;
  anch::xml::xsd::SchemaSet set;
  try {
    std::istringstream input(content);
    set = anch::xml::xsd::parse(input, "fuzz.xsd", {}, options);
  } catch(const anch::xml::MappingError&) {
    return 0; // invalid document
  } catch(const anch::xml::xsd::SchemaError&) {
    return 0; // invalid or unsupported schema
  }
  for(const auto& [uri, schema] : set.schemas()) {
    std::string written;
    try {
      written = anch::xml::xsd::write(schema);
    } catch(const anch::xml::xsd::SchemaError&) {
      continue; // reference to a namespace which is not imported
    }
    std::istringstream input(written);
    const anch::xml::xsd::SchemaSet read = anch::xml::xsd::parse(input, "fuzz.xsd", {}, options);
    const anch::xml::xsd::Schema* other = read.find(uri);
    if(other == nullptr || !(*other == schema)) {
      std::abort();
    }
  }
  return 0;
}
