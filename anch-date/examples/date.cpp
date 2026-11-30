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
#include <chrono>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <string>

#include "date/dateTime.hpp"

//! [formatter]
#include "date/dateFormatter.hpp"

void
formatterExample() {
  anch::date::DateFormatter formatter("%Y-%m-%d %H:%M:%S.%s");
  std::string str;
  formatter.format(anch::date::DateTime::now(), str);
  anch::date::DateTime date = formatter.parse("2012-10-23 10:02:59.998");
  std::time_t time = static_cast<std::time_t>(date);
  std::cout << str << " " << time << std::endl;
}
//! [formatter]

//! [rfc3339]
#include "date/rfc3339.hpp"

bool
rfc3339Example() {
  anch::date::DateTime date = anch::date::rfc3339::parseDateTime("2025-07-01T12:00:00.5+02:00");
  std::string utc = anch::date::rfc3339::formatDateTime(date);                                  // 2025-07-01T10:00:00.500Z
  std::string local = anch::date::rfc3339::formatDateTime(date, anch::date::rfc3339::Offset::LOCAL);
  anch::date::Date day = anch::date::rfc3339::parseDate("2024-02-29");
  std::cout << local << " " << day.year() << std::endl;
  return utc == "2025-07-01T10:00:00.500Z";
}
//! [rfc3339]

//! [date]
#include "date/date.hpp"

bool
dateExample() {
  anch::date::Date birth(2024, 2, 29);                                  // impossible dates are refused
  anch::date::Date today = anch::date::Date::today();                    // local day
  anch::date::Date end = birth.plusMonths(1).plusDays(-1);               // 2024-03-28
  bool past = birth < today;                                             // dates are ordered
  int64_t days = birth.daysUntil(anch::date::Date::parse("2025-02-28")); // 365
  anch::date::DateTime midnight = birth.startOfDay(anch::date::Zone::UTC);
  std::cout << end << " " << past << " " << days << std::endl;           // 2024-03-28 1 365
  return end.format() == "2024-03-28" && days == 365 && midnight.date(anch::date::Zone::UTC) == birth;
}
//! [date]

//! [time]
#include "date/time.hpp"

bool
timeExample() {
  using namespace std::chrono_literals;
  anch::date::Time opening(9, 30);                                        // impossible times are refused
  anch::date::Time closing = opening.plus(9h);                            // 18:30:00 (wraps around midnight)
  bool open = opening <= anch::date::Time::now() && anch::date::Time::now() < closing;
  anch::date::DateTime meeting = anch::date::Date(2025, 7, 1).at(anch::date::Time::parse("14:00:00"), anch::date::Zone::UTC);
  std::cout << closing << " " << open << std::endl;                       // 18:30:00 ...
  return closing.format() == "18:30:00" && meeting.time(anch::date::Zone::UTC) == anch::date::Time(14, 0);
}
//! [time]

//! [offset-time]
#include "date/offsetTime.hpp"

bool
offsetTimeExample() {
  using namespace std::chrono_literals;
  anch::date::OffsetTime call = anch::date::OffsetTime::parse("14:00:00+02:00"); // RFC 3339 full-time
  anch::date::OffsetTime utc = call.withOffset(0min);                             // 12:00:00Z
  bool same = call.isSameInstant(utc) && call != utc;                             // same instant, other offset
  anch::date::DateTime point = anch::date::Date(2025, 7, 1).at(call);             // no time zone needed
  std::cout << utc << " " << same << std::endl;                                   // 12:00:00Z 1
  return utc.format() == "12:00:00Z" && same && point.offsetTime(anch::date::Zone::UTC) == utc;
}
//! [offset-time]

int
main() {
  formatterExample();
  return (rfc3339Example() && dateExample() && timeExample() && offsetTimeExample()) ? 0 : 1;
}
