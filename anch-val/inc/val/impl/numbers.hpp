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

#include <cmath>
#include <format>
#include <stdexcept>


namespace anch::val {

  template<typename V>
  requires (anch::val::Number<V> || anch::val::StringLike<V>)
  bool
  TotalDigits::check(const V& decimal, std::string& message) const {
    const std::string text = anch::val::detail::decimalOf(decimal);
    const auto digits = anch::val::detail::decimalDigits(text);
    if(!digits) {
      message = "Value " + anch::val::detail::formatValue(decimal) + " is not a decimal";
      return false;
    }
    if(digits->first > value) {
      message = std::format("Value {} has {} digits, more than totalDigits {}", text, digits->first, value);
      return false;
    }
    return true;
  }

  template<typename V>
  requires (anch::val::Number<V> || anch::val::StringLike<V>)
  bool
  FractionDigits::check(const V& decimal, std::string& message) const {
    const std::string text = anch::val::detail::decimalOf(decimal);
    const auto digits = anch::val::detail::decimalDigits(text);
    if(!digits) {
      message = "Value " + anch::val::detail::formatValue(decimal) + " is not a decimal";
      return false;
    }
    if(digits->second > value) {
      message = std::format("Value {} has {} fraction digits, more than fractionDigits {}", text, digits->second, value);
      return false;
    }
    return true;
  }

  template<anch::val::Number N>
  template<anch::val::Number V>
  bool
  Minimum<N>::check(const V& number, std::string& message) const {
    bool invalid = exclusive ? !anch::val::detail::lessThan(value, number) : anch::val::detail::lessThan(number, value);
    if(invalid) {
      message = std::format("Value {} is {} {}", number, (exclusive ? "lower than or equal to exclusiveMinimum" : "lower than minimum"), value);
      return false;
    }
    return true;
  }

  template<anch::val::Number N>
  template<anch::val::Number V>
  bool
  Maximum<N>::check(const V& number, std::string& message) const {
    bool invalid = exclusive ? !anch::val::detail::lessThan(number, value) : anch::val::detail::lessThan(value, number);
    if(invalid) {
      message = std::format("Value {} is {} {}", number, (exclusive ? "greater than or equal to exclusiveMaximum" : "greater than maximum"), value);
      return false;
    }
    return true;
  }

  template<anch::val::Number N>
  template<anch::val::Number V>
  bool
  MultipleOf<N>::check(const V& number, std::string& message) const {
    bool valid;
    if constexpr (std::integral<V> && std::integral<N>) {
      uintmax_t magnitude;
      if constexpr (std::is_signed_v<V>) {
	magnitude = (number < 0) ? uintmax_t{0} - static_cast<uintmax_t>(number) : static_cast<uintmax_t>(number);
      } else {
	magnitude = static_cast<uintmax_t>(number);
      }
      valid = (magnitude % static_cast<uintmax_t>(value)) == 0;
    } else {
      long double quotient = static_cast<long double>(number) / static_cast<long double>(value);
      valid = std::isfinite(quotient)
	&& std::fabs(quotient - std::round(quotient)) <= 64.0L * std::numeric_limits<double>::epsilon() * std::max(1.0L, std::fabs(quotient));
    }
    if(!valid) {
      message = std::format("Value {} is not a multiple of {}", number, value);
    }
    return valid;
  }

  // Constraints factories +

  constexpr anch::val::TotalDigits
  totalDigits(std::size_t digits) {
    return anch::val::TotalDigits{digits};
  }

  constexpr anch::val::FractionDigits
  fractionDigits(std::size_t digits) {
    return anch::val::FractionDigits{digits};
  }

  template<anch::val::Number N>
  constexpr anch::val::Minimum<N>
  minimum(N value, bool exclusive) {
    return anch::val::Minimum<N>{value, exclusive};
  }

  template<anch::val::Number N>
  constexpr anch::val::Minimum<N>
  exclusiveMinimum(N value) {
    return anch::val::Minimum<N>{value, true};
  }

  template<anch::val::Number N>
  constexpr anch::val::Maximum<N>
  maximum(N value, bool exclusive) {
    return anch::val::Maximum<N>{value, exclusive};
  }

  template<anch::val::Number N>
  constexpr anch::val::Maximum<N>
  exclusiveMaximum(N value) {
    return anch::val::Maximum<N>{value, true};
  }

  template<anch::val::Number N>
  anch::val::MultipleOf<N>
  multipleOf(N value) {
    if(!(value > N{0})) {
      throw std::invalid_argument("multipleOf divisor has to be strictly positive");
    }
    return anch::val::MultipleOf<N>{value};
  }

  // Constraints factories -

}  // anch::val
