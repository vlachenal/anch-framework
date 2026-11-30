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

namespace anch::date {

  constexpr
  OffsetTime::OffsetTime() noexcept: _time(), _offset(0) {
    // Nothing to do
  }

  constexpr const anch::date::Time&
  OffsetTime::time() const noexcept {
    return _time;
  }

  constexpr std::chrono::minutes
  OffsetTime::offset() const noexcept {
    return _offset;
  }

  constexpr std::chrono::nanoseconds
  OffsetTime::instant() const noexcept {
    return static_cast<std::chrono::nanoseconds>(_time) - _offset;
  }

  constexpr bool
  OffsetTime::isSameInstant(const OffsetTime& other) const noexcept {
    return instant() == other.instant();
  }

  constexpr std::strong_ordering
  OffsetTime::operator<=>(const OffsetTime& other) const noexcept {
    if(auto cmp = instant() <=> other.instant() ; cmp != 0) {
      return cmp;
    }
    return _time <=> other._time;
  }

  constexpr bool
  OffsetTime::operator==(const OffsetTime& other) const noexcept {
    return _time == other._time && _offset == other._offset;
  }

}  // anch::date
