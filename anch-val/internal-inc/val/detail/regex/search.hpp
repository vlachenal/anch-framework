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

// Search of a pattern in a text (internal to anch-val)

#include "val/detail/regex/program.hpp"

#include <chrono>
#include <optional>
#include <string_view>

namespace anch::val::detail::regex {

  /*!
   * Search a pattern in a text. All the paths of the program are followed at the same time, from the start of the text
   * to its end: a character is read once, whatever the number of paths.
   *
   * \param program the program of the pattern
   * \param text the text
   * \param deadline the time when the search is stopped
   *
   * \return \c true when the pattern is found, no value when the search has been stopped
   */
  std::optional<bool> search(const Program& program, std::string_view text, std::chrono::steady_clock::time_point deadline);

}  // anch::val::detail::regex
