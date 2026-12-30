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
#include "json/value.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "json/constants.hpp"
#include "json/lexer.hpp"
#include "json/mappingError.hpp"
#include "json/numberScanner.hpp"
#include "json/primitiveMapper.hpp"

#include "json/detail/pointer.hpp"

using anch::json::Array;
using anch::json::ErrorCode;
using anch::json::Field;
using anch::json::MappingError;
using anch::json::Number;
using anch::json::Object;
using anch::json::Value;


// Reader +
namespace {

  /*!
   * Read a number
   *
   * \param first its first character, which has already been read
   * \param context the reader context
   *
   * \return the number
   *
   * \throw anch::json::MappingError invalid number
   */
  Number
  readNumber(char first, anch::json::ReaderContext& context) {
    if(first != '-' && (first < '0' || first > '9')) {
      throw MappingError(ErrorCode::INVALID_FORMAT, context);
    }
    try {
      return Number(anch::json::scanNumber(context, anch::json::isNumberChar));
    } catch(const std::invalid_argument&) {
      throw MappingError(ErrorCode::INVALID_FORMAT, context);
    }
  }

  /*!
   * \brief Reader of values of any type
   *
   * The places of the enclosing values are kept to give the path of an error, which is written once: names can be long
   * and values nested, a path completed by each enclosing value would be slow.
   */
  class ValueReader {

    // Attributes +
  private:
    /*! Place of a value in an object or in an array */
    struct Place {
      /*! Field of an object */
      bool object;
      /*! Name of the field */
      std::string field;
      /*! Index of the item */
      std::size_t index;
    };

    /*! Reader context */
    anch::json::ReaderContext& _context;

    /*! Places of the value being read and of its enclosing values, from the root */
    std::vector<Place> _places;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ValueReader constructor
     *
     * \param context the reader context
     */
    explicit
    ValueReader(anch::json::ReaderContext& context): _context(context), _places() {
      // Nothing to do
    }
    // Constructors -

    // Methods +
  public:
    /*!
     * Read a value
     *
     * \return the value
     *
     * \throw anch::json::MappingError invalid value (with its path)
     */
    Value
    readValue() {
      try {
	return value();
      } catch(MappingError& error) {
	error.prependPath(path());
	throw;
      }
    }

    /*!
     * Read an object whose first character has already been read
     *
     * \return the object
     *
     * \throw anch::json::MappingError invalid object (with its path)
     */
    Object
    readObject() {
      try {
	return object();
      } catch(MappingError& error) {
	error.prependPath(path());
	throw;
      }
    }

  private:
    Value
    value() {
      const char first = _context.discard();
      switch(first) {
      case 'n':
	anch::json::lexNull(_context);
	return Value();
      case 't':
	anch::json::lexTrue(_context);
	return Value(true);
      case 'f':
	anch::json::lexFalse(_context);
	return Value(false);
      case anch::json::STRING_DELIMITER:
	return Value(text());
      case anch::json::ARRAY_BEGIN:
	return Value(array());
      case anch::json::OBJECT_BEGIN:
	return Value(object());
      default:
	return Value(readNumber(first, _context));
      }
    }

    std::string
    text() {
      std::string text;
      anch::json::lexStringContent(text, _context);
      return text;
    }

    Array
    array() {
      const anch::json::DepthGuard guard(_context);
      Array items;
      char current = _context.discard();
      if(current == anch::json::ARRAY_END) {
	return items;
      }
      _context.back();
      do {
	_places.push_back(Place{.object = false, .field = {}, .index = items.size()});
	items.push_back(value());
	_places.pop_back();
	current = _context.discard();
      } while(current == anch::json::FIELD_SEPARATOR);
      if(current != anch::json::ARRAY_END) {
	throw MappingError(ErrorCode::INVALID_FORMAT, _context);
      }
      return items;
    }

