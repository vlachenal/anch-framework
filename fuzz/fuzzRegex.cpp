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
/*
 * Regular expressions fuzzer: the first line is a pattern, the other ones are a text. A pattern is refused with
 * std::invalid_argument or searched ; the same pattern in a repeated group, in a lookahead (text read from its end) or
 * in a lookbehind (text read from its start) gives the same result.
 */
#include "val/regex.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

  /*! Search which is stopped after 100 ms: time is up to the size of the pattern multiplied by the one of the text */
  std::optional<bool>
  search(const anch::val::Regex& regex, std::string_view text) {
    return regex.search(text, std::chrono::steady_clock::now() + std::chrono::milliseconds(100));
  }

  void
  check(const std::string& pattern, std::string_view text, bool expected) {
    try {
      const std::optional<bool> found = search(anch::val::Regex(pattern), text);
      if(found && *found != expected) {
	std::cerr << "'" << pattern << "' is " << (*found ? "" : "not ") << "found in '" << text << "'" << std::endl;
	std::abort();
      }
    } catch(const std::invalid_argument& error) {
      if(!std::string_view(error.what()).contains("': more than ")) { // the initial pattern is close to a limit
	std::cerr << error.what() << std::endl;
	std::abort();
      }
    }
  }

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  const std::string_view input(reinterpret_cast<const char*>(data), size);
  const std::size_t end = input.find('\n');
  const std::string pattern(input.substr(0, end));
  const std::string_view text = (end == std::string_view::npos) ? std::string_view() : input.substr(end + 1);
  std::optional<bool> found;
  try {
    found = search(anch::val::Regex(pattern), text);
  } catch(const std::invalid_argument&) { // expected error
    return 0;
  }
  if(found) {
    const std::string group = "(?:" + pattern + ')';
    for(const auto& [variant, expected] : {std::pair(group + "{1,2}", *found), std::pair(group + '+', *found),
	std::pair("(?=" + pattern + ')', *found), std::pair("(?<=" + pattern + ')', *found),
	std::pair("^(?![^]*" + group + ')', !*found), std::pair("(?<!" + group + "[^]*)$", !*found)}) {
      check(variant, text, expected);
    }
  }
  return 0;
}
