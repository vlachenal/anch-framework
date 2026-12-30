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
#pragma once

// Internal header: compiled schemas of the validator (not installed)

#include <cstddef>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "val/constraints.hpp"
#include "xml/mappingError.hpp"
#include "xsd/schema.hpp"

namespace anch::xsd::detail {

  // Built-in types (lexical.cpp) +
  /*! Primitive type: lexical form, value comparison and facets */
  enum class Primitive {
    ANY,
    STRING,
    BOOLEAN,
    DECIMAL,
    FLOAT,
    DURATION,
    DATE_TIME,
    TIME,
    DATE,
    G_YEAR_MONTH,
    G_YEAR,
    G_MONTH_DAY,
    G_DAY,
    G_MONTH,
    HEX_BINARY,
    BASE64_BINARY,
    ANY_URI,
    QNAME
  };

  /*! Lexical constraint of a derived built-in type */
  enum class Lexical {
    NONE,
    INTEGER,
    LANGUAGE,
    NMTOKEN,
    NAME,
    NCNAME
  };

  /*! Built-in simple type */
  struct Builtin {
    std::string_view name;
    Primitive primitive;
    WhiteSpace whiteSpace;
    Lexical lexical = Lexical::NONE;
    std::string_view min = {};  // integer types bounds
    std::string_view max = {};
    std::string_view item = {}; // built-in list types
  };

  /*! Decimal value: sign, integer digits without leading zeros, fraction digits without trailing zeros */
  struct Decimal {
    bool negative = false;
    std::string integer;
    std::string fraction;
  };

  /*! Lexical and value check of an atomic value (already normalized) */
  struct Value {
    std::optional<Decimal> decimal;
    std::optional<double> number;
    std::size_t length = 0;
  };
  // Built-in types (lexical.cpp) -

  // Compiled schemas +
  /*! Restriction step: facets */
  struct Step {
    std::optional<std::size_t> length;
    std::optional<std::size_t> minLength;
    std::optional<std::size_t> maxLength;
    std::optional<std::size_t> totalDigits;
    std::optional<std::size_t> fractionDigits;
    std::vector<std::pair<std::string, anch::val::Pattern>> patterns;
    std::vector<std::string> enumeration;
    std::optional<std::string> minInclusive;
    std::optional<std::string> maxInclusive;
    std::optional<std::string> minExclusive;
    std::optional<std::string> maxExclusive;
  };

  /*! Compiled simple type */
  struct Simple {
    std::string name;
    const Builtin* builtin = nullptr;
    WhiteSpace whiteSpace = WhiteSpace::PRESERVE;
    const Simple* item = nullptr;
    std::vector<Step> steps;
  };

  struct ElementDecl;

  /*! Compiled attribute */
  struct AttributeDecl {
    QName name;
    const Simple* type = nullptr;
    bool required = false;
    std::optional<std::string> defaultValue;
    std::optional<std::string> fixed;
  };

  /*! Compiled particle */
  struct Particle {
    const ElementDecl* element = nullptr;
    std::size_t minOccurs = 1;
    std::optional<std::size_t> maxOccurs = 1;
  };

  /*! Compiled complex type */
  struct Complex {
    bool any = false;
    bool simpleContent = false;
    const Simple* text = nullptr;
    std::vector<Particle> sequence;
    std::vector<AttributeDecl> attributes;
    bool compiled = false;
    bool compiling = false;
  };

  /*! Compiled element */
  struct ElementDecl {
    QName name;
    const Simple* simple = nullptr;
    const Complex* complex = nullptr;
    bool nillable = false;
    std::optional<std::string> defaultValue;
    std::optional<std::string> fixed;
  };

  /*! Compiled schemas */
  struct Compiled {
    std::deque<Simple> simples;
    std::deque<Complex> complexes;
    std::deque<ElementDecl> elements;
    std::map<QName, const Simple*> namedSimples;
    std::map<QName, Complex*> namedComplexes;
    std::map<QName, const ElementDecl*> globals;
    std::set<QName> compilingSimples;
    const Complex* anyType = nullptr;
  };

  // Compiled schemas -

  // Values +
  /*!
   * Built-in simple type
   *
   * \param name the local name of the type (XML Schema namespace)
   *
   * \return the type, \c nullptr when it is unknown
   */
  const Builtin* builtin(std::string_view name) noexcept;

  /*!
   * Normalize white spaces
   *
   * \param value the value
   * \param mode the white spaces normalization
   *
   * \return the normalized value
   */
  std::string normalize(std::string_view value, anch::xsd::WhiteSpace mode);

  /*!
   * Parse a decimal value
   *
   * \param text the lexical form
   * \param integer \c true for integers (no fraction)
   *
   * \return the value, \c std::nullopt when the lexical form is not valid
   */
  std::optional<Decimal> parseDecimal(std::string_view text, bool integer);

  /*!
   * Compare decimal values
   *
   * \param left the first value
   * \param right the second value
   *
   * \return \c < 0 , \c 0 or \c > 0
   */
  int compare(const Decimal& left, const Decimal& right) noexcept;

  /*!
   * Parse a floating point value ( \c INF , \c -INF and \c NaN included; out of range values are infinite)
   *
   * \param text the lexical form
   *
   * \return the value, \c std::nullopt when the lexical form is not valid
   */
  std::optional<double> parseFloat(std::string_view text);

  /*!
   * Parse an atomic value (already normalized)
   *
   * \param type the type
   * \param value the value
   * \param res the parsed value
   *
   * \return the error message, \c std::nullopt when the value is valid
   */
  std::optional<std::string> parseAtomic(const Simple& type, std::string_view value, Value& res);

  /*!
   * Text of a qualified name ( \c xs:local , \c {uri}local or \c local )
   *
   * \param name the name
   *
   * \return the text
   */
  std::string text(const anch::xsd::QName& name);

  /*!
   * Equality of two values of a type
   *
   * \param type the type
   * \param value the value
   * \param parsed the parsed value
   * \param other the other value
   *
   * \return \c true when the values are equal
   */
  bool equals(const Simple& type, std::string_view value, const Value& parsed, std::string_view other);

  /*!
   * Check a value: lexical form and facets
   *
   * \param type the type
   * \param raw the value (not normalized)
   *
   * \return the error code and message, \c std::nullopt when the value is valid
   */
  std::optional<std::pair<anch::xml::ErrorCode, std::string>> checkValue(const Simple& type, std::string_view raw);
  // Values -

  /*!
   * Compile schemas
   *
   * \param schemas the schemas
   * \param compiled the compiled schemas
   *
   * \throw anch::xsd::SchemaError invalid schemas
   */
  void compile(const anch::xsd::SchemaSet& schemas, Compiled& compiled);

}  // anch::xsd::detail
