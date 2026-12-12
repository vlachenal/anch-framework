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

#include <chrono>
#include <cstdint>
#include <string_view>

/*!
 * \brief Conventions shared by the messaging drivers: headers (or fields) of the AnCH properties of the messages
 *
 * Drivers whose protocol has no native property for a message attribute write it in a header named here: a message
 * sent by a driver is read the same way by the other drivers of the same protocol. Headers which start with
 * \ref anch::msg::driver::RESERVED_PREFIX "RESERVED_PREFIX" are not message properties.
 *
 * \since 0.4
 */
namespace anch::msg::driver {

  /*! Header: content type */
  inline constexpr std::string_view CONTENT_TYPE_HEADER = "content-type";

  /*! Header: message identifier */
  inline constexpr std::string_view ID_HEADER = "x-anch-id";

  /*! Header: sending instant in nanoseconds since epoch */
  inline constexpr std::string_view TIMESTAMP_HEADER = "x-anch-timestamp";

  /*! Header: correlation identifier */
  inline constexpr std::string_view CORRELATION_HEADER = "x-anch-correlation-id";

  /*! Header: reply destination description (\c queue:name or \c topic:name ) */
  inline constexpr std::string_view REPLY_TO_HEADER = "x-anch-reply-to";

  /*! Header: ordering key */
  inline constexpr std::string_view GROUP_KEY_HEADER = "x-anch-group-key";

  /*! Header: expiration instant in milliseconds since epoch */
  inline constexpr std::string_view EXPIRATION_HEADER = "x-anch-expiration";

  /*! Header: number of deliveries of a message published again after a reject */
  inline constexpr std::string_view DELIVERIES_HEADER = "x-anch-deliveries";

  /*! Prefix of the AnCH headers, which are not message properties */
  inline constexpr std::string_view RESERVED_PREFIX = "x-anch-";

  /*!
   * Nanoseconds since epoch ( \ref anch::msg::driver::TIMESTAMP_HEADER "TIMESTAMP_HEADER" )
   *
   * \param time the instant
   *
   * \return the nanoseconds since epoch
   */
  inline int64_t
  nanos(std::chrono::system_clock::time_point time) {
    return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count());
  }

  /*!
   * Milliseconds since epoch (expiration instants)
   *
   * \param time the instant
   *
   * \return the milliseconds since epoch
   */
  inline int64_t
  millis(std::chrono::system_clock::time_point time) {
    return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count());
  }

}  // anch::msg::driver
