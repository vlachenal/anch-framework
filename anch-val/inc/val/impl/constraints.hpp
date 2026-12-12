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

#include <algorithm>
#include <format>
#include <utility>


namespace anch::val {

  template<typename A>
  template<typename V>
  requires std::equality_comparable_with<V, A>
  bool
  Allowed<A>::check(const V& value, std::string& message) const {
    for(const A& allowed : values) {
      if(anch::val::detail::equals(value, allowed)) {
	return true;
      }
    }
    std::string formatted = anch::val::detail::formatValue(value);
    message = formatted.empty() ? std::string("Value is not allowed") : "Value " + formatted + " is not allowed";
    // Allowed values are listed when they can be formatted
    std::string list;
    for(const A& allowed : values) {
      std::string item = anch::val::detail::formatValue(allowed);
      if(item.empty()) {
	return false;
      }
      list += list.empty() ? item : ", " + item;
    }
    if(!list.empty()) {
      message += " (allowed: " + list + ")";
    }
    return false;
  }

  template<typename V>
  bool
  Custom<V>::check(const V& value, std::string& error) const {
    if(std::invoke(predicate, value)) {
      return true;
    }
    error = message;
    return false;
  }

  // Constraints factories +

  template<typename A>
  auto
  allowed(std::initializer_list<A> values) {
    if constexpr (std::same_as<std::decay_t<A>, const char*> || std::same_as<std::decay_t<A>, char*>) {
      return anch::val::Allowed<std::string>{std::vector<std::string>(values.begin(), values.end())};
    } else {
      return anch::val::Allowed<A>{std::vector<A>(values)};
    }
  }

  template<typename V>
  anch::val::Custom<V>
  custom(std::function<bool(const V&)> predicate, std::string message) {
    return anch::val::Custom<V>{std::move(predicate), std::move(message)};
  }

  // Constraints factories -

}  // anch::val
