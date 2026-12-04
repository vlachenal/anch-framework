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

#include "msg/msgException.hpp"

#include <string>

namespace anch::msg {

  constexpr std::string_view
  toString(anch::msg::Capability capability) noexcept {
    switch(capability) {
    case anch::msg::Capability::QUEUES:
      return "QUEUES";
    case anch::msg::Capability::TOPICS:
      return "TOPICS";
    case anch::msg::Capability::DURABLE_SUBSCRIPTIONS:
      return "DURABLE_SUBSCRIPTIONS";
    case anch::msg::Capability::SHARED_SUBSCRIPTIONS:
      return "SHARED_SUBSCRIPTIONS";
    case anch::msg::Capability::ACKNOWLEDGE:
      return "ACKNOWLEDGE";
    case anch::msg::Capability::REQUEUE:
      return "REQUEUE";
    case anch::msg::Capability::DEAD_LETTER:
      return "DEAD_LETTER";
    case anch::msg::Capability::DELIVERY_COUNT:
      return "DELIVERY_COUNT";
    case anch::msg::Capability::PRIORITY:
      return "PRIORITY";
    case anch::msg::Capability::EXPIRATION:
      return "EXPIRATION";
    case anch::msg::Capability::DELAY:
      return "DELAY";
    case anch::msg::Capability::PROPERTIES:
      return "PROPERTIES";
    case anch::msg::Capability::TRANSACTIONS:
      return "TRANSACTIONS";
    }
    return "UNKNOWN";
  }

  inline
  Capabilities::Capabilities(std::initializer_list<anch::msg::Capability> capabilities) noexcept: _flags() {
    for(anch::msg::Capability capability : capabilities) {
      add(capability);
    }
  }

  inline bool
  Capabilities::has(anch::msg::Capability capability) const noexcept {
    return _flags.test(static_cast<std::size_t>(capability));
  }

  inline Capabilities&
  Capabilities::add(anch::msg::Capability capability) noexcept {
    _flags.set(static_cast<std::size_t>(capability));
    return *this;
  }

  inline Capabilities&
  Capabilities::remove(anch::msg::Capability capability) noexcept {
    _flags.reset(static_cast<std::size_t>(capability));
    return *this;
  }

  inline void
  Capabilities::require(anch::msg::Capability capability, std::string_view usage) const {
    if(!has(capability)) {
      throw anch::msg::MsgException(std::string(usage) + " needs capability " + std::string(anch::msg::toString(capability))
				    + ", which is not available with this provider");
    }
  }

}
