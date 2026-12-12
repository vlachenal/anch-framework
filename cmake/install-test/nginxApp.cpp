/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
// nginx application built with an installed AnCH Framework (see run-install-test.sh)
#include <memory>
#include <string_view>

#include "rest/api.hpp"
#include "rest/nginxApplication.hpp"
#include "rest/response.hpp"

std::unique_ptr<anch::rest::Api>
createApi(std::string_view) {
  auto api = std::make_unique<anch::rest::Api>();
  api->get("/ping", []() { return anch::rest::Response(anch::rest::Status::NO_CONTENT); });
  return api;
}
ANCH_REST_APPLICATION(createApi)
