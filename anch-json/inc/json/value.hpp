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

#include "anch-json-export.hpp"

#include <compare>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <istream>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

#include "json/mappingOptions.hpp"
#include "val/scalar.hpp"

namespace anch::json {

  class Value;
  struct Field;

  /*! Items of a JSON array */
  using Array = std::vector<anch::json::Value>;

  /*!
   * \brief JSON number, kept as it is written: no digit is lost ( \c 10.00 is written again \c 10.00 )
   *
   * Numbers are compared by their exact value, whatever their size and the way they are written: \c 1 , \c 1.0 and
   * \c 10e-1 are equal, \c 12345678901234567890 and \c 12345678901234567891 are different. Exponents are limited to
   * 10^18 in comparisons.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_JSON_EXPORT Number {

    // Attributes +
  private:
    /*! Text of the number */
    std::string _text;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Number default constructor: \c 0
     */
    Number();

    /*!
     * \ref Number constructor
     *
     * \param text the number as it is written in a JSON document
     *
     * \throw std::invalid_argument the text is not a JSON number
     */
    explicit Number(std::string_view text);

    /*!
     * \ref Number constructor.\n
     * Floating point numbers are written with the shortest text which can be read back without precision loss.
     *
     * \tparam N the number type
     *
     * \param value the number
     *
     * \throw std::invalid_argument infinite value or NaN: they do not exist in JSON
     */
    template<anch::val::Number N>
    Number(N value);
    // Constructors -

    // Accessors +
  public:
    /*!
     * Text getter
     *
     * \return the number as it is written in a JSON document
     */
    const std::string& text() const noexcept;

    /*!
     * Check if the value of the number is an integer: \c 1.0 and \c 1e3 are integers
     *
     * \return \c true when the number has no fractional part
     */
    bool isInteger() const noexcept;

    /*!
     * Convert the number
     *
     * \tparam N the number type
     *
     * \return the value, rounded to the nearest one for a floating point type ; empty when the type can not hold it:
     *         out of range, or fractional part for an integer type
     */
    template<anch::val::Number N>
    std::optional<N> to() const;

    /*!
     * Hash the value: equal numbers have the same hash, whatever the way they are written
     *
     * \return the hash
     */
    std::size_t hash() const noexcept;
    // Accessors -

    // Methods +
  public:
    /*!
     * Check if this number is a multiple of another one. The exact values are used: \c 0.3 is a multiple of \c 0.1 .
     *
     * \param divisor the other number (the only multiple of \c 0 is \c 0 )
     *
     * \return \c true for a multiple ; no value when it is not computed, because the divisor has more than 18 digits
     *         (without the zeros at its start and at its end)
     */
    std::optional<bool> isMultipleOf(const Number& divisor) const noexcept;

    /*!
     * Compare the values of two numbers
     *
     * \param other the number to compare
     *
     * \return the order
     */
    std::weak_ordering operator<=>(const Number& other) const noexcept;

    /*!
     * Equality operator: same value
     *
     * \param other the number to compare
     *
     * \return \c true when the numbers have the same value
     */
    bool operator==(const Number& other) const noexcept;

