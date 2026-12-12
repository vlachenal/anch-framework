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

#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <utility>


namespace anch::val::detail {

  /*! Constraint is not an \ref anch::val::Items constraint */
  template<typename C>
  struct IsItems: std::false_type {};

  /*! Constraint is an \ref anch::val::Items constraint */
  template<typename... C>
  struct IsItems<anch::val::Items<C...>>: std::true_type {};

  /*!
   * Compare numbers: integers without conversion, floating point numbers as \c long \c double
   *
   * \return \c true when \c a is lower than \c b
   */
  template<anch::val::Number A, anch::val::Number B>
  constexpr bool
  lessThan(A a, B b) {
    if constexpr (std::integral<A> && std::integral<B>) {
      return std::cmp_less(a, b);
    } else {
      return static_cast<long double>(a) < static_cast<long double>(b);
    }
  }

  /*!
   * Compare values (integers are compared without conversion)
   *
   * \return \c true when values are equal
   */
  template<typename A, typename B>
  constexpr bool
  equals(const A& a, const B& b) {
    if constexpr (anch::val::Number<A> && anch::val::Number<B> && std::integral<A> && std::integral<B>) {
      return std::cmp_equal(a, b);
    } else {
      return a == b;
    }
  }

  template<typename V>
  std::string
  decimalOf(const V& value) {
    if constexpr (anch::val::StringLike<V>) {
      return std::string(std::string_view(value));
    } else if constexpr (std::integral<V>) {
      char buffer[48];
      const std::to_chars_result res = std::to_chars(buffer, buffer + sizeof(buffer), value);
      return std::string(buffer, res.ptr);
    } else {
      if(!std::isfinite(value)) {
	return std::string();
      }
      std::string buffer(std::numeric_limits<V>::max_exponent10 + std::numeric_limits<V>::max_digits10 + 8, '\0');
      const std::to_chars_result res = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::fixed);
      if(res.ec != std::errc()) {
	return std::string();
      }
      buffer.resize(static_cast<std::size_t>(res.ptr - buffer.data()));
      return buffer;
    }
  }

  template<typename V>
  std::string
  formatValue(const V& value) {
    if constexpr (anch::val::StringLike<V>) {
      std::string res = "'";
      res += std::string_view(value);
      res += '\'';
      return res;
    } else if constexpr (std::is_default_constructible_v<std::formatter<V, char>>) {
      return std::format("{}", value);
    } else {
      return std::string();
    }
  }

  template<typename C, typename P, typename X>
  void
  applyConstraint(const C& constraint, const P& value, X& context) {
    if constexpr (std::same_as<C, anch::val::Required> || anch::FieldOption<C>) {
      // Required is checked by object mapper ; field options are used by formats
    } else if constexpr (anch::val::isNullable<P>()) {
      if(value) {
	applyConstraint(constraint, *value, context);
      }
    } else if constexpr (IsItems<C>::value) {
      constraint.apply(value, context);
    } else {
      std::string message;
      if(!constraint.check(value, message)) [[unlikely]] {
	anch::val::CheckContext<X>::violation(context, message);
      }
    }
  }

  template<typename P, typename X, typename... C>
  void
  checkConstraints(const P& value, X& context, const C&... constraints) {
    if(!anch::val::CheckContext<X>::enabled(context)) {
      return;
    }
    (applyConstraint(constraints, value, context), ...);
  }

}  // anch::val::detail
