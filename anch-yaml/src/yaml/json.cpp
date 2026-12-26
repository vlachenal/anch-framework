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
#include "yaml/json.hpp"

#include <format>
#include <sstream>
#include <utility>
#include <vector>

#include "json/writerContext.hpp"
#include "yaml/readerContext.hpp"

using anch::json::WriterContext;
using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::MappingOptions;
using anch::yaml::ReaderContext;

namespace {

  /*!
   * Options of the reader: the JSON texts of the scalars are needed
   *
   * \param options the options of the conversion
   *
   * \return the options
   */
  MappingOptions
  readerOptions(MappingOptions options) noexcept {
    options.raw_scalars = false;
    return options;
  }

  /*!
   * Write a number
   *
   * \param reader the reader, on the number
   * \param writer the JSON writer
   *
   * \throw anch::yaml::MappingError on infinite number and on \c .nan
   */
  void
  writeNumber(const ReaderContext& reader, WriterContext& writer) {
    const std::string_view number = reader.text();
    if(number.back() > '9') { // a JSON number ends with a digit, '.inf' and '.nan' with a letter
      reader.fail(ErrorCode::UNSUPPORTED, std::format("{} is not a JSON number", number));
    }
    writer.write(number);
  }

  /*!
   * Write a document
   *
   * \param reader the reader, on the first event of the document
   * \param writer the JSON writer
   */
  void
  writeDocument(ReaderContext& reader, WriterContext& writer) {
    std::vector<bool> arrays = {false}; // open collections: true for an array
    for(EventType event = reader.event() ; event != EventType::END_DOCUMENT ; event = reader.next()) {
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
	writeNumber(reader, writer);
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
      default: // end of an array
	writer.endArray();
	arrays.pop_back();
      }
    }
  }

  /*!
   * Convert the input of a reader
   *
   * \param reader the reader
   * \param json the output stream
   */
  void
  convert(ReaderContext& reader, std::ostream& json) {
    WriterContext writer(json, anch::json::MappingOptions());
    if(reader.next() == EventType::END_STREAM) {
      writer.write(std::string_view("null"));
      return;
    }
    writeDocument(reader, writer);
    if(reader.next() != EventType::END_STREAM) {
      reader.fail(ErrorCode::UNSUPPORTED, "several documents can not be converted to JSON");
    }
  }

}

void
anch::yaml::toJson(std::string_view yaml, std::ostream& json, const MappingOptions& options) {
  ReaderContext reader(yaml, readerOptions(options));
  convert(reader, json);
}

void
anch::yaml::toJson(std::istream& yaml, std::ostream& json, const MappingOptions& options) {
  ReaderContext reader(yaml, readerOptions(options));
  convert(reader, json);
}

std::string
anch::yaml::toJson(std::string_view yaml, const MappingOptions& options) {
  std::string buffer;
  buffer.reserve(yaml.size()); // JSON is shorter most of the time
  std::ostringstream json(std::move(buffer));
  toJson(yaml, json, options);
  return std::move(json).str();
}

std::string
anch::yaml::toJson(std::istream& yaml, const MappingOptions& options) {
  std::ostringstream json;
  toJson(yaml, json, options);
  return std::move(json).str();
}
