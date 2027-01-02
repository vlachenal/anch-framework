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

#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "libpq-fe.h"

#include "sql/value.hpp"
#include "date/rfc3339.hpp"

/*!
 * PostgreSQL binary format of the values (driver private header): parameters are encoded according to the types
 * expected by the server, columns are decoded according to their types.
 *
 * \author Vincent Lachenal
 *
 * \since 0.4
 */
namespace anch::sql::postgresql {

  // Types identifiers (pg_type.dat) +
  /*! \c bool */
  constexpr Oid BOOL_OID = 16;
  /*! \c bytea */
  constexpr Oid BYTEA_OID = 17;
  /*! \c name */
  constexpr Oid NAME_OID = 19;
  /*! \c int8 */
  constexpr Oid INT8_OID = 20;
  /*! \c int2 */
  constexpr Oid INT2_OID = 21;
  /*! \c int4 */
  constexpr Oid INT4_OID = 23;
  /*! \c text */
  constexpr Oid TEXT_OID = 25;
  /*! \c oid */
  constexpr Oid OID_OID = 26;
  /*! \c json */
  constexpr Oid JSON_OID = 114;
  /*! \c float4 */
  constexpr Oid FLOAT4_OID = 700;
  /*! \c float8 */
  constexpr Oid FLOAT8_OID = 701;
  /*! \c unknown */
  constexpr Oid UNKNOWN_OID = 705;
  /*! \c bpchar */
  constexpr Oid BPCHAR_OID = 1042;
  /*! \c varchar */
  constexpr Oid VARCHAR_OID = 1043;
  /*! \c date */
  constexpr Oid DATE_OID = 1082;
  /*! \c time */
  constexpr Oid TIME_OID = 1083;
  /*! \c timestamp */
  constexpr Oid TIMESTAMP_OID = 1114;
  /*! \c timestamptz */
  constexpr Oid TIMESTAMPTZ_OID = 1184;
  /*! \c timetz */
  constexpr Oid TIMETZ_OID = 1266;
  /*! \c uuid */
  constexpr Oid UUID_OID = 2950;
  // Types identifiers (pg_type.dat) -

  /*! Days from 1970-01-01 (Unix epoch) to 2000-01-01 (PostgreSQL epoch) */
  constexpr int64_t EPOCH_DAYS = 10957;

  /*! Microseconds in a day */
  constexpr int64_t DAY_MICROSECONDS = 86400000000;

  /*!
   * Check if columns of a type can be read in binary format
   *
   * \param type the type identifier
   *
   * \return \c true if the type is decoded by \ref decode
   */
  inline bool
  isDecodable(Oid type) noexcept {
    switch(type) {
    case BOOL_OID: case BYTEA_OID: case NAME_OID: case INT8_OID: case INT2_OID: case INT4_OID: case TEXT_OID: case OID_OID:
    case JSON_OID: case FLOAT4_OID: case FLOAT8_OID: case UNKNOWN_OID: case BPCHAR_OID: case VARCHAR_OID: case DATE_OID:
    case TIME_OID: case TIMESTAMP_OID: case TIMESTAMPTZ_OID: case TIMETZ_OID: case UUID_OID:
      return true;
    default:
      return false;
    }
  }

  /*!
   * Check if values of a type are texts, with the same bytes in text and binary formats
   *
   * \param type the type identifier
   *
   * \return \c true for \c text , \c varchar , \c bpchar , \c name , \c json and \c unknown
   */
  inline bool
  isText(Oid type) noexcept {
    switch(type) {
    case TEXT_OID: case VARCHAR_OID: case BPCHAR_OID: case NAME_OID: case JSON_OID: case UNKNOWN_OID:
      return true;
    default:
      return false;
    }
  }

  /*! Size of a UUID text ( \c xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx ) */
  constexpr std::size_t UUID_TEXT_SIZE = 36;

  /*!
   * Write the text of a UUID in binary format (16 bytes): lowercase hexadecimal digits, as PostgreSQL and
   * \c anch::UUID::toString
   *
   * \param data the 16 bytes
   * \param out the output ( \ref UUID_TEXT_SIZE characters)
   */
  inline void
  formatUuid(const char* data, char* out) noexcept {
    static constexpr char HEX[] = "0123456789abcdef";
    for(std::size_t i = 0 ; i < 16 ; ++i) {
      if(i == 4 || i == 6 || i == 8 || i == 10) {
	*out++ = '-';
      }
      *out++ = HEX[static_cast<uint8_t>(data[i]) >> 4];
      *out++ = HEX[static_cast<uint8_t>(data[i]) & 0xF];
    }
  }

