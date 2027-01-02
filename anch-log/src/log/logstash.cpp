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
#include "log/detail/logstash.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <string_view>

#include "log/mdc.hpp"

#include "date/rfc3339.hpp"
#include "json/writeString.hpp"

using anch::log::Level;

namespace {

  /*! Names which the entries of the map diagnostic context can not have: one value by field */
  constexpr std::array<std::string_view, 7> STANDARD_FIELDS = {
    "@timestamp", "@version", "level", "level_value", "logger_name", "thread_name", "message"
  };

  /*!
   * Fields of a level ( \c level and \c level_value )
   *
   * \param level the level
   *
   * \return the JSON fields
   */
  constexpr std::string_view
  levelFields(Level level) noexcept {
    switch(level) {
    case Level::TRACE:
      return R"("level":"TRACE","level_value":5000)";
    case Level::DEBUG:
      return R"("level":"DEBUG","level_value":10000)";
    case Level::INFO:
      return R"("level":"INFO","level_value":20000)";
    case Level::WARN:
      return R"("level":"WARN","level_value":30000)";
    case Level::ERROR:
      return R"("level":"ERROR","level_value":40000)";
    case Level::FATAL:
      break;
    }
    return R"("level":"FATAL","level_value":50000)";
  }

  /*!
   * Append the current UTC time, always with milliseconds
   *
   * \param line the string to append the time to
   */
  void
  appendNow(std::string& line) {
    namespace rfc3339 = anch::date::rfc3339;
    const auto now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    std::array<char, rfc3339::DATE_TIME_MAX_SIZE> buffer;
    const std::size_t size = rfc3339::formatDateTime(anch::date::DateTime(now), buffer.data());
    const std::string_view text(buffer.data(), size - 1); // without 'Z'
    line += text;
    if(text.find('.') == std::string_view::npos) { // the fraction is not written when it is null
      line += ".000";
    }
    line += 'Z';
  }

}

void
anch::log::detail::appendLogstash(const anch::log::Record& record, std::string& line) {
  line += R"({"@timestamp":")";
  appendNow(line);
  line += R"(","@version":"1",)";
  line += levelFields(record.level);
  line += R"(,"logger_name":)";
  anch::json::writeString(line, record.logger);
  const auto& mdc = anch::log::MDC.get();
  if(const auto thread = mdc.find(anch::log::MDC_THREAD_ID) ; thread != mdc.end()) {
    line += R"(,"thread_name":)";
    anch::json::writeString(line, thread->second);
  }
  line += R"(,"message":)";
  anch::json::writeString(line, record.message);
  for(const auto& [key, value] : mdc) {
    if(key == anch::log::MDC_THREAD_ID || std::ranges::find(STANDARD_FIELDS, key) != STANDARD_FIELDS.end()) {
      continue;
    }
    line += ',';
    anch::json::writeString(line, key);
    line += ':';
    anch::json::writeString(line, value);
  }
  line += '}';
}
