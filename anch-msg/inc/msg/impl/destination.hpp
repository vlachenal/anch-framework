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

namespace anch::msg {

  inline std::string
  toString(const anch::msg::Destination& destination) {
    if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&destination)) {
      return "queue:" + queue->name;
    }
    return "topic:" + std::get<anch::msg::Topic>(destination).name;
  }

  inline std::string
  toString(const anch::msg::Source& source) {
    if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
      return "queue:" + queue->name;
    }
    const anch::msg::Subscription& subscription = std::get<anch::msg::Subscription>(source);
    if(subscription.name.empty()) {
      return "topic:" + subscription.topic.name;
    }
    return "topic:" + subscription.topic.name + '/' + subscription.name;
  }

}
