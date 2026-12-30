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

// Internal helpers of anch-date formatters: numbers written without std::format (its format string is parsed
// on each call, which made it the main cost of date formatting)

#include <cstddef>
#include <cstdint>

namespace anch::date::detail {

  /*!
   * Write a number on \c count digits, with leading zeros (the loop is unrolled when \c count is a constant)
   *
   * \param output the output (at least \c count characters)
   * \param value the number (lower than 10^count)
   * \param count the number of digits
   *
   * \return the position after the digits
   */
  inline char*
  writeDigits(char* output, std::uint32_t value, std::size_t count) noexcept {
    for(std::size_t i = count ; i > 0 ; --i) {
      output[i - 1] = static_cast<char>('0' + value % 10);
      value /= 10;
    }
    return output + count;
  }

  /*!
   * Write a fraction of second with 3, 6 or 9 digits (the shortest exact one), nothing when it is 0
   *
   * \param output the output (at least 10 characters)
   * \param nanoseconds the fraction of second in nanoseconds (lower than 10^9)
   *
   * \return the position after the fraction
   */
  inline char*
  writeFraction(char* output, std::uint32_t nanoseconds) noexcept {
    if(nanoseconds == 0) {
      return output;
    }
    *output++ = '.';
    if(nanoseconds % 1'000'000 == 0) {
      return writeDigits(output, nanoseconds / 1'000'000, 3);
    }
    if(nanoseconds % 1'000 == 0) {
      return writeDigits(output, nanoseconds / 1'000, 6);
    }
    return writeDigits(output, nanoseconds, 9);
  }

  /*!
   * Write an offset from UTC as <tt>+hh:mm</tt> or <tt>-hh:mm</tt>
   *
   * \param output the output (at least 6 characters)
   * \param minutes the offset in minutes (from -23:59 to +23:59)
   *
   * \return the position after the offset
   */
  inline char*
  writeOffset(char* output, std::int64_t minutes) noexcept {
    *output++ = minutes < 0 ? '-' : '+';
    const std::uint32_t abs = static_cast<std::uint32_t>(minutes < 0 ? -minutes : minutes);
    output = writeDigits(output, abs / 60, 2);
    *output++ = ':';
    return writeDigits(output, abs % 60, 2);
  }

}
