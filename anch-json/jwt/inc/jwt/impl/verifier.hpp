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

#include <concepts>
#include <sstream>
#include <utility>

namespace anch::jwt {

  template<typename T>
  anch::jwt::Jwt<T>
  Verifier::verify(std::string_view token) const {
    anch::jwt::Verified verified = check(token);
    anch::jwt::Jwt<T> jwt{std::move(verified.header), std::move(verified.claims), T()};
    if constexpr(!std::same_as<T, anch::jwt::Empty>) {
      std::istringstream input(verified.payload);
      try {
	anch::json::deserialize(jwt.custom, input, detail::claimsOptions());
      } catch(const anch::json::MappingError& error) {
	throw anch::jwt::JwtError(anch::jwt::Reason::CLAIMS, std::string("Invalid claims: ") + error.what());
      }
    }
    return jwt;
  }

}  // anch::jwt
