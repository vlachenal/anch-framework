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

#include <sstream>
#include <stdexcept>

namespace anch::msg {

  template<typename C, typename T>
  requires anch::codec::Serializer<C, T>
  Message
  Message::of(const T& value) {
    anch::codec::MediaType contentType = anch::codec::contentTypeOf<C>(value);
    std::ostringstream out;
    anch::codec::serialize<C>(value, out, contentType, anch::codec::Side::CLIENT);
    return Message(std::move(out).str(), std::move(contentType));
  }

  template<typename C, typename T>
  requires anch::codec::Deserializer<C, T>
  void
  Message::body(T& value) const {
    body(value, anch::codec::Codecs<C>{});
  }

  template<typename T, typename... Cs>
  void
  Message::body(T& value, anch::codec::Codecs<Cs...>) const {
    std::istringstream input(_body);
    bool done = false;
    try {
      done = anch::codec::Codecs<Cs...>::deserialize(value, input, _contentType, anch::codec::Side::SERVER);
    } catch(const anch::codec::ContentTooLarge& error) {
      throw anch::msg::InvalidBody(error.what());
    } catch(const std::invalid_argument& error) {
      throw anch::msg::InvalidBody(error.what());
    }
    if(!done) {
      throw anch::msg::InvalidBody("No codec reads content type " + _contentType.toString());
    }
  }

}
