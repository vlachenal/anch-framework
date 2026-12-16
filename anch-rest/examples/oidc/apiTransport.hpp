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
// Transport which calls an API of the same process: examples and tests without network
#pragma once

#include <sstream>
#include <string>

#include "rest/api.hpp"
#include "rest/transport.hpp"

class ApiTransport: public anch::rest::Transport {
private:
  anch::rest::Api& _api;

public:
  explicit ApiTransport(anch::rest::Api& api): _api(api) {}

  virtual anch::rest::Response
  send(const std::string& url, const anch::rest::Request& request) override {
    anch::rest::Request received(request.getMethod(), url.substr(url.find('/', url.find("://") + 3)));
    for(const auto& [name, values] : request.getHeaders()) {
      for(const std::string& value : values) {
	received.getHeaders().add(name, value);
      }
    }
    if(request.hasBody()) {
      std::ostringstream body;
      body << request.getBody().rdbuf();
      received.setBody(body.str());
    }
    return _api.handle(received);
  }
};
