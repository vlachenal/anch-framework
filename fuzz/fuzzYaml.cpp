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
 * YAML reader fuzzer: the events of a text are balanced and have increasing positions ; the SAX reader gives the same
 * ones (or the same error) when the text is a stream ; the scalars given as they are written have the same types and
 * values ; written in JSON, the events are read again as the same events, and the JSON is read by anch-json ; the
 * conversion to JSON gives the same JSON text.
 */
#include "events/observer.hpp"
#include "json/lexer.hpp"
#include "json/writerContext.hpp"
#include "yaml/json.hpp"
#include "yaml/reader.hpp"
#include "yaml/readerContext.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

  using anch::yaml::ErrorCode;
  using anch::yaml::EventType;

  /*! Events of a text, and its error */
  struct Events {
    std::vector<std::pair<EventType, std::string>> items;
    std::string error;
    ErrorCode code = ErrorCode::UNKNOWN;
    bool operator==(const Events&) const = default;
  };

  void
  check(bool valid) {
    if(!valid) {
      std::abort();
    }
  }

  /*! Events and error notified by the SAX reader */
  class Observer: public anch::events::Observer<anch::yaml::YAMLItem>,
		  public anch::events::Observer<anch::yaml::MappingError> {
  public:
    Events events;

    void
    handle(const anch::events::Event<anch::yaml::YAMLItem>& event) noexcept override {
      check(events.error.empty());
      events.items.emplace_back(event.body.getType(), event.body.getText());
    }

    void
    handle(const anch::events::Event<anch::yaml::MappingError>& event) noexcept override {
      check(events.error.empty());
      events.error = event.body.what();
      events.code = event.body.getErrorCode();
    }
  };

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
      const bool scalar = event == EventType::VNULL || event == EventType::TRUE || event == EventType::FALSE;
      const bool text = event == EventType::FIELD || event == EventType::STRING || event == EventType::NUMBER;
      check(text || (scalar && reader.options().raw_scalars) || reader.text().empty());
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
      events.code = err.getErrorCode();
      try {
	reader.next();
	std::abort(); // the reader can not continue after an error
      } catch(const anch::yaml::MappingError& again) {
	check(events.error == again.what());
      }
    }
    return events;
  }

  /*!
   * Check a scalar or the name of a field given as it is written: read alone, it gives the event
   *
   * \param written the text of the document
   * \param event the event of the document
   */
  void
  checkWritten(const std::string& written, const std::pair<EventType, std::string>& event) {
    if(written == event.second) { // a string for example
      return;
    }
    const bool field = event.first == EventType::FIELD;
    const std::string yaml = (field ? "? " : "") + written;
    anch::yaml::ReaderContext reader(yaml);
    reader.next();
    if(field) {
      reader.next();
    }
    check(reader.event() == event.first && reader.text() == event.second);
  }

  /*!
   * Check the events of a text whose scalars are given as they are written: same types and values, until an error about
   * the names of the fields or the size of the aliases, which are not the same ones
   */
  void
  checkRaw(std::string_view yaml, anch::yaml::MappingOptions options, const Events& events) {
    options.raw_scalars = true;
    anch::yaml::ReaderContext reader(yaml, options);
    const Events raw = read(reader);
    const auto differs = [](const Events& found) {
      return found.code == ErrorCode::DUPLICATED_FIELD || found.code == ErrorCode::POTENTIAL_OVERFLOW;
    };
    check(differs(raw) || differs(events)
	  || (raw.error == events.error && raw.items.size() == events.items.size()));
    const std::size_t size = std::min(raw.items.size(), events.items.size());
    for(std::size_t i = 0 ; i < size ; ++i) {
      check(raw.items[i].first == events.items[i].first);
      checkWritten(raw.items[i].second, events.items[i]);
    }
  }

  /*!
   * Write the first document which has not been written yet, and remove what JSON does not have from its events
   * (\c finite becomes \c false )
   */
  std::string
  write(std::vector<std::pair<EventType, std::string>>::iterator& iter, bool& finite) {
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
	    finite = false;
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

  /*! Check the conversion of a text: the JSON of its document, or an error when JSON can not have it */
  void
  checkConversion(std::string_view yaml, const anch::yaml::MappingOptions& options,
		  const std::vector<std::string>& documents, bool finite) {
    const bool valid = finite && documents.size() <= 1;
    try {
      const std::string json = anch::yaml::toJson(yaml, options);
      check(valid && json == (documents.empty() ? "null" : documents.front()));
      // Documented size: 6 times the text and the aliased values, and "null" (empty text, '?' which is {"":null})
      const std::size_t aliases = yaml.contains('*') ? options.max_alias_expansion : 0;
      check(json.size() <= 6 * (yaml.size() + aliases) + 4);
    } catch(const anch::yaml::MappingError& err) {
      check(!valid && err.getErrorCode() == ErrorCode::UNSUPPORTED);
    }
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
  // Same events, or same error, with the SAX reader on a stream
  {
    anch::yaml::MappingOptions small = options;
    small.buffer_size = 1;
    Observer observer;
    std::istringstream input{std::string(yaml)};
    anch::yaml::Reader stream(input, small);
    stream.itemObs().addObserver(observer);
    stream.errorObs().addObserver(observer);
    stream.parse();
    check(observer.events == events);
  }
  checkRaw(yaml, options, events);
  if(!events.error.empty()) {
    try {
      anch::yaml::toJson(yaml, options);
      std::abort(); // an invalid text can not be converted
    } catch(const anch::yaml::MappingError&) {
      return 0;
    }
  }
  // JSON is YAML: the documents have the same events once they are written in JSON
  std::string all;
  std::vector<std::string> documents;
  bool finite = true;
  for(auto iter = events.items.begin() ; iter->first != EventType::END_STREAM ; ) {
    const std::string json = write(iter, finite);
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
    documents.push_back(json);
  }
  checkConversion(yaml, options, documents, finite);
  anch::yaml::ReaderContext again(all, options);
  check(read(again) == events);
  return 0;
}
