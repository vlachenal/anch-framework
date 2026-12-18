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
#include "bench.hpp"

#include <sstream>
#include <string>

#include "date/date.hpp"
#include "date/dateFormatter.hpp"
#include "date/dateTime.hpp"
#include "date/rfc3339.hpp"

using anch::date::DateTime;

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-date", argc, argv);
  const DateTime now = DateTime::now();

  // Date and time fields +
  runner.run("date-time/now", []() {
    DateTime date = DateTime::now();
    anch::bench::keep(date);
  });
  runner.run("date-time/local-fields", [&now]() {
    anch::date::DateFields fields = now.fields();
    anch::bench::keep(fields);
  });
  runner.run("date-time/utc-fields", [&now]() {
    anch::date::DateFields fields = now.fields(anch::date::Zone::UTC);
    anch::bench::keep(fields);
  });
  // Date and time fields -

  // Formatter +
  const anch::date::DateFormatter formatter("%Y-%m-%d %H:%M:%S.%s");
  runner.run("formatter/format-string", [&formatter, &now]() {
    std::string res;
    formatter.format(now, res);
    anch::bench::keep(res);
  });
  std::ostringstream out;
  runner.run("formatter/format-stream", [&formatter, &now, &out]() {
    out.str("");
    formatter.format(now, out);
    anch::bench::keep(out);
  });
  const std::string text = "2026-12-18 15:42:07.123";
  runner.run("formatter/parse", [&formatter, &text]() {
    DateTime date = formatter.parse(text);
    anch::bench::keep(date);
  });
  // Formatter -

  // RFC 3339 +
  runner.run("rfc3339/format-date-time-utc", [&now]() {
    std::string res = anch::date::rfc3339::formatDateTime(now);
    anch::bench::keep(res);
  });
  runner.run("rfc3339/format-date-time-local", [&now]() {
    std::string res = anch::date::rfc3339::formatDateTime(now, anch::date::rfc3339::Offset::LOCAL);
    anch::bench::keep(res);
  });
  const std::string rfc = "2026-12-18T15:42:07.123456+01:00";
  runner.run("rfc3339/parse-date-time", [&rfc]() {
    DateTime date = anch::date::rfc3339::parseDateTime(rfc);
    anch::bench::keep(date);
  });
  const anch::date::Date day(2026, 12, 18);
  runner.run("rfc3339/format-date", [&day]() {
    std::string res = anch::date::rfc3339::formatDate(day);
    anch::bench::keep(res);
  });
  runner.run("rfc3339/parse-date", []() {
    anch::date::Date date = anch::date::rfc3339::parseDate("2026-12-18");
    anch::bench::keep(date);
  });
  // RFC 3339 -

  return runner.finish();
}