  /*!
   * Append an unsigned integer in network byte order (big-endian)
   *
   * \param out the output
   * \param value the value
   * \param size the number of bytes
   */
  inline void
  putBigEndian(std::string& out, uint64_t value, std::size_t size) {
    for(std::size_t i = size ; i > 0 ; --i) {
      out.push_back(static_cast<char>((value >> ((i - 1) * 8)) & 0xFF));
    }
  }

  /*!
   * Read an unsigned integer in network byte order (big-endian)
   *
   * \param data the data
   * \param size the number of bytes
   *
   * \return the value
   */
  inline uint64_t
  getBigEndian(const char* data, std::size_t size) noexcept {
    uint64_t value = 0;
    for(std::size_t i = 0 ; i < size ; ++i) {
      value = (value << 8) | static_cast<uint8_t>(data[i]);
    }
    return value;
  }

  /*!
   * Read a signed integer in network byte order
   *
   * \tparam I the integer type
   *
   * \param data the data
   *
   * \return the value
   */
  template<typename I>
  I
  getInteger(const char* data) noexcept {
    using U = std::make_unsigned_t<I>;
    return std::bit_cast<I>(static_cast<U>(getBigEndian(data, sizeof(I))));
  }

  /*!
   * Microseconds since PostgreSQL epoch (2000-01-01T00:00:00Z) of a point in time
   *
   * \param date the point in time
   *
   * \return the microseconds (truncated)
   */
  inline int64_t
  toPostgresMicroseconds(const anch::date::DateTime& date) {
    using namespace std::chrono;
    const sys_time<microseconds> micro = floor<microseconds>(static_cast<system_clock::time_point>(date));
    return (micro - sys_days(days(EPOCH_DAYS))).count();
  }

  /*!
   * Encode a parameter in binary format for the type expected by the server
   *
   * \param value the value (not \c NULL )
   * \param type the expected type identifier
   * \param out the binary value (replaced: its buffer is reused)
   *
   * \return \c false when the value is sent as text (strings, other types, numbers out of the range of the expected
   *         type: the server reports the error)
   */
  inline bool
  encode(const anch::sql::Value& value, Oid type, std::string& out) {
    out.clear();
    return std::visit([type, &out](const auto& val) -> bool {
      using T = std::decay_t<decltype(val)>;
      if constexpr(std::is_same_v<T, bool>) {
	if(type == BOOL_OID) {
	  out.push_back(val ? '\1' : '\0');
	  return true;
	}
      } else if constexpr(std::is_same_v<T, int64_t> || std::is_same_v<T, uint64_t>) {
	if constexpr(std::is_same_v<T, uint64_t>) {
	  if(val > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
	    return false;
	  }
	}
	const int64_t number = static_cast<int64_t>(val);
	switch(type) {
	case INT2_OID:
	  if(std::in_range<int16_t>(number)) {
	    putBigEndian(out, std::bit_cast<uint16_t>(static_cast<int16_t>(number)), 2);
	    return true;
	  }
	  break;
	case INT4_OID:
	  if(std::in_range<int32_t>(number)) {
	    putBigEndian(out, std::bit_cast<uint32_t>(static_cast<int32_t>(number)), 4);
	    return true;
	  }
	  break;
	case INT8_OID:
	  putBigEndian(out, std::bit_cast<uint64_t>(number), 8);
	  return true;
	default:
	  break;
	}
      } else if constexpr(std::is_same_v<T, double>) {
	if(type == FLOAT8_OID) {
	  putBigEndian(out, std::bit_cast<uint64_t>(val), 8);
	  return true;
	}
	if(type == FLOAT4_OID) {
	  const float number = static_cast<float>(val);
	  if(std::isinf(number) && !std::isinf(val)) {
	    return false;
	  }
	  putBigEndian(out, std::bit_cast<uint32_t>(number), 4);
	  return true;
	}
      } else if constexpr(std::is_same_v<T, anch::sql::Bytes>) {
	out.assign(reinterpret_cast<const char*>(val.data()), val.size()); // bytea (raw bytes otherwise)
	return true;
      } else if constexpr(std::is_same_v<T, anch::date::Date>) {
	if(type == DATE_OID) {
	  const int64_t days = static_cast<std::chrono::sys_days>(val).time_since_epoch().count() - EPOCH_DAYS;
	  if(std::in_range<int32_t>(days)) {
	    putBigEndian(out, std::bit_cast<uint32_t>(static_cast<int32_t>(days)), 4);
	    return true;
	  }
	}
      } else if constexpr(std::is_same_v<T, anch::date::Time>) {
	if(type == TIME_OID) {
	  const int64_t micro = std::chrono::duration_cast<std::chrono::microseconds>(static_cast<std::chrono::nanoseconds>(val)).count();
	  putBigEndian(out, std::bit_cast<uint64_t>(micro), 8);
	  return true;
	}
      } else if constexpr(std::is_same_v<T, anch::date::OffsetTime>) {
	if(type == TIMETZ_OID) { // local time and zone in seconds west of UTC
	  const int64_t micro = std::chrono::duration_cast<std::chrono::microseconds>(static_cast<std::chrono::nanoseconds>(val.time())).count();
	  putBigEndian(out, std::bit_cast<uint64_t>(micro), 8);
	  putBigEndian(out, std::bit_cast<uint32_t>(static_cast<int32_t>(-val.offset().count() * 60)), 4);
	  return true;
	}
      } else if constexpr(std::is_same_v<T, anch::date::DateTime>) {
	if(type == TIMESTAMP_OID || type == TIMESTAMPTZ_OID) { // timestamp: UTC
	  putBigEndian(out, std::bit_cast<uint64_t>(toPostgresMicroseconds(val)), 8);
	  return true;
	}
#ifdef ANCH_UUID
      } else if constexpr(std::is_same_v<T, anch::UUID>) {
	if(type == UUID_OID) {
	  const std::array<uint8_t,16> bytes = val.toBytes();
	  out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
	  return true;
	}
#endif
      }
      static_cast<void>(type); // captures unused by some branches (Clang)
      static_cast<void>(out);
      return false;
    }, value);
  }

