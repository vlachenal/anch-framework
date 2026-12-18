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

#include <optional>
#include <string>
#include <vector>

#include "codec/mediaType.hpp"

using anch::codec::MediaType;

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-codec", argc, argv);
  runner.run("media-type/parse", []() {
    std::optional<MediaType> type = MediaType::parse("application/json; charset=utf-8");
    anch::bench::keep(type);
  });
  runner.run("media-type/to-string", []() {
    static const MediaType type = *MediaType::parse("application/json; charset=utf-8");
    std::string res = type.toString();
    anch::bench::keep(res);
  });
  // Browser and API clients Accept headers
  const std::vector<MediaType> available = {*MediaType::parse("application/json"), *MediaType::parse("application/xml")};
  runner.run("accept/parse-negotiate-browser", [&available]() {
    std::vector<MediaType> accept = MediaType::parseAccept("text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8");
    std::optional<std::size_t> selected = anch::codec::negotiate(accept, available);
    anch::bench::keep(selected);
  });
  runner.run("accept/parse-negotiate-json", [&available]() {
    std::vector<MediaType> accept = MediaType::parseAccept("application/json");
    std::optional<std::size_t> selected = anch::codec::negotiate(accept, available);
    anch::bench::keep(selected);
  });
  runner.run("accept/negotiate-none", [&available]() {
    std::vector<MediaType> accept;
    std::optional<std::size_t> selected = anch::codec::negotiate(accept, available);
    anch::bench::keep(selected);
  });
  return runner.finish();
}
