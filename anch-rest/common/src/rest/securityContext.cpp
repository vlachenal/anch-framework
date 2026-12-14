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
#include "rest/securityContext.hpp"

#include "rest/httpException.hpp"

using anch::rest::HttpException;
using anch::rest::Principal;
using anch::rest::SecurityContext;
using anch::rest::Status;

namespace {

  /*! Principal of the current thread */
  thread_local const Principal* currentPrincipal = nullptr;

}

// Principal +
bool
Principal::hasRole(std::string_view role) const {
  return roles.contains(role);
}
// Principal -

// Security context +
SecurityContext::Scope::Scope(const Principal* principal) noexcept: _previous(currentPrincipal) {
  currentPrincipal = principal;
}

SecurityContext::Scope::~Scope() noexcept {
  currentPrincipal = _previous;
}

const Principal*
SecurityContext::current() noexcept {
  return currentPrincipal;
}

const Principal&
SecurityContext::principal() {
  if(currentPrincipal == nullptr) {
    throw HttpException(Status::UNAUTHORIZED);
  }
  return *currentPrincipal;
}
// Security context -