    Object
    object() {
      std::vector<Field> fields;
      anch::json::lexObject([this, &fields](const std::string& name, anch::json::ReaderContext&) {
	_places.push_back(Place{.object = true, .field = name, .index = 0});
	Value read = value();
	fields.push_back(Field{std::move(_places.back().field), std::move(read)});
	_places.pop_back();
      }, _context);
      return Object(std::move(fields));
    }

    /*! Path of the value being read (JSON Pointer) */
    std::string
    path() const {
      std::string path;
      for(const Place& place : _places) {
	if(place.object) {
	  anch::json::detail::appendField(path, place.field);
	} else {
	  anch::json::detail::appendIndex(path, place.index);
	}
      }
      return path;
    }
    // Methods -

  };

}
// Reader -

// Writer +
namespace {

  void writeValue(const Value& value, anch::json::WriterContext& context);

  void
  writeArray(const Array& items, anch::json::WriterContext& context) {
    if(items.empty()) { // on one line, even with an indentation
      context.write(std::string_view("[]"));
      return;
    }
    context.beginArray();
    for(const Value& item : items) {
      context.next();
      writeValue(item, context);
    }
    context.endArray();
  }

  void
  writeObject(const Object& object, anch::json::WriterContext& context) {
    if(object.fields().empty()) { // on one line, even with an indentation
      context.write(std::string_view("{}"));
      return;
    }
    context.beginObject();
    for(const Field& field : object.fields()) {
      context.writeField(field.name);
      writeValue(field.value, context);
    }
    context.endObject();
  }

  void
  writeValue(const Value& value, anch::json::WriterContext& context) {
    if(const Object* const object = value.object()) {
      writeObject(*object, context);
    } else if(const Array* const items = value.array()) {
      writeArray(*items, context);
    } else if(const std::string* const text = value.text()) {
      context.writeString(*text);
    } else if(const Number* const number = value.number()) {
      context.write(number->text());
    } else if(const bool* const boolean = value.boolean()) {
      context.write(*boolean ? std::string_view("true") : std::string_view("false"));
    } else {
      context.write(std::string_view("null"));
    }
  }

}
// Writer -

// PrimitiveMapper of Value, Object and Number +
namespace anch::json {

  template<typename T>
  PrimitiveMapper<T>::PrimitiveMapper(): anch::json::GenericMapper<PrimitiveMapper<T>, T>() {
    // Nothing to do
  }

  template<typename T>
  PrimitiveMapper<T>::~PrimitiveMapper() {
    // Nothing to do
  }

  template<>
  void
  PrimitiveMapper<Value>::serializeValue(const Value& value, anch::json::WriterContext& context) const {
    writeValue(value, context);
  }

  template<>
  bool
  PrimitiveMapper<Value>::deserializeValue(Value& value, anch::json::ReaderContext& context) const {
    value = ValueReader(context).readValue();
    return true; // null is a value
  }

  template<>
  void
  PrimitiveMapper<Object>::serializeValue(const Object& value, anch::json::WriterContext& context) const {
    writeObject(value, context);
  }

  template<>
  bool
  PrimitiveMapper<Object>::deserializeValue(Object& value, anch::json::ReaderContext& context) const {
    if(!anch::json::objectHasValueLex(context)) {
      return false;
    }
    value = ValueReader(context).readObject();
    return true;
  }

  template<>
  void
  PrimitiveMapper<Number>::serializeValue(const Number& value, anch::json::WriterContext& context) const {
    context.write(value.text());
  }

  template<>
  bool
  PrimitiveMapper<Number>::deserializeValue(Number& value, anch::json::ReaderContext& context) const {
    const char first = context.discard();
    if(first == 'n') {
      anch::json::lexNull(context);
      return false;
    }
    value = readNumber(first, context);
    return true;
  }

  template class PrimitiveMapper<Value>;
  template class PrimitiveMapper<Object>;
  template class PrimitiveMapper<Number>;

}  // anch::json
// PrimitiveMapper of Value, Object and Number -
