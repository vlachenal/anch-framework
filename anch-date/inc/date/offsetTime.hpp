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

#include "anch-date-export.hpp"

#include <chrono>
#include <compare>
#include <ostream>
#include <string>
#include <string_view>

#include "date/date.hpp"
#include "date/time.hpp"

namespace anch::date {

  /*!
   * \brief Time of day with an offset from UTC (RFC 3339 \c full-time , \c time format of JSON schema and OpenAPI)
   *
   * A time of day ( \ref Time ) and a fixed offset from UTC, from -23:59 to +23:59 (minutes: RFC 3339 offsets have no
   * seconds). Named time zones are not kept: a time of day without day has no offset in a time zone with daylight
   * saving time.\n
   * Equality compares the time and the offset ( \c 12:00+01:00 is not \c 11:00Z , see \ref isSameInstant ) ; order
   * compares the UTC times on the same day ( \c 23:00-02:00 is after \c 00:30Z ), then the local times.\n
   * A day and an offset time give a point in time without time zone ( \ref Date::at ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_DATE_EXPORT OffsetTime {

    // Attributes +
  private:
    /*! Time of day (local time of the offset) */
    anch::date::Time _time;

    /*! Offset from UTC */
    std::chrono::minutes _offset;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref OffsetTime default constructor: midnight UTC ( \c 00:00:00Z )
     */
    constexpr OffsetTime() noexcept;

    /*!
     * \ref OffsetTime constructor
     *
     * \param time the time of day (local time of the offset)
     * \param offset the offset from UTC (from -23:59 to +23:59)
     *
     * \throw std::invalid_argument offset out of range
     */
    OffsetTime(const anch::date::Time& time, std::chrono::minutes offset);
    // Constructors -

    // Methods +
  public:
    /*!
     * Current time of day with the offset of a time zone
     *
     * \param zone the time zone (default local time ; historic offsets with seconds are truncated to the minute)
     *
     * \return the current time
     */
    static OffsetTime now(anch::date::Zone zone = anch::date::Zone::LOCAL);

    /*!
     * Parse RFC 3339 \c full-time ( \c HH:MM:SS[.fraction](Z|+HH:MM|-HH:MM) , see \c rfc3339::parseFullTime )
     *
     * \param text the text to parse
     *
     * \return the time
     *
     * \throw std::invalid_argument invalid format, impossible time or leap second
     */
    static OffsetTime parse(std::string_view text);

    /*!
     * Format RFC 3339 \c full-time ( \c Z for UTC, fraction of 0, 3, 6 or 9 digits)
     *
     * \return the formatted time
     */
    std::string format() const;

    /*!
     * Time of day getter
     *
     * \return the time of day (local time of the offset)
     */
    constexpr const anch::date::Time& time() const noexcept;

    /*!
     * Offset getter
     *
     * \return the offset from UTC
     */
    constexpr std::chrono::minutes offset() const noexcept;

    /*!
     * UTC time of day
     *
     * \return the time of day in UTC (modulo midnight: \c 00:30+01:00 is \c 23:30 UTC)
     */
    anch::date::Time utc() const noexcept;

    /*!
     * Same instant with another offset
     *
     * \param offset the offset from UTC (from -23:59 to +23:59)
     *
     * \return the time with this offset (modulo midnight)
     *
     * \throw std::invalid_argument offset out of range
     */
    OffsetTime withOffset(std::chrono::minutes offset) const;

    /*!
     * Check if times are the same instant (same UTC time on the same day, offsets can be different)
     *
     * \param other the other time
     *
     * \return \c true when \c 12:00+01:00 and \c 11:00Z for example
     */
    constexpr bool isSameInstant(const OffsetTime& other) const noexcept;
    // Methods -

  private:
    /*!
     * UTC time on the same day (not modulo midnight)
     *
     * \return the duration since midnight of the local day, in UTC (can be negative or longer than a day)
     */
    constexpr std::chrono::nanoseconds instant() const noexcept;

    // Operators +
  public:
    /*!
     * Compare UTC times on the same day, then local times
     *
     * \param other the other time
     *
     * \return the comparison
     */
    constexpr std::strong_ordering operator<=>(const OffsetTime& other) const noexcept;

    /*!
     * Same time and same offset
     *
     * \param other the other time
     *
     * \return \c true when time and offset are equal
     */
    constexpr bool operator==(const OffsetTime& other) const noexcept;
    // Operators -

  };

  /*!
   * Write RFC 3339 \c full-time
   *
   * \param out the output stream
   * \param time the time
   *
   * \return the output stream
   *
   * \since 0.3
   */
  ANCH_DATE_EXPORT std::ostream& operator<<(std::ostream& out, const anch::date::OffsetTime& time);

}  // anch::date

#include "date/impl/offsetTime.hpp"
