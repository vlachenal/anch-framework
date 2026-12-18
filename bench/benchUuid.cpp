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

#include <string>

#include "uuid.hpp"

using anch::UUID;

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-uuid", argc, argv);
  runner.run("uuid/random", []() {
    UUID uuid = UUID::random();
    anch::bench::keep(uuid);
  });
  runner.run("uuid/random-time", []() {
    UUID uuid = UUID::randomTime();
    anch::bench::keep(uuid);
  });
  const UUID uuid = UUID::random();
  runner.run("uuid/to-string", [&uuid]() {
    std::string res = uuid.toString();
    anch::bench::keep(res);
  });
  const std::string text = uuid.toString();
  runner.run("uuid/parse", [&text]() {
    UUID res = UUID::parseUUID(text);
    anch::bench::keep(res);
  });
  return runner.finish();
}
