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

namespace anch::codec {

  template<anch::codec::ThriftProtocol P>
  std::string_view
  ThriftCodec<P>::mediaType() noexcept {
    return anch::codec::thriftMediaType(P);
  }

  template<anch::codec::ThriftProtocol P>
  template<anch::codec::ThriftStruct T>
  void
  ThriftCodec<P>::serialize(const T& value, std::ostream& out) {
    auto buffer = std::make_shared<apache::thrift::transport::TMemoryBuffer>();
    // Concrete protocol: structures generated with the templates option call it without virtual call
    anch::codec::ThriftConcreteProtocol<P> protocol(buffer);
    try {
      value.write(&protocol);
    } catch(const apache::thrift::TException& error) {
      // Unset required field, ...
      throw std::invalid_argument(std::string("Invalid Thrift structure: ") + error.what());
    }
    uint8_t* data = nullptr;
    uint32_t size = 0;
    buffer->getBuffer(&data, &size);
    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
  }

  template<anch::codec::ThriftProtocol P>
  template<anch::codec::ThriftStruct T>
  void
  ThriftCodec<P>::deserialize(T& value, std::istream& input, anch::codec::Side side) {
    std::string content = anch::codec::readBody(input, side);
    // Buffer reads the content, which outlives it
    auto buffer = std::make_shared<apache::thrift::transport::TMemoryBuffer>(reinterpret_cast<uint8_t*>(content.data()),
									    static_cast<uint32_t>(content.size()),
									    apache::thrift::transport::TMemoryBuffer::OBSERVE);
    anch::codec::ThriftConcreteProtocol<P> protocol(buffer);
    try {
      value.read(&protocol);
    } catch(const apache::thrift::TException& error) {
      throw std::invalid_argument(std::string("Invalid Thrift structure: ") + error.what());
    }
  }

}
