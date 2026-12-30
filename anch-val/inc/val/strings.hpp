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

#include "anch-val-export.hpp"

#include "val/checks.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>


namespace anch::val {

  /*!
   * \brief Minimum string length constraint ( \c minLength )
   *
   * Length is the number of Unicode code points (UTF-8), as in JSON Schema.
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT MinLength {
    /*! Minimum length */
    std::size_t value;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param str the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::StringLike V>
    bool check(const V& str, std::string& message) const;
  };

  /*!
   * \brief Maximum string length constraint ( \c maxLength )
   *
   * Length is the number of Unicode code points (UTF-8), as in JSON Schema.
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT MaxLength {
    /*! Maximum length */
    std::size_t value;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param str the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::StringLike V>
    bool check(const V& str, std::string& message) const;
  };

  /*!
   * \brief Exact length constraint (XSD \c length facet)
   *
   * Length of a string is its number of Unicode code points (UTF-8), length of a collection its number of items
   * (XSD lists).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct ANCH_VAL_EXPORT Length {
    /*! Length */
    std::size_t value;

    /*!
     * Check string length
     *
     * \tparam V the value type
     *
     * \param str the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::StringLike V>
    bool check(const V& str, std::string& message) const;

    /*!
     * Check number of items
     *
     * \tparam V the collection type
     *
     * \param items the collection
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::Collection V>
    bool check(const V& items, std::string& message) const;
  };

  /*!
   * Pattern matcher: returns \c true when the value matches the pattern
   *
   * \since 0.2
   */
  using PatternMatcher = std::function<bool(std::string_view)>;

  /*!
   * Pattern compiler: builds the matcher of a pattern (ECMA-262 regular expression for JSON Schema)
   *
   * \since 0.2
   */
  using PatternCompiler = std::function<anch::val::PatternMatcher(std::string_view)>;

  /*!
   * Pattern syntax
   *
   * \since 0.3
   */
  enum class PatternSyntax {
    /*! ECMA-262 regular expression (JSON Schema): the pattern is searched in the value */
    ECMASCRIPT,
    /*! XML Schema regular expression (XSD \c pattern facet): the pattern matches the whole value */
    XSD
  };

  /*!
   * Set the pattern compiler used by \ref anch::val::pattern . The default compiler uses \ref anch::val::Regex .
   * Another engine (ICU, PCRE2, ...) can be used for the patterns that it refuses: Unicode properties
   * ( <tt>\\p{L}</tt> ), back references. The values are often untrusted: a pattern which can be matched in many ways
   * ( <tt>^(a+)+$</tt> ) can block a thread with an engine which uses backtracking.\n
   * The compiler is used when patterns are built: it has to be set before mappers registration (mappers are
   * registered on their first use). A pattern is compiled once for every format (each format registers the
   * description of a type): its matcher is shared until the compiler of its syntax is changed.
   *
   * \param compiler the compiler, \c nullptr to restore the default compiler
   *
   * \since 0.2
   */
  ANCH_VAL_EXPORT void setPatternCompiler(anch::val::PatternCompiler compiler);

  /*!
   * Set the pattern compiler of a syntax (see \ref setPatternCompiler(anch::val::PatternCompiler) "setPatternCompiler").
   * The default XSD compiler translates XSD patterns to \c std::regex , matched on the whole value
   * ( \c std::regex_match ), when the translation keeps their meaning: \c ^ and \c $ are ordinary characters,
   * \c \\s is <tt>[ \\t\\n\\r]</tt> , \c \\d is <tt>[0-9]</tt> (ASCII digits only). Constructs which need
   * Unicode properties ( \c \\p{..} , \c \\P{..} , \c \\i , \c \\I , \c \\c , \c \\C , \c \\w , \c \\W ) and
   * character class subtractions ( <tt>[a-z-[aeiou]]</tt> ) are refused ( \c std::invalid_argument ): another
   * compiler (ICU, PCRE2, ...) can be plugged for them.
   *
   * \param syntax the pattern syntax
   * \param compiler the compiler, \c nullptr to restore the default compiler
   *
   * \since 0.3
   */
  ANCH_VAL_EXPORT void setPatternCompiler(anch::val::PatternSyntax syntax, anch::val::PatternCompiler compiler);

  /*!
   * \brief String pattern constraint ( \c pattern )
   *
   * With ECMAScript syntax ( \ref anch::val::pattern ), the pattern is searched in the value (it is not anchored: use
   * \c ^ and \c $ to match the whole value), as in JSON Schema. With XSD syntax ( \ref anch::val::xsdPattern ), it
   * matches the whole value.
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT Pattern {
    /*! Pattern matcher */
    std::shared_ptr<const anch::val::PatternMatcher> matcher;

    /*! Pattern */
    std::string source;

    /*! Pattern syntax */
    anch::val::PatternSyntax syntax = anch::val::PatternSyntax::ECMASCRIPT;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param str the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::StringLike V>
    bool check(const V& str, std::string& message) const;
  };

  /*!
   * Format validator: returns \c true when the value is valid
   *
   * \since 0.2
   */
  using FormatValidator = std::function<bool(std::string_view)>;

  /*!
   * Register format validator (thread safe). It replaces the validator already registered with this name.\n
   * Registered formats:
   *  - \c email : dot-atom local part (64 characters at most) and host name domain (no quoted local part nor
   *    address literal) ;
   *  - \c hostname : RFC 1123 host name (labels of 63 characters at most, 253 characters at most) ;
   *  - \c ipv4 and \c ipv6 : \c inet_pton (no leading zero in IPv4 addresses, no IPv6 zone) ;
   *  - \c uri : RFC 3986 scheme followed by URI characters (percent encoding is checked, not the URI structure) ;
   *  - \c byte : base64 with padding (RFC 4648) ;
   *  - \c uuid (with \c ANCH_UUID ), \c date-time , \c date and \c time (with \c ANCH_DATE , RFC 3339
   *    \c date-time , \c full-date and \c full-time , anch-date range: years 1678 to 2261 for \c date-time ).
   *
   * \param name the format name
   * \param validator the validator, \c nullptr to remove the format
   *
   * \since 0.2
   */
  ANCH_VAL_EXPORT void registerFormat(const std::string& name, anch::val::FormatValidator validator);

  /*!
   * Check a value with the validator of a format ( \ref anch::val::registerFormat , thread safe)
   *
   * \param name the format name
   * \param value the value
   *
   * \return \c true when the value is valid ; no value when the format is unknown
   *
   * \since 0.6
   */
  ANCH_VAL_EXPORT std::optional<bool> checkFormat(const std::string& name, std::string_view value);

  /*!
   * \brief String format constraint ( \c format )
   *
   * The validator is found in the formats registry when the value is checked ( \ref anch::val::registerFormat ).
   * Unknown formats are not checked (formats are annotations in JSON Schema).
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT Format {
    /*! Format name */
    std::string name;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param str the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid or format is unknown
     */
    template<anch::val::StringLike V>
    bool check(const V& str, std::string& message) const;
  };

  // Constraints factories +

  /*!
   * \c minLength constraint
   *
   * \param length the minimum length (Unicode code points)
   *
   * \return the constraint
   *
   * \since 0.2
   */
  constexpr anch::val::MinLength minLength(std::size_t length);

  /*!
   * \c maxLength constraint
   *
   * \param length the maximum length (Unicode code points)
   *
   * \return the constraint
   *
   * \since 0.2
   */
  constexpr anch::val::MaxLength maxLength(std::size_t length);

  /*!
   * \c pattern constraint
   *
   * \param source the pattern (ECMA-262 regular expression with the default compiler, see \ref anch::val::Regex )
   *
   * \return the constraint
   *
   * \throw std::invalid_argument invalid or refused pattern (default compiler)
   *
   * \since 0.2
   */
  ANCH_VAL_EXPORT anch::val::Pattern pattern(std::string_view source);

  /*!
   * XSD \c pattern facet: the pattern matches the whole value
   *
   * \param source the pattern (XML Schema regular expression)
   *
   * \return the constraint
   *
   * \throw std::invalid_argument pattern not supported by the default compiler (see
   *        \ref setPatternCompiler(anch::val::PatternSyntax, anch::val::PatternCompiler) "setPatternCompiler")
   * \throw std::regex_error invalid pattern (default compiler)
   *
   * \since 0.3
   */
  ANCH_VAL_EXPORT anch::val::Pattern xsdPattern(std::string_view source);

  /*!
   * XSD \c length facet
   *
   * \param length the length (code points of a string, items of a collection)
   *
   * \return the constraint
   *
   * \since 0.3
   */
  constexpr anch::val::Length length(std::size_t length);

  /*!
   * \c format constraint
   *
   * \param name the format name
   *
   * \return the constraint
   *
   * \since 0.2
   */
  anch::val::Format format(std::string name);

  // Constraints factories -

}  // anch::val

#include "val/impl/strings.hpp"
