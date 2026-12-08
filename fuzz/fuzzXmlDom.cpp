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
 * XML DOM fuzzer: a parsed document is written and parsed again to the same tree (round trip), with and without
 * the indentation kept.
 */
#include "xml/dom.hpp"
#include "xml/mappingError.hpp"

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  const std::string_view content(reinterpret_cast<const char*>(data), size);
  for(bool whitespace : {false, true}) {
    anch::xml::MappingOptions options;
    options.max_depth = 64;
    options.dom_whitespace = whitespace;
    std::optional<anch::xml::dom::Document> document;
    try {
      document.emplace(anch::xml::dom::parse(content, options));
    } catch(const anch::xml::MappingError&) {
      return 0; // invalid document
    }
    std::string written;
    try {
      written = anch::xml::dom::serialize(*document);
    } catch(const anch::xml::MappingError&) {
      std::abort(); // a parsed document can be written
    }
    try {
      if(anch::xml::dom::parse(written, options) != *document) {
	std::abort();
      }
    } catch(const anch::xml::MappingError&) {
      std::abort();
    }
  }
  return 0;
}
