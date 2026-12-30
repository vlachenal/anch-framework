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
#include "val/regex.hpp"

#include "val/detail/regex/program.hpp"
#include "val/detail/regex/search.hpp"

using anch::val::Regex;


// Constructors +
Regex::Regex(std::string_view pattern):
  _program(std::make_shared<const anch::val::detail::regex::Program>(anch::val::detail::regex::compile(pattern))) {
  // Nothing to do
}
// Constructors -

// Accessors +
std::size_t
Regex::memory() const noexcept {
  const auto size = []<typename T>(const std::vector<T>& items) { return items.capacity() * sizeof(T); };
  return sizeof(*_program) + size(_program->instructions) + size(_program->sets) + size(_program->ranges)
    + size(_program->lookarounds);
}
// Accessors -

// Methods +
bool
Regex::search(std::string_view text) const {
  return *anch::val::detail::regex::search(*_program, text, std::chrono::steady_clock::time_point::max());
}

std::optional<bool>
Regex::search(std::string_view text, std::chrono::steady_clock::time_point deadline) const {
  return anch::val::detail::regex::search(*_program, text, deadline);
}
// Methods -
