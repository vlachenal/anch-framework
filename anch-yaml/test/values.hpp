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
#pragma once

// Values of YAML texts written as JSON, and assertions of the anch-yaml tests

#include <format>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "json/writerContext.hpp"
#include "ut/assert.hpp"
#include "yaml/readerContext.hpp"

namespace anch::yaml::test {

  /*!
   * Write the documents of a reader as JSON texts. Numbers which JSON does not have are written as they are given.
   *
   * \param reader the reader
   *
   * \return one text by document
   */
  inline std::vector<std::string>
  documents(anch::yaml::ReaderContext& reader) {
    std::vector<std::string> res;
    while(true) {
      std::ostringstream out;
      {
	anch::json::WriterContext writer(out, anch::json::MappingOptions());
	std::vector<bool> arrays = {false}; // open collections: true for an array
	while(reader.next() != EventType::END_DOCUMENT) {
	  const EventType event = reader.event();
	  if(event == EventType::END_STREAM) {
	    anch::ut::assertThat(arrays.size() == 1, "The last document has no end");
	    return res;
	  }
	  if(arrays.back() && event != EventType::END_ARRAY) {
	    writer.next();
	  }
	  switch(event) {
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
	    writer.writeField(reader.text());
	    break;
	  case EventType::NUMBER:
	    writer.write(reader.text());
	    break;
	  case EventType::STRING:
	    writer.writeString(reader.text());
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
	anch::ut::assertThat(arrays.size() == 1, "A collection has no end");
      }
      res.push_back(std::move(out).str());
    }
  }

  /*!
   * Write the documents of a text as JSON texts
   *
   * \param yaml the text
   * \param options the options
   *
   * \return the texts, separated by line feeds
   */
  inline std::string
  values(std::string_view yaml, const anch::yaml::MappingOptions& options = anch::yaml::MappingOptions()) {
    anch::yaml::ReaderContext reader(yaml, options);
    std::string res;
    for(const std::string& document : documents(reader)) {
      res += (res.empty() ? "" : "\n") + document;
    }
    return res;
  }

  /*!
   * Write the events of a text with their depths and positions: "<event>/<depth>@<line>:<column>"
   *
   * \param reader the reader
   *
   * \return the events, separated by spaces: values as in JSON, "name:" for a field, ";" for the end of a document
   */
  inline std::string
  events(anch::yaml::ReaderContext& reader) {
    std::string res;
    while(reader.next() != EventType::END_STREAM) {
      switch(reader.event()) {
      case EventType::VNULL:
	res += "null";
	break;
      case EventType::TRUE:
	res += "true";
	break;
      case EventType::FALSE:
	res += "false";
	break;
      case EventType::FIELD:
	res.append(reader.text()).append(":");
	break;
      case EventType::NUMBER:
	res += reader.text();
	break;
      case EventType::STRING:
	res.append("\"").append(reader.text()).append("\"");
	break;
      case EventType::BEGIN_OBJECT:
	res += "{";
	break;
      case EventType::END_OBJECT:
	res += "}";
	break;
      case EventType::BEGIN_ARRAY:
	res += "[";
	break;
      case EventType::END_ARRAY:
	res += "]";
	break;
      default:
	res += ";";
      }
      res += std::format("/{}@{}:{} ", reader.depth(), reader.line(), reader.column());
    }
    if(!res.empty()) {
      res.pop_back();
    }
    return res;
  }

  /*!
   * Error of a text
   *
   * \param yaml the text
   * \param options the options
   *
   * \return the error, if the text is refused
   */
  inline std::optional<anch::yaml::MappingError>
  error(std::string_view yaml, const anch::yaml::MappingOptions& options = anch::yaml::MappingOptions()) {
    try {
      values(yaml, options);
    } catch(const anch::yaml::MappingError& err) {
      return err;
    }
    return std::nullopt;
  }

  /*!
   * Check the values of a text
   *
   * \param yaml the text
   * \param expected the documents as JSON texts, separated by line feeds
   * \param options the options
   */
  inline void
  expect(std::string_view yaml, std::string_view expected,
	 const anch::yaml::MappingOptions& options = anch::yaml::MappingOptions()) {
    std::string found;
    try {
      found = values(yaml, options);
    } catch(const anch::yaml::MappingError& err) {
      anch::ut::assertThat(false, "Unexpected error for '{}': {}", yaml, err.what());
    }
    anch::ut::assertThat(found == expected, "'{}': '{}' expected, '{}' found", yaml, expected, found);
  }

  /*!
   * Check that a text is refused
   *
   * \param yaml the text
   * \param position the position of the error: "line:column"
   * \param code the error code
   * \param options the options
   */
  inline void
  refuse(std::string_view yaml, std::string_view position, anch::yaml::ErrorCode code = ErrorCode::INVALID_FORMAT,
	 const anch::yaml::MappingOptions& options = anch::yaml::MappingOptions()) {
    const std::optional<anch::yaml::MappingError> err = error(yaml, options);
    anch::ut::assertThat(err.has_value(), "'{}' should be refused", yaml);
    anch::ut::assertThat(err->getErrorCode() == code, "'{}': unexpected error code ({})", yaml, err->what());
    const std::string found = std::to_string(err->getLine()) + ":" + std::to_string(err->getColumn());
    anch::ut::assertThat(found == position, "'{}': error at {} expected, found: {}", yaml, position, err->what());
  }

}  // anch::yaml::test
