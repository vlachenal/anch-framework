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

namespace anch::rest {

  inline
  ThriftTransport::ThriftTransport(anch::rest::Client& client, std::string path, anch::codec::ThriftProtocol protocol):
    _client(client), _path(std::move(path)), _contentType(anch::codec::thriftMediaType(protocol)), _request(), _response(), _position(0) {
    // Nothing to do
  }

  inline bool
  ThriftTransport::isOpen() const {
    return true;
  }

  inline void
  ThriftTransport::open() {
    // Nothing to do
  }

  inline void
  ThriftTransport::close() {
    // Nothing to do
  }

  inline uint32_t
  ThriftTransport::read(uint8_t* buffer, uint32_t length) {
    const std::size_t count = std::min<std::size_t>(length, _response.size() - _position);
    countConsumedMessageBytes(static_cast<long>(count));
    std::memcpy(buffer, _response.data() + _position, count);
    _position += count;
    return static_cast<uint32_t>(count);
  }

  inline uint32_t
  ThriftTransport::readAll(uint8_t* buffer, uint32_t length) {
    if(_response.size() - _position < length) {
      throw apache::thrift::transport::TTransportException(apache::thrift::transport::TTransportException::END_OF_FILE,
							   "No more data to read.");
    }
    countConsumedMessageBytes(length);
    std::memcpy(buffer, _response.data() + _position, length);
    _position += length;
    return length;
  }

  inline const uint8_t*
  ThriftTransport::borrow(uint8_t*, uint32_t* length) {
    const std::size_t left = _response.size() - _position;
    if(left < *length) {
      return nullptr;
    }
    *length = static_cast<uint32_t>(std::min<std::size_t>(left, std::numeric_limits<uint32_t>::max()));
    return reinterpret_cast<const uint8_t*>(_response.data() + _position);
  }

  inline void
  ThriftTransport::consume(uint32_t length) {
    if(_response.size() - _position < length) {
      throw apache::thrift::transport::TTransportException(apache::thrift::transport::TTransportException::BAD_ARGS,
							   "consume did not follow a borrow.");
    }
    countConsumedMessageBytes(length);
    _position += length;
  }

  inline void
  ThriftTransport::write(const uint8_t* buffer, uint32_t length) {
    _request.append(reinterpret_cast<const char*>(buffer), length);
  }

  inline void
  ThriftTransport::flush() {
    std::string request = std::move(_request);
    _request.clear();
    anch::rest::Response response = _client.post(_path).body(std::move(request), _contentType).send();
    if(anch::rest::code(response.getStatus()) >= 400) {
      throw anch::rest::HttpError(std::move(response));
    }
    _response = std::move(response).content();
    _position = 0;
    // Sizes read in the response (strings, containers) are checked against its bytes left (bounded by the maximum
    // message size of the Thrift configuration)
    resetConsumedMessageSize();
    resetConsumedMessageSize(static_cast<long>(std::min(_response.size(), static_cast<std::size_t>(getMaxMessageSize()))));
  }

  template<anch::codec::ThriftProtocol P>
  std::shared_ptr<anch::codec::ThriftConcreteProtocol<P, anch::rest::ThriftTransport>>
  thriftClientProtocol(anch::rest::Client& client, std::string path) {
    return std::make_shared<anch::codec::ThriftConcreteProtocol<P, anch::rest::ThriftTransport>>(
      std::make_shared<anch::rest::ThriftTransport>(client, std::move(path), P));
  }

}
