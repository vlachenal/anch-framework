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

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <stdexcept>

#include "json/numberScanner.hpp"

using anch::json::Number;


namespace {

  /*!
   * \brief Exact value of a JSON number: 0.[digits] * 10^exponent, where the first digit is not 0
   *
   * The digits are those of the text: nothing is allocated, whatever their number.
   */
  class Decimal {

    // Attributes +
  private:
    /*! Limit of the exponents, so that the lengths of the texts can be added to them */
    static constexpr int64_t MAX_EXPONENT = 1'000'000'000'000'000'000;

    /*! Negative number */
    bool _negative;

    /*! Digits before the decimal point, from the first one which is not 0 */
    std::string_view _integer;

    /*! Digits after the decimal point, from the first one which is not 0 when there is none before */
    std::string_view _fraction;

    /*! Exponent: number of digits before the decimal point when it is positive */
    int64_t _exponent;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Decimal constructor
     *
     * \param text the JSON number (valid)
     */
    explicit
    Decimal(std::string_view text) noexcept:
      _negative(text.starts_with('-')), _integer(text.substr(_negative ? 1 : 0)), _fraction(), _exponent(0) {
      const std::size_t mark = _integer.find_first_of("eE");
      if(mark != std::string_view::npos) {
	_exponent = exponent(_integer.substr(mark + 1));
	_integer = _integer.substr(0, mark);
      }
      const std::size_t point = _integer.find('.');
      if(point != std::string_view::npos) {
	_fraction = _integer.substr(point + 1);
	_integer = _integer.substr(0, point);
      }
      removeZeros(_integer);
      _exponent += static_cast<int64_t>(_integer.size());
      if(_integer.empty()) {
	_exponent -= static_cast<int64_t>(removeZeros(_fraction));
      }
    }
    // Constructors -

    // Methods +
  public:
    /*! Compare two values */
    std::weak_ordering
    operator<=>(const Decimal& other) const noexcept {
      std::strong_ordering order = sign() <=> other.sign();
      if(order != 0 || size() == 0) {
	return order;
      }
      order = _exponent <=> other._exponent;
      const std::size_t count = std::max(size(), other.size());
      for(std::size_t i = 0 ; order == 0 && i < count ; ++i) {
	order = digit(i) <=> other.digit(i);
      }
      return _negative ? 0 <=> order : order;
    }

    /*! Check if every digit after the decimal point is 0 */
    bool
    isInteger() const noexcept {
      for(std::size_t i = static_cast<std::size_t>(std::max<int64_t>(_exponent, 0)) ; i < size() ; ++i) {
	if(digit(i) != '0') {
	  return false;
	}
      }
      return true;
    }

    /*! Write an integer, or nothing when it has more digits than the maximum */
    std::string
    integer(int64_t maxDigits) const {
      if(size() == 0) {
	return "0";
      }
      std::string text;
      if(_exponent <= maxDigits) {
	text = _negative ? "-" : "";
	for(std::size_t i = 0 ; i < static_cast<std::size_t>(_exponent) ; ++i) {
	  text += digit(i);
	}
      }
      return text;
    }

  private:
    /*! Read an exponent */
    static int64_t
    exponent(std::string_view text) noexcept {
      if(text.starts_with('+')) {
	text.remove_prefix(1);
      }
      int64_t value = 0;
      if(std::from_chars(text.data(), text.data() + text.size(), value).ec == std::errc::result_out_of_range) {
	value = text.starts_with('-') ? -MAX_EXPONENT : MAX_EXPONENT;
      }
      return std::clamp(value, -MAX_EXPONENT, MAX_EXPONENT);
    }

    /*! Remove the first zeros, and return their number */
    static std::size_t
    removeZeros(std::string_view& digits) noexcept {
      const std::size_t count = std::min(digits.find_first_not_of('0'), digits.size());
      digits.remove_prefix(count);
      return count;
    }

    /*! Number of digits: 0 for the value 0 */
    std::size_t
    size() const noexcept {
      return _integer.size() + _fraction.size();
    }

    /*! Digit, 0 after the last one */
    char
    digit(std::size_t i) const noexcept {
      if(i < _integer.size()) {
	return _integer[i];
      }
      i -= _integer.size();
      return (i < _fraction.size()) ? _fraction[i] : '0';
    }

    /*! Sign: -1, 0 or 1 */
    int
    sign() const noexcept {
      if(size() == 0) {
	return 0;
      }
      return _negative ? -1 : 1;
    }
    // Methods -

  };

}

// Constructors +
Number::Number(): _text("0") {
  // Nothing to do
}

Number::Number(std::string_view text): _text(text) {
  if(!anch::json::isJsonNumber(text)) {
    throw std::invalid_argument("Invalid JSON number");
  }
}
// Constructors -

// Accessors +
bool
Number::isInteger() const noexcept {
  return Decimal(_text).isInteger();
}
// Accessors -

// Methods +
std::weak_ordering
Number::operator<=>(const Number& other) const noexcept {
  return Decimal(_text) <=> Decimal(other._text);
}

bool
Number::operator==(const Number& other) const noexcept {
  return _text == other._text || (*this <=> other) == 0;
}

std::string
Number::integer() const {
  constexpr int64_t MAX_DIGITS = 40; // more than any integer type
  const Decimal value(_text);
  return value.isInteger() ? value.integer(MAX_DIGITS) : std::string();
}
// Methods -
