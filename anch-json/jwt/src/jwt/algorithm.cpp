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
#include "jwt/algorithm.hpp"
#include "jwt/error.hpp"

#include <array>
#include <utility>

using anch::jwt::Algorithm;


namespace {

  /*! Algorithms and their names */
  constexpr std::array<std::pair<Algorithm, std::string_view>, 13> NAMES = {{
      {Algorithm::HS256, "HS256"}, {Algorithm::HS384, "HS384"}, {Algorithm::HS512, "HS512"},
      {Algorithm::RS256, "RS256"}, {Algorithm::RS384, "RS384"}, {Algorithm::RS512, "RS512"},
      {Algorithm::PS256, "PS256"}, {Algorithm::PS384, "PS384"}, {Algorithm::PS512, "PS512"},
      {Algorithm::ES256, "ES256"}, {Algorithm::ES384, "ES384"}, {Algorithm::ES512, "ES512"},
      {Algorithm::EDDSA, "EdDSA"},
    }};

}


// Algorithm +
std::string_view
anch::jwt::name(Algorithm algorithm) noexcept {
  for(const auto& [alg, name] : NAMES) {
    if(alg == algorithm) {
      return name;
    }
  }
  return {};
}

std::optional<Algorithm>
anch::jwt::algorithmOf(std::string_view name) noexcept {
  for(const auto& [alg, text] : NAMES) {
    if(text == name) {
      return alg;
    }
  }
  return std::nullopt;
}
// Algorithm -


// Error +
anch::jwt::JwtError::JwtError(Reason reason, const std::string& message):
  std::runtime_error(message),
  _reason(reason) {
  // Nothing to do
}

anch::jwt::JwtError::~JwtError() noexcept {
  // Nothing to do
}

anch::jwt::Reason
anch::jwt::JwtError::getReason() const noexcept {
  return _reason;
}
// Error -
