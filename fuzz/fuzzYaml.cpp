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
 * YAML reader fuzzer: the events of a text are balanced and have increasing positions ; they are the same ones (or
 * the same error) when the text is a stream ; written in JSON, they are read again as the same events, and the JSON is
 * read by anch-json.
 */
#include "json/lexer.hpp"
#include "json/writerContext.hpp"
#include "yaml/readerContext.hpp"

#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

  using anch::yaml::EventType;

  /*! Events of a text, and its error */
  struct Events {
    std::vector<std::pair<EventType, std::string>> items;
    std::string error;
    bool operator==(const Events&) const = default;
  };

  void
  check(bool valid) {
    if(!valid) {
      std::abort();
    }
  }

  /*! Check the order of the events, their depths and their positions */
  class Checker {
  private:
    /*! Open collections: true for an object */
    std::vector<bool> _objects;
    /*! The value of a field is expected */
    bool _field = false;
    /*! A value has been read in the document */
    bool _root = false;
    std::size_t _line = 1;
    std::size_t _column = 1;
  public:
    void
    add(const anch::yaml::ReaderContext& reader) {
      const EventType event = reader.event();
      const bool text = event == EventType::FIELD || event == EventType::STRING || event == EventType::NUMBER;
      check(text || reader.text().empty());
      check(std::pair(reader.line(), reader.column()) >= std::pair(_line, _column));
      _line = reader.line();
      _column = reader.column();
      std::size_t depth = _objects.size();
      switch(event) {
      case EventType::FIELD:
	check(!_objects.empty() && _objects.back() && !_field);
	_field = true;
	break;
      case EventType::END_OBJECT:
      case EventType::END_ARRAY:
	check(!_objects.empty() && _objects.back() == (event == EventType::END_OBJECT) && !_field);
	_objects.pop_back();
	break;
      case EventType::END_DOCUMENT:
	check(_objects.empty() && _root);
	_root = false;
	break;
      case EventType::END_STREAM:
	check(_objects.empty() && !_root);
	break;
      default: // value
	check(_objects.empty() ? !_root : (!_objects.back() || _field));
	_field = false;
	_root = true;
	if(event == EventType::BEGIN_OBJECT || event == EventType::BEGIN_ARRAY) {
	  _objects.push_back(event == EventType::BEGIN_OBJECT);
	  ++depth;
	}
      }
      check(reader.depth() == depth);
    }
  };

  Events
  read(anch::yaml::ReaderContext& reader) {
    Events events;
    try {
      Checker checker;
      do {
	reader.next();
	checker.add(reader);
	events.items.emplace_back(reader.event(), reader.text());
      } while(reader.event() != EventType::END_STREAM);
      check(reader.next() == EventType::END_STREAM);
    } catch(const anch::yaml::MappingError& err) {
      events.error = err.what();
      try {
	reader.next();
	std::abort(); // the reader can not continue after an error
      } catch(const anch::yaml::MappingError& again) {
	check(events.error == again.what());
      }
    }
    return events;
  }

  /*! Write the first document which has not been written yet, and remove what JSON does not have from its events */
  std::string
  toJson(std::vector<std::pair<EventType, std::string>>::iterator& iter) {
    std::ostringstream out;
    {
      anch::json::WriterContext writer(out, anch::json::MappingOptions());
      std::vector<bool> arrays = {false};
      for( ; iter->first != EventType::END_DOCUMENT ; ++iter) {
	if(arrays.back() && iter->first != EventType::END_ARRAY) {
	  writer.next();
	}
	switch(iter->first) {
	case EventType::VNULL:
	  writer.write(std::string_view("null"));
	  break;
	case EventType::TRUE:
	  writer.write(std::string_view("true"));
	  break;
	case EventType::FALSE:
	  writer.write(std::string_view("false"));
	  break;
	case EventType::FIELD:
	  writer.writeField(iter->second);
	  break;
	case EventType::NUMBER:
	  if(iter->second.ends_with(".inf") || iter->second == ".nan") {
	    *iter = {EventType::VNULL, ""};
	    writer.write(std::string_view("null"));
	  } else {
	    writer.write(std::string_view(iter->second));
	  }
	  break;
	case EventType::STRING:
	  writer.writeString(iter->second);
	  break;
	case EventType::BEGIN_OBJECT:
	  writer.beginObject();
	  arrays.push_back(false);
	  break;
	case EventType::BEGIN_ARRAY:
	  writer.beginArray();
	  arrays.push_back(true);
	  break;
	case EventType::END_OBJECT:
	  writer.endObject();
	  arrays.pop_back();
	  break;
	default:
	  writer.endArray();
	  arrays.pop_back();
	}
      }
    }
    ++iter; // end of the document
    return std::move(out).str();
  }

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  const std::string_view yaml(reinterpret_cast<const char*>(data), size);
  anch::yaml::MappingOptions options;
  options.max_depth = 64;
  options.max_alias_expansion = 10000;
  anch::yaml::ReaderContext view(yaml, options);
  Events events = read(view);
  // Same events, or same error, with a stream
  {
    anch::yaml::MappingOptions small = options;
    small.buffer_size = 1;
    std::istringstream input{std::string(yaml)};
    anch::yaml::ReaderContext stream(input, small);
    check(read(stream) == events);
  }
  if(!events.error.empty()) {
    return 0;
  }
  // JSON is YAML: the documents have the same events once they are written in JSON
  std::string all;
  for(auto iter = events.items.begin() ; iter->first != EventType::END_STREAM ; ) {
    const std::string json = toJson(iter);
    std::istringstream input(json);
    anch::json::MappingOptions jsonOptions;
    jsonOptions.max_depth = options.max_depth;
    try {
      anch::json::ReaderContext reader(input, jsonOptions);
      anch::json::lexUnknown(reader);
      anch::json::lexEnd(reader);
    } catch(const anch::json::MappingError&) {
      std::abort();
    }
    all.append("--- ").append(json).append("\n");
  }
  anch::yaml::ReaderContext again(all, options);
  check(read(again) == events);
  return 0;
}
