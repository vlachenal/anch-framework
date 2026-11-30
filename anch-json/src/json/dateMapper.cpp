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
#ifdef ANCH_DATE
#include "json/primitiveMapper.hpp"

#include <chrono>
#include <stdexcept>
#include <string>
#include <string_view>

#include "date/dateTime.hpp"
#include "date/rfc3339.hpp"

#include "json/lexer.hpp"
#include "json/mappingError.hpp"


using anch::json::PrimitiveMapper;
using anch::date::Date;


// PrimitiveMapper specialization for anch::date::DateTime (RFC 3339 date-time) +
template<>
PrimitiveMapper<anch::date::DateTime>::PrimitiveMapper():
  anch::json::GenericMapper<PrimitiveMapper<anch::date::DateTime>,anch::date::DateTime>() {
  // Nothing to do
}

template<>
PrimitiveMapper<anch::date::DateTime>::~PrimitiveMapper() {
  // Nothing to do
}

template<>
void
PrimitiveMapper<anch::date::DateTime>::serializeValue(const anch::date::DateTime& value, anch::json::WriterContext& context) const {
  char date[anch::date::rfc3339::DATE_TIME_MAX_SIZE + 2]; // '"' + date + '"' (no allocation)
  date[0] = anch::json::STRING_DELIMITER;
  std::size_t size = anch::date::rfc3339::formatDateTime(value, date + 1) + 1;
  date[size++] = anch::json::STRING_DELIMITER;
  context.write(std::string_view(date, size));
}

template<>
bool
PrimitiveMapper<anch::date::DateTime>::deserializeValue(anch::date::DateTime& value, anch::json::ReaderContext& context) const {
  std::string date;
  if(!anch::json::lexString(date, context)) {
    return false;
  }
  try {
    value = anch::date::rfc3339::parseDateTime(date);
  } catch(const std::invalid_argument& e) {
    throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, context, e.what());
  }
  return true;
}

template class anch::json::PrimitiveMapper<anch::date::DateTime>;
// PrimitiveMapper specialization for anch::date::DateTime (RFC 3339 date-time) -

// PrimitiveMapper specialization for anch::date::Date (RFC 3339 full-date) +
template<>
PrimitiveMapper<Date>::PrimitiveMapper():
  anch::json::GenericMapper<PrimitiveMapper<Date>,Date>() {
  // Nothing to do
}

template<>
PrimitiveMapper<Date>::~PrimitiveMapper() {
  // Nothing to do
}

template<>
void
PrimitiveMapper<Date>::serializeValue(const Date& value, anch::json::WriterContext& context) const {
  char date[anch::date::rfc3339::DATE_SIZE + 2]; // '"' + date + '"' (no allocation)
  date[0] = anch::json::STRING_DELIMITER;
  anch::date::rfc3339::formatDate(value, date + 1);
  date[anch::date::rfc3339::DATE_SIZE + 1] = anch::json::STRING_DELIMITER;
  context.write(std::string_view(date, sizeof(date)));
}

template<>
bool
PrimitiveMapper<Date>::deserializeValue(Date& value, anch::json::ReaderContext& context) const {
  std::string date;
  if(!anch::json::lexString(date, context)) {
    return false;
  }
  try {
    value = anch::date::rfc3339::parseDate(date);
  } catch(const std::invalid_argument& e) {
    throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, context, e.what());
  }
  return true;
}

template class anch::json::PrimitiveMapper<Date>;
// PrimitiveMapper specialization for anch::date::Date (RFC 3339 full-date) -

// PrimitiveMapper specialization for anch::date::Time (RFC 3339 partial-time) +
template<>
PrimitiveMapper<anch::date::Time>::PrimitiveMapper():
  anch::json::GenericMapper<PrimitiveMapper<anch::date::Time>,anch::date::Time>() {
  // Nothing to do
}

template<>
PrimitiveMapper<anch::date::Time>::~PrimitiveMapper() {
  // Nothing to do
}

template<>
void
PrimitiveMapper<anch::date::Time>::serializeValue(const anch::date::Time& value, anch::json::WriterContext& context) const {
  char time[anch::date::rfc3339::TIME_MAX_SIZE + 2]; // '"' + time + '"' (no allocation)
  time[0] = anch::json::STRING_DELIMITER;
  std::size_t size = anch::date::rfc3339::formatTime(value, time + 1) + 1;
  time[size++] = anch::json::STRING_DELIMITER;
  context.write(std::string_view(time, size));
}

template<>
bool
PrimitiveMapper<anch::date::Time>::deserializeValue(anch::date::Time& value, anch::json::ReaderContext& context) const {
  std::string time;
  if(!anch::json::lexString(time, context)) {
    return false;
  }
  try {
    value = anch::date::rfc3339::parseTime(time);
  } catch(const std::invalid_argument& e) {
    throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, context, e.what());
  }
  return true;
}

template class anch::json::PrimitiveMapper<anch::date::Time>;
// PrimitiveMapper specialization for anch::date::Time (RFC 3339 partial-time) -

// PrimitiveMapper specialization for anch::date::OffsetTime (RFC 3339 full-time) +
template<>
PrimitiveMapper<anch::date::OffsetTime>::PrimitiveMapper():
  anch::json::GenericMapper<PrimitiveMapper<anch::date::OffsetTime>,anch::date::OffsetTime>() {
  // Nothing to do
}

template<>
PrimitiveMapper<anch::date::OffsetTime>::~PrimitiveMapper() {
  // Nothing to do
}

template<>
void
PrimitiveMapper<anch::date::OffsetTime>::serializeValue(const anch::date::OffsetTime& value, anch::json::WriterContext& context) const {
  char time[anch::date::rfc3339::FULL_TIME_MAX_SIZE + 2]; // '"' + time + '"' (no allocation)
  time[0] = anch::json::STRING_DELIMITER;
  std::size_t size = anch::date::rfc3339::formatFullTime(value, time + 1) + 1;
  time[size++] = anch::json::STRING_DELIMITER;
  context.write(std::string_view(time, size));
}

template<>
bool
PrimitiveMapper<anch::date::OffsetTime>::deserializeValue(anch::date::OffsetTime& value, anch::json::ReaderContext& context) const {
  std::string time;
  if(!anch::json::lexString(time, context)) {
    return false;
  }
  try {
    value = anch::date::rfc3339::parseFullTime(time);
  } catch(const std::invalid_argument& e) {
    throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, context, e.what());
  }
  return true;
}

template class anch::json::PrimitiveMapper<anch::date::OffsetTime>;
// PrimitiveMapper specialization for anch::date::OffsetTime (RFC 3339 full-time) -

#endif