  /*!
   * Text of a day and of a time which can not be anch-date values, as written by PostgreSQL:
   * \c YYYY-MM-DD[ HH:MM:SS[.ffffff]][ BC] , with more digits for the years after 9999 (up to 5874897: out of
   * \c std::chrono::year range)
   *
   * \param day the days since Unix epoch
   * \param micro the microseconds of the day, \c std::nullopt for a date
   *
   * \return the text
   */
  inline std::string
  dayText(int64_t day, std::optional<int64_t> micro = std::nullopt) {
    using namespace std::chrono;
    // Calendar is the same every 400 years (146097 days): month and day are read in the cycle of the epoch
    constexpr int64_t CYCLE_DAYS = 146097;
    const int64_t cycle = (day >= 0 ? day : day - (CYCLE_DAYS - 1)) / CYCLE_DAYS;
    const year_month_day ymd{sys_days(days(day - cycle * CYCLE_DAYS))};
    const int64_t year = static_cast<int>(ymd.year()) + cycle * 400;
    std::string text = std::format("{:04}-{:02}-{:02}", year > 0 ? year : 1 - year, static_cast<unsigned>(ymd.month()),
				   static_cast<unsigned>(ymd.day()));
    if(micro.has_value()) {
      const int64_t secs = *micro / 1000000;
      text += std::format(" {:02}:{:02}:{:02}", secs / 3600, secs / 60 % 60, secs % 60);
      if(const int64_t fraction = *micro % 1000000 ; fraction != 0) {
	text += std::format(".{:06}", fraction);
	text.erase(text.find_last_not_of('0') + 1);
      }
    }
    if(year <= 0) { // year 0 is 1 BC
      text += " BC";
    }
    return text;
  }

  /*!
   * Point in time
   *
   * \param micro the microseconds since PostgreSQL epoch (UTC)
   *
   * \return the point in time, texts of infinite values and of years out of \c anch::date::DateTime range
   */
  inline anch::sql::Value
  toPointInTime(int64_t micro) {
    using namespace std::chrono;
    if(micro == std::numeric_limits<int64_t>::max()) {
      return std::string("infinity");
    }
    if(micro == std::numeric_limits<int64_t>::min()) {
      return std::string("-infinity");
    }
    // Bounds are compared as durations: std::chrono::year can not hold every PostgreSQL year
    constexpr microseconds MIN = sys_days(year(1678) / January / 1) - sys_days(days(EPOCH_DAYS));
    constexpr microseconds MAX = sys_days(year(2262) / January / 1) - sys_days(days(EPOCH_DAYS));
    if(micro < MIN.count() || micro >= MAX.count()) {
      const int64_t rest = micro % DAY_MICROSECONDS; // negative before the epoch: time of the previous day
      const int64_t day = EPOCH_DAYS + micro / DAY_MICROSECONDS;
      return rest < 0 ? dayText(day - 1, rest + DAY_MICROSECONDS) : dayText(day, rest);
    }
    const sys_time<microseconds> point = sys_days(days(EPOCH_DAYS)) + microseconds(micro);
    return anch::date::DateTime(time_point_cast<system_clock::duration>(point));
  }

