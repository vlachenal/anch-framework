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

#include <format>
#include <utility>


namespace anch::val {

  template<anch::val::StringLike V>
  bool
  MinLength::check(const V& str, std::string& message) const {
    std::size_t length = anch::val::detail::codePoints(std::string_view(str));
    if(length < value) {
      message = std::format("Length {} is lower than minLength {}", length, value);
      return false;
    }
    return true;
  }

  template<anch::val::StringLike V>
  bool
  MaxLength::check(const V& str, std::string& message) const {
    std::string_view view(str);
    if(view.size() <= value) { // fast path: there is at least one byte per code point
      return true;
    }
    std::size_t length = anch::val::detail::codePoints(view);
    if(length > value) {
      message = std::format("Length {} is greater than maxLength {}", length, value);
      return false;
    }
    return true;
  }
  template<anch::val::StringLike V>
  bool
  Length::check(const V& str, std::string& message) const {
    const std::size_t length = anch::val::detail::codePoints(std::string_view(str));
    if(length != value) {
      message = std::format("Length {} is not length {}", length, value);
      return false;
    }
    return true;
  }

  template<anch::val::Collection V>
  bool
  Length::check(const V& items, std::string& message) const {
    const std::size_t size = static_cast<std::size_t>(std::ranges::size(items));
    if(size != value) {
      message = std::format("Item count {} is not length {}", size, value);
      return false;
    }
    return true;
  }

  template<anch::val::StringLike V>
  bool
  Pattern::check(const V& str, std::string& message) const {
    if(std::invoke(*matcher, std::string_view(str))) {
      return true;
    }
    message = "Value does not match pattern " + source;
    return false;
  }

  template<anch::val::StringLike V>
  bool
  Format::check(const V& str, std::string& message) const {
    if(anch::val::checkFormat(name, std::string_view(str)).value_or(true)) {
      return true;
    }
    message = "Value is not a valid " + name + " (format)";
    return false;
  }

  // Constraints factories +

  constexpr anch::val::MinLength
  minLength(std::size_t length) {
    return anch::val::MinLength{length};
  }

  constexpr anch::val::MaxLength
  maxLength(std::size_t length) {
    return anch::val::MaxLength{length};
  }

  constexpr anch::val::Length
  length(std::size_t length) {
    return anch::val::Length{length};
  }

  inline
  anch::val::Format
  format(std::string name) {
    return anch::val::Format{std::move(name)};
  }

  // Constraints factories -

}  // anch::val
