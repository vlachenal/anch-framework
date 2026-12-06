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
 * XML reader fuzzer: the events of a well-formed document are written with the writer and read again to the same
 * events (round trip), with a small buffer (boundaries) and limits.
 */
#include "xml/mappingError.hpp"
#include "xml/reader.hpp"
#include "xml/writer.hpp"

#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace {

  struct Item {
    anch::xml::Event event;
    std::string uri;
    std::string name;
    std::vector<std::string> attributes;
    std::string text;
    bool operator==(const Item&) const = default;
  };

  std::string
  qualified(const anch::xml::QName& name) {
    return name.prefix.empty() ? std::string(name.local) : std::string(name.prefix) + ':' + std::string(name.local);
  }

  // Events of a document (adjacent texts merged)
  std::vector<Item>
  read(const std::string& content, const anch::xml::MappingOptions& options) {
    std::istringstream input(content);
    anch::xml::Reader reader(input, options);
    std::vector<Item> items;
    while(reader.next() != anch::xml::Event::END_DOCUMENT) {
      Item item{reader.event(), {}, {}, {}, {}};
      if(reader.event() == anch::xml::Event::TEXT) {
	if(!items.empty() && items.back().event == anch::xml::Event::TEXT) {
	  items.back().text += reader.text(); // texts split by the writer (CDATA)
	  continue;
	}
	item.text = reader.text();
      } else {
	item.uri = reader.name().uri;
	item.name = qualified(reader.name());
	for(const anch::xml::Attribute& attribute : reader.attributes()) {
	  item.attributes.push_back(std::string(attribute.name.uri) + '|' + qualified(attribute.name) + '='
				    + std::string(attribute.value));
	}
      }
      items.push_back(std::move(item));
    }
    return items;
  }

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  const std::string content(reinterpret_cast<const char*>(data), size);
  anch::xml::MappingOptions options;
  options.max_depth = 64;
  std::vector<Item> items;
  try {
    items = read(content, options);
  } catch(const anch::xml::MappingError&) {
    return 0; // invalid document
  }
  // Same events with a small buffer
  anch::xml::MappingOptions small = options;
  small.buffer_size = 1;
  if(read(content, small) != items) {
    std::abort();
  }
  // Round trip without namespaces: names are written as they are read, with their namespace declarations lost, so
  // only documents without prefix and namespace are compared
  for(const Item& item : items) {
    if(!item.uri.empty()) {
      return 0;
    }
    for(const std::string& attribute : item.attributes) {
      if(!attribute.starts_with('|')) {
	return 0;
      }
    }
  }
  std::ostringstream out;
  anch::xml::Writer writer(out);
  for(const Item& item : items) {
    switch(item.event) {
    case anch::xml::Event::START_ELEMENT:
      writer.startElement(item.name);
      for(const std::string& attribute : item.attributes) {
	const std::size_t equal = attribute.find('=');
	writer.attribute(attribute.substr(1, equal - 1), attribute.substr(equal + 1));
      }
      break;
    case anch::xml::Event::END_ELEMENT:
      writer.endElement();
      break;
    case anch::xml::Event::TEXT:
      writer.text(item.text);
      break;
    default:
      break;
    }
  }
  if(read(out.str(), options) != items) {
    std::abort();
  }
  return 0;
}
