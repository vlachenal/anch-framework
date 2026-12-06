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

#include <stdexcept>

namespace anch {

  template<anch::Described T, anch::ObjectMapper<T> M>
  void
  describe(M& mapper) {
    static_assert(requires { anch::Mapping<T>::registerObject(mapper); },
		  "anch::Mapping<T> has to define registerObject(anch::ObjectMapper<T> auto& mapper)");
    anch::Mapping<T>::registerObject(mapper);
  }

  template<anch::MappedScalar T>
  std::string
  scalarToString(const T& value) {
    if constexpr (anch::EnumeratedScalar<T>) {
      for(const auto& [mapped, text] : anch::ScalarMapping<T>::values) {
	if(mapped == value) {
	  return std::string(text);
	}
      }
      throw std::invalid_argument("value without text");
    } else {
      static_assert(requires { { anch::ScalarMapping<T>::toString(value) } -> std::convertible_to<std::string>; },
		    "anch::ScalarMapping<T> has to define values or toString(const T&) and fromString(std::string_view)");
      return anch::ScalarMapping<T>::toString(value);
    }
  }

  template<anch::MappedScalar T>
  T
  scalarFromString(std::string_view text) {
    if constexpr (anch::EnumeratedScalar<T>) {
      for(const auto& [value, mapped] : anch::ScalarMapping<T>::values) {
	if(mapped == text) {
	  return value;
	}
      }
      throw std::invalid_argument("invalid value '" + std::string(text) + "'");
    } else {
      static_assert(requires { { anch::ScalarMapping<T>::fromString(text) } -> std::convertible_to<T>; },
		    "anch::ScalarMapping<T> has to define values or toString(const T&) and fromString(std::string_view)");
      return anch::ScalarMapping<T>::fromString(text);
    }
  }

}
