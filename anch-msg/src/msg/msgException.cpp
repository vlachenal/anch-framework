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
#include "msg/msgException.hpp"

using anch::msg::MsgException;
using anch::msg::InvalidBody;


// MsgException +
MsgException::MsgException(const std::string& msg, bool fatal): std::runtime_error(msg), _fatal(fatal) {
  // Nothing to do
}

MsgException::~MsgException() noexcept {
  // Nothing to do
}

bool
MsgException::isFatal() const noexcept {
  return _fatal;
}
// MsgException -

// InvalidBody +
InvalidBody::InvalidBody(const std::string& msg): std::invalid_argument(msg) {
  // Nothing to do
}

InvalidBody::~InvalidBody() noexcept {
  // Nothing to do
}
// InvalidBody -
