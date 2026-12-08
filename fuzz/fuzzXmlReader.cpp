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
 * events (round trip), with a small buffer (boundaries) and limits ; the SAX reader notifies the same events.
 */
#include "xml/mappingError.hpp"
#include "xml/reader.hpp"
#include "xml/readerContext.hpp"
#include "xml/writerContext.hpp"

#include "events/observer.hpp"

#include <cstdint>
#include <cstdlib>
#include <span>
#include <sstream>
#include <string>
#include <vector>

namespace {

  struct Item {
    anch::xml::EventType event;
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

  // Add an event (adjacent texts merged)
  void
  add(std::vector<Item>& items, anch::xml::EventType event, const anch::xml::QName& name,
      std::span<const anch::xml::Attribute> attributes, std::string_view text) {
    Item item{event, {}, {}, {}, {}};
    if(event == anch::xml::EventType::COMMENT || event == anch::xml::EventType::PROCESSING_INSTRUCTION) {
      item.name = name.local;
      item.text = text;
    } else if(event == anch::xml::EventType::TEXT) {
      if(!items.empty() && items.back().event == anch::xml::EventType::TEXT) {
	items.back().text += text; // texts split by the writer (CDATA)
	return;
      }
      item.text = text;
    } else {
      item.uri = name.uri;
      item.name = qualified(name);
      for(const anch::xml::Attribute& attribute : attributes) {
	item.attributes.push_back(std::string(attribute.name.uri) + '|' + qualified(attribute.name) + '='
				  + std::string(attribute.value));
      }
    }
    items.push_back(std::move(item));
  }

  // Events of a document
  std::vector<Item>
  read(const std::string& content, const anch::xml::MappingOptions& options) {
    std::istringstream input(content);
    anch::xml::ReaderContext reader(input, options);
    std::vector<Item> items;
    while(reader.next() != anch::xml::EventType::END_DOCUMENT) {
      add(items, reader.event(), reader.name(), reader.attributes(), reader.text());
    }
    return items;
  }

  // Events notified by the SAX reader
  struct Sax: anch::events::Observer<anch::xml::XMLItem>, anch::events::Observer<anch::xml::MappingError> {
    std::vector<Item> items;
    bool failed = false;

    void
    handle(const anch::events::Event<anch::xml::XMLItem>& event) noexcept override {
      if(event.body.getType() != anch::xml::EventType::END_DOCUMENT) {
	add(items, event.body.getType(), event.body.getName(), event.body.getAttributes(), event.body.getText());
      }
    }

    void
    handle(const anch::events::Event<anch::xml::MappingError>&) noexcept override {
      failed = true;
    }
  };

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
  // Same events with the SAX reader
  {
    std::istringstream input(content);
    anch::xml::Reader reader(input, options);
    Sax sax;
    reader.itemObs().addObserver(sax);
    reader.errorObs().addObserver(sax);
    reader.parse();
    if(sax.failed || sax.items != items) {
      std::abort();
    }
  }
  // Same events with a small buffer
  anch::xml::MappingOptions small = options;
  small.buffer_size = 1;
  if(read(content, small) != items) {
    std::abort();
  }
  // Comments and processing instructions: same events once removed, same events with a small buffer
  {
    anch::xml::MappingOptions comments = options;
    comments.read_comments = true;
    const std::vector<Item> all = read(content, comments);
    std::vector<Item> filtered;
    for(const Item& item : all) {
      if(item.event == anch::xml::EventType::TEXT && !filtered.empty()
	 && filtered.back().event == anch::xml::EventType::TEXT) {
	filtered.back().text += item.text;
      } else if(item.event != anch::xml::EventType::COMMENT
		&& item.event != anch::xml::EventType::PROCESSING_INSTRUCTION) {
	filtered.push_back(item);
      }
    }
    comments.buffer_size = 1;
    if(filtered != items || read(content, comments) != all) {
      std::abort();
    }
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
  anch::xml::WriterContext writer(out);
  for(const Item& item : items) {
    switch(item.event) {
    case anch::xml::EventType::START_ELEMENT:
      writer.startElement(item.name);
      for(const std::string& attribute : item.attributes) {
	const std::size_t equal = attribute.find('=');
	writer.attribute(attribute.substr(1, equal - 1), attribute.substr(equal + 1));
      }
      break;
    case anch::xml::EventType::END_ELEMENT:
      writer.endElement();
      break;
    case anch::xml::EventType::TEXT:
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