  /*!
   * Decode a column value in binary format
   *
   * \param type the column type ( \ref isDecodable )
   * \param data the value
   * \param size the value size
   *
   * \return the value
   *
   * \throw std::invalid_argument invalid size
   */
  inline anch::sql::Value
  decode(Oid type, const char* data, std::size_t size) {
    using namespace std::chrono;
    auto expect = [size](std::size_t expected) {
      if(size != expected) {
	throw std::invalid_argument("Invalid PostgreSQL binary value size " + std::to_string(size));
      }
    };
    switch(type) {
    case BOOL_OID:
      expect(1);
      return data[0] != 0;
    case INT2_OID:
      expect(2);
      return static_cast<int64_t>(getInteger<int16_t>(data));
    case INT4_OID:
      expect(4);
      return static_cast<int64_t>(getInteger<int32_t>(data));
    case INT8_OID:
      expect(8);
      return getInteger<int64_t>(data);
    case OID_OID:
      expect(4);
      return static_cast<int64_t>(getBigEndian(data, 4));
    case FLOAT4_OID:
      expect(4);
      return static_cast<double>(std::bit_cast<float>(static_cast<uint32_t>(getBigEndian(data, 4))));
    case FLOAT8_OID:
      expect(8);
      return std::bit_cast<double>(getBigEndian(data, 8));
    case BYTEA_OID:
      {
	const std::byte* bytes = reinterpret_cast<const std::byte*>(data);
	return anch::sql::Bytes(bytes, bytes + size);
      }
    case DATE_OID:
      {
	expect(4);
	const int32_t days = getInteger<int32_t>(data);
	if(days == std::numeric_limits<int32_t>::max()) {
	  return std::string("infinity");
	}
	if(days == std::numeric_limits<int32_t>::min()) {
	  return std::string("-infinity");
	}
	const sys_days day{std::chrono::days(EPOCH_DAYS + days)};
	// Out of anch::date::Date range
	if(day < sys_days(year(0) / January / 1) || day >= sys_days(year(10000) / January / 1)) {
	  return dayText(EPOCH_DAYS + days);
	}
	return anch::date::Date(day);
      }
    case TIME_OID:
      {
	expect(8);
	const int64_t micro = getInteger<int64_t>(data);
	if(micro >= DAY_MICROSECONDS) {
	  return std::string("24:00:00");
	}
	return anch::date::Time(duration_cast<nanoseconds>(microseconds(micro)));
      }
    case TIMETZ_OID:
      {
	expect(12);
	const int64_t micro = getInteger<int64_t>(data);
	const int32_t zone = getInteger<int32_t>(data + 8); // seconds west of UTC
	if(micro >= DAY_MICROSECONDS) {
	  return std::string("24:00:00");
	}
	return anch::date::OffsetTime(anch::date::Time(duration_cast<nanoseconds>(microseconds(micro))), minutes(-zone / 60));
      }
    case TIMESTAMP_OID:
    case TIMESTAMPTZ_OID:
      expect(8);
      return toPointInTime(getInteger<int64_t>(data));
    case UUID_OID:
      {
	expect(16);
#ifdef ANCH_UUID
	std::array<uint8_t,16> bytes;
	std::memcpy(bytes.data(), data, bytes.size());
	return anch::UUID::fromBytes(bytes);
#else
	std::string text(UUID_TEXT_SIZE, '0');
	formatUuid(data, text.data());
	return text;
#endif
      }
    default: // texts (text, varchar, bpchar, name, json, unknown): same bytes as text format
      return std::string(data, size);
    }
  }

  /*!
   * Decode a column value in text format: points in time are UTC \c anch::date::DateTime (as in binary format),
   * \c bytea are \c anch::sql::Bytes , other values are texts
   *
   * \param type the column type
   * \param data the value
   * \param size the value size
   *
   * \return the value
   */
  inline anch::sql::Value
  decodeText(Oid type, const char* data, std::size_t size) {
    std::string text(data, size);
    if((type == TIMESTAMP_OID || type == TIMESTAMPTZ_OID) && size >= 19 && text[10] == ' ') {
      std::string iso = text;
      iso[10] = 'T';
      if(type == TIMESTAMP_OID) {
	iso += 'Z';
      } else if(std::size_t sign = iso.find_last_of("+-") ; sign != std::string::npos && sign > 18 && iso.size() - sign == 3) { // +HH
	iso += ":00";
      }
      try {
	return anch::date::rfc3339::parseDateTime(iso);
      } catch(const std::invalid_argument&) {
	return text; // offset with seconds, BC dates, out of range...
      }
    }
    if(type == BYTEA_OID && size >= 2 && text[0] == '\\' && text[1] == 'x') { // hex format
      auto digit = [](char c) -> int {
	return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1));
      };
      anch::sql::Bytes bytes;
      bytes.reserve((size - 2) / 2);
      for(std::size_t i = 2 ; i + 1 < size ; i += 2) {
	const int high = digit(text[i]);
	const int low = digit(text[i + 1]);
	if(high < 0 || low < 0) {
	  return text;
	}
	bytes.push_back(static_cast<std::byte>(high * 16 + low));
      }
      return bytes;
    }
    return text;
  }

}  // anch::sql::postgresql
