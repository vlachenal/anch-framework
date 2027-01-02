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

#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace anch::log::detail {

  /*!
   * Parse a size: number with optional unit ( \c K , \c M , \c G or \c T , powers of 1024)
   *
   * \param name the name of the option, for the error message
   * \param value the value to parse
   *
   * \return the size in bytes
   *
   * \throw std::invalid_argument invalid size
   */
  inline std::uint64_t
  parseSize(std::string_view name, const std::string& value) {
    const auto invalid = [name, &value](std::string_view reason) {
      return std::invalid_argument(std::string(reason).append(name).append(": ").append(value));
    };
    std::uint64_t num = 0;
    const char* end = value.data() + value.size();
    auto [ptr, ec] = std::from_chars(value.data(), end, num);
    if(ec != std::errc() || (end - ptr) > 1) {
      throw invalid("Invalid ");
    }
    std::uint64_t factor = 1;
    if(ptr != end) {
      constexpr std::string_view UNITS = "KMGT";
      const std::size_t unit = UNITS.find(*ptr);
      if(unit == std::string_view::npos) {
	throw invalid("Invalid unit of ");
      }
      factor <<= 10 * (unit + 1);
    }
    if(num > std::numeric_limits<std::uint64_t>::max() / factor) {
      throw invalid("Too big ");
    }
    return num * factor;
  }

}  // anch::log::detail