  private:
    /*!
     * Write the value without decimal point nor exponent
     *
     * \return the digits and their sign ; empty when the value is not an integer or has more than 40 digits (more
     *         than any integer type)
     */
    std::string integer() const;
    // Methods -

  };

  /*!
   * \brief JSON object: fields in the order of the document
   *
   * The name of a field is unique: when a document repeats a name, its last value is kept, at the place of the first
   * one. Fields are found by their name in an index sorted by name when there are more than 16 fields.\n
   * Two objects are equal when they have the same fields, whatever their order.
   *
   * \snippet{trimleft} anch-json/examples/value.cpp build
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_JSON_EXPORT Object {

    // Attributes +
  private:
    /*! Fields, in the order of the document */
    std::vector<anch::json::Field> _fields;

    /*! Positions of the fields sorted by name ; without it, fields are searched one after the other */
    std::unique_ptr<std::vector<std::size_t>> _index;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Object default constructor: no field
     */
    Object() noexcept = default;

    /*!
     * \ref Object constructor.\n
     * An object of many fields is built faster from all its fields than with \ref set .
     *
     * \param fields the fields (the last value of a repeated name is kept)
     */
    explicit Object(std::vector<anch::json::Field> fields);

    /*!
     * \ref Object constructor
     *
     * \param fields the fields (the last value of a repeated name is kept)
     */
    Object(std::initializer_list<anch::json::Field> fields);

    /*!
     * \ref Object copy constructor
     *
     * \param other the object to copy
     */
    Object(const Object& other);

    /*!
     * \ref Object move constructor
     *
     * \param other the object to move
     */
    Object(Object&& other) noexcept = default;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Object destructor
     */
    ~Object() = default;
    // Destructor -

    // Accessors +
  public:
    /*!
     * Fields getter
     *
     * \return the fields, in the order of the document
     */
    const std::vector<anch::json::Field>& fields() const noexcept;

    /*!
     * Find the value of a field
     *
     * \param name the name of the field
     *
     * \return the value, \c nullptr when the field does not exist
     */
    const anch::json::Value* find(std::string_view name) const noexcept;

    /*!
     * Find the value of a field (modifiable)
     *
     * \param name the name of the field
     *
     * \return the value (valid until a field is added or removed), \c nullptr when the field does not exist
     */
    anch::json::Value* find(std::string_view name) noexcept;
    // Accessors -

    // Methods +
  public:
    /*!
     * Set the value of a field, which is added at the end when it does not exist
     *
     * \param name the name of the field
     * \param value the value
     *
     * \return this object
     */
    Object& set(std::string_view name, anch::json::Value value);

    /*!
     * Remove a field
     *
     * \param name the name of the field
     *
     * \return \c true when the field has been removed, \c false when it does not exist
     */
    bool remove(std::string_view name);

    /*!
     * Assignment operator
     *
     * \param other the object (a copy: it can be part of this object)
     *
     * \return this object
     */
    Object& operator=(Object other) noexcept;

    /*!
     * Equality operator: same fields, whatever their order
     *
     * \param other the object to compare
     *
     * \return \c true when the objects are equal
     */
    bool operator==(const Object& other) const;

  private:
    /*!
     * Find a field
     *
     * \param name the name of the field
     *
     * \return its position, the number of fields when it does not exist
     */
    std::size_t position(std::string_view name) const noexcept;
    // Methods -

  };

  /*!
   * \brief JSON value of any type: \c null , boolean, number, string, array or object
   *
   * The value owns its content: it can be copied and modified. The accessor of each type returns \c nullptr when the
   * value has another type.
   *
   * \snippet{trimleft} anch-json/examples/value.cpp read
   *
   * A value can be a field of an object described by \c anch::Mapping , for a content which has no description. JSON
   * \c null is then a value like the others: use \c std::optional to know if the field is present.\n
   * \n
   * A value uses 40 bytes on a 64 bits system, without its text when it has more than 15 characters. A document can use
   * up to 40 times its size in memory: use \ref MappingOptions::max_payload when it is not trusted.
   *
   * \author Vincent Lachenal
   *
   * \since 0.6
   */
  class ANCH_JSON_EXPORT Value {

    // Attributes +
  private:
    /*! Content (nothing for \c null ) */
    std::variant<std::monostate, bool, anch::json::Number, std::string, anch::json::Array, anch::json::Object> _content;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Value default constructor: \c null
     */
    Value() noexcept = default;

    /*!
     * \ref Value constructor: \c null
     */
    Value(std::nullptr_t) noexcept;

    /*!
     * \ref Value constructor: boolean (not a type which is converted to \c bool , such as a pointer)
     *
     * \param value the boolean
     */
    template<std::same_as<bool> B>
    Value(B value) noexcept;

    /*!
     * \ref Value constructor: number (see \ref Number )
     *
     * \tparam N the number type
     *
     * \param value the number
     *
     * \throw std::invalid_argument infinite value or NaN: they do not exist in JSON
     */
    template<anch::val::Number N>
    Value(N value);

    /*!
     * \ref Value constructor: number
     *
     * \param value the number
     */
    Value(anch::json::Number value) noexcept;

    /*!
     * \ref Value constructor: string
     *
     * \param value the string (UTF-8)
     */
    Value(std::string value) noexcept;

    /*!
     * \ref Value constructor: string
     *
     * \param value the string (UTF-8)
     */
    Value(std::string_view value);

    /*!
     * \ref Value constructor: string
     *
     * \param value the string (UTF-8)
     */
    Value(const char* value);

    /*!
     * \ref Value constructor: array
     *
     * \param value the items
     */
    Value(anch::json::Array value) noexcept;

    /*!
     * \ref Value constructor: object
     *
     * \param value the object
     */
    Value(anch::json::Object value) noexcept;

    /*!
     * \ref Value copy constructor
     *
     * \param other the value to copy
     */
    Value(const Value& other) = default;

    /*!
     * \ref Value move constructor
     *
     * \param other the value to move
     */
    Value(Value&& other) noexcept = default;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Value destructor
     */
    ~Value() = default;
    // Destructor -

    // Accessors +
  public:
    /*!
     * Check if the value is \c null
     *
     * \return \c true for \c null
     */
    bool isNull() const noexcept;

    /*!
     * Boolean getter
     *
     * \return the boolean, \c nullptr for another type
     */
    const bool* boolean() const noexcept;

    /*!
     * Number getter
     *
     * \return the number, \c nullptr for another type
     */
    const anch::json::Number* number() const noexcept;

    /*!
     * String getter
     *
     * \return the string (UTF-8), \c nullptr for another type
     */
    const std::string* text() const noexcept;

    /*!
     * Array getter
     *
     * \return the items, \c nullptr for another type
     */
    const anch::json::Array* array() const noexcept;

    /*!
     * Array getter (modifiable)
     *
     * \return the items, \c nullptr for another type
     */
    anch::json::Array* array() noexcept;

    /*!
     * Object getter
     *
     * \return the object, \c nullptr for another type
     */
    const anch::json::Object* object() const noexcept;

    /*!
     * Object getter (modifiable)
     *
     * \return the object, \c nullptr for another type
     */
    anch::json::Object* object() noexcept;

    /*!
     * Find the value of a field
     *
     * \param name the name of the field
     *
     * \return the value, \c nullptr when this value is not an object or does not have the field
     */
    const Value* find(std::string_view name) const noexcept;

    /*!
     * Find the value of a field (modifiable)
     *
     * \param name the name of the field
     *
     * \return the value, \c nullptr when this value is not an object or does not have the field
     */
    Value* find(std::string_view name) noexcept;

    /*!
     * Find an item
     *
     * \param index the index of the item, from \c 0
     *
     * \return the item, \c nullptr when this value is not an array or does not have the item
     */
    const Value* find(std::size_t index) const noexcept;

    /*!
     * Find an item (modifiable)
     *
     * \param index the index of the item, from \c 0
     *
     * \return the item, \c nullptr when this value is not an array or does not have the item
     */
    Value* find(std::size_t index) noexcept;

    /*!
     * Find the value given by a JSON Pointer (RFC 6901): \c /pets/3/name is the \c name field of the fourth item of the
     * \c pets array, and the empty pointer is this value. In a name, \c ~ is written \c ~0 and \c / is written \c ~1 .
     * Errors have the same paths ( \ref MappingError::getPath ).
     *
     * \param pointer the JSON Pointer
     *
     * \return the value, \c nullptr when it does not exist or when the pointer is not valid
     */
    const Value* resolve(std::string_view pointer) const;

    /*!
     * Find the value given by a JSON Pointer (modifiable)
     *
     * \param pointer the JSON Pointer
     *
     * \return the value, \c nullptr when it does not exist or when the pointer is not valid
     */
    Value* resolve(std::string_view pointer);
    // Accessors -

    // Methods +
  public:
    /*!
     * Assignment operator
     *
     * \param other the value (a copy: it can be part of this value)
     *
     * \return this value
     */
    Value& operator=(Value other) noexcept;

    /*!
     * Equality operator: same type and same content (see \ref Number and \ref Object )
     *
     * \param other the value to compare
     *
     * \return \c true when the values are equal
     */
    bool operator==(const Value& other) const;
    // Methods -

  };

  /*!
   * \brief Field of a JSON object
   *
   * \since 0.6
   */
  struct ANCH_JSON_EXPORT Field {
    /*! Name */
    std::string name;
    /*! Value */
    anch::json::Value value;
  };

  /*!
   * Read a JSON document of any type and structure
   *
   * \param input the input stream
   * \param options the options (spaces, limits)
   *
   * \return the value
   *
   * \throw anch::json::MappingError invalid document or limit
   *
   * \since 0.6
   */
  ANCH_JSON_EXPORT anch::json::Value parse(std::istream& input,
					   const anch::json::MappingOptions& options
					   = anch::json::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Read a JSON document of any type and structure
   *
   * \param input the document
   * \param options the options (spaces, limits)
   *
   * \return the value
   *
   * \throw anch::json::MappingError invalid document or limit
   *
   * \since 0.6
   */
  ANCH_JSON_EXPORT anch::json::Value parse(std::string_view input,
					   const anch::json::MappingOptions& options
					   = anch::json::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a JSON value
   *
   * \param value the value
   * \param out the output stream
   * \param options the options (indentation): \c null values and empty arrays and objects are always written
   *
   * \since 0.6
   */
  ANCH_JSON_EXPORT void serialize(const anch::json::Value& value,
				  std::ostream& out,
				  const anch::json::MappingOptions& options = anch::json::DEFAULT_MAPPING_OPTIONS);

  /*!
   * Write a JSON value
   *
   * \param value the value
   * \param options the options (indentation): \c null values and empty arrays and objects are always written
   *
   * \return the document
   *
   * \since 0.6
   */
  ANCH_JSON_EXPORT std::string serialize(const anch::json::Value& value,
					 const anch::json::MappingOptions& options
					 = anch::json::DEFAULT_MAPPING_OPTIONS);

  // Fields of described objects (json/factory.hpp) +
  template<typename T>
  constexpr bool isPrimitive();

  /*!
   * \ref anch::json::Value is mapped with a dedicated mapper (any JSON value)
   *
   * \return \c true
   */
  template<>
  constexpr bool isPrimitive<anch::json::Value>() {
    return true;
  }

  /*!
   * \ref anch::json::Object is mapped with a dedicated mapper (JSON object of any structure)
   *
   * \return \c true
   */
  template<>
  constexpr bool isPrimitive<anch::json::Object>() {
    return true;
  }

  /*!
   * \ref anch::json::Number is mapped with a dedicated mapper (JSON number, as it is written)
   *
   * \return \c true
   */
  template<>
  constexpr bool isPrimitive<anch::json::Number>() {
    return true;
  }
  // Fields of described objects (json/factory.hpp) -

}  // anch::json

namespace anch::val {

  /*! \c anch::json::Value is a scalar: its content is not described */
  template<>
  struct IsScalar<anch::json::Value>: std::true_type {};

  /*! \c anch::json::Object is a scalar: its content is not described */
  template<>
  struct IsScalar<anch::json::Object>: std::true_type {};

  /*! \c anch::json::Number is a scalar */
  template<>
  struct IsScalar<anch::json::Number>: std::true_type {};

}  // anch::val

#include "json/impl/value.hpp"
