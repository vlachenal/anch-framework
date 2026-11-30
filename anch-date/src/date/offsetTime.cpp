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
#include "date/offsetTime.hpp"

#include <format>
#include <stdexcept>

#include "date/dateTime.hpp"
#include "date/rfc3339.hpp"

using anch::date::OffsetTime;
using anch::date::Time;
using anch::date::Zone;

namespace {

  /*!
   * Check offset range
   *
   * \param offset the offset
   *
   * \throw std::invalid_argument offset out of range
   */
  void
  checkOffset(std::chrono::minutes offset) {
    if(offset.count() < -(23 * 60 + 59) || offset.count() > 23 * 60 + 59) {
      throw std::invalid_argument(std::format("Invalid offset {} minutes (offsets are from -23:59 to +23:59)", offset.count()));
    }
  }

}

// Constructors +
OffsetTime::OffsetTime(const Time& time, std::chrono::minutes offset): _time(time), _offset(offset) {
  checkOffset(offset);
}
// Constructors -

// Methods +
OffsetTime
OffsetTime::now(Zone zone) {
  return anch::date::DateTime::now().offsetTime(zone);
}

OffsetTime
OffsetTime::parse(std::string_view text) {
  return anch::date::rfc3339::parseFullTime(text);
}

std::string
OffsetTime::format() const {
  return anch::date::rfc3339::formatFullTime(*this);
}

Time
OffsetTime::utc() const noexcept {
  return _time.plus(-_offset);
}

OffsetTime
OffsetTime::withOffset(std::chrono::minutes offset) const {
  checkOffset(offset);
  return OffsetTime(_time.plus(offset - _offset), offset);
}
// Methods -

std::ostream&
anch::date::operator<<(std::ostream& out, const OffsetTime& time) {
  char buffer[anch::date::rfc3339::FULL_TIME_MAX_SIZE];
  return out.write(buffer, static_cast<std::streamsize>(anch::date::rfc3339::formatFullTime(time, buffer)));
}
