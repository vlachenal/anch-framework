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
#include "oas/detail/validation/report.hpp"

#include "oas/detail/validation/values.hpp"

#include <algorithm>
#include <utility>

using anch::oas::detail::validation::Report;


Report::Report(Work& work, std::size_t max, std::size_t kept) noexcept:
  _work(work), _violations(), _count(0), _max(max), _kept(kept), _size(0), _complete(true) {
  // Nothing to do
}

void
Report::keep(const Location* location, std::string_view keyword, std::string&& message) {
  constexpr std::size_t MAX_MESSAGE = 1000;
  std::size_t size = message.size();
  std::vector<anch::val::Path::Segment> segments;
  for( ; location != nullptr ; location = location->parent) {
    if(location->name != nullptr) {
      segments.emplace_back(*location->name);
      size += location->name->size();
    } else {
      segments.emplace_back(location->index);
    }
  }
  std::ranges::reverse(segments);
  _violations.push_back({.path = anch::val::Path(std::move(segments)), .keyword = std::string(keyword),
      .message = shorten(message, MAX_MESSAGE)});
  _size += size;
  _work.add(size / 16);
}
