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
#include "rest/jwks.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "rest/headers.hpp"
#include "rest/httpError.hpp"
#include "rest/response.hpp"
#include "rest/status.hpp"

using anch::jwt::JwksDocument;
using anch::jwt::JwksFetcher;
using anch::rest::Client;
using anch::rest::Response;

namespace {

  /*!
   * Read the cache duration of a \c Cache-Control header
   *
   * \param value the header value
   *
   * \return \c max-age , 0 for \c no-cache and \c no-store , empty otherwise
   */
  std::optional<std::chrono::seconds>
  maxAge(std::string_view value) {
    std::optional<std::chrono::seconds> age;
    while(!value.empty()) {
      const std::size_t end = std::min(value.find(','), value.size());
      std::string_view directive = value.substr(0, end);
      value.remove_prefix(std::min(end + 1, value.size()));
      const std::size_t start = directive.find_first_not_of(" \t");
      if(start == std::string_view::npos) {
	continue;
      }
      directive = directive.substr(start, directive.find_last_not_of(" \t") - start + 1);
      if(directive == "no-cache" || directive == "no-store") {
	return std::chrono::seconds(0);
      }
      if(directive.starts_with("max-age=")) {
	std::string_view number = directive.substr(8);
	if(number.size() >= 2 && number.front() == '"' && number.back() == '"') {
	  number = number.substr(1, number.size() - 2);
	}
	std::int64_t seconds = 0;
	const auto [ptr, error] = std::from_chars(number.data(), number.data() + number.size(), seconds);
	if(error == std::errc() && ptr == number.data() + number.size() && seconds >= 0) {
	  age = std::chrono::seconds(seconds);
	}
      }
    }
    return age;
  }

}

JwksFetcher
anch::rest::jwksFetcher(std::shared_ptr<Client> client, std::string path) {
  if(!client) {
    throw std::invalid_argument("JWK set reader without client");
  }
  return [client = std::move(client), path = std::move(path)]() {
    Response response = client->get(path).header(anch::rest::header::ACCEPT, "application/jwk-set+json, application/json").send();
    if(response.getStatus() != anch::rest::Status::OK) {
      throw anch::rest::HttpError(std::move(response));
    }
    JwksDocument document;
    document.json = response.content();
    const std::optional<std::string> cacheControl = response.getHeaders().format(anch::rest::header::CACHE_CONTROL);
    if(cacheControl) {
      document.maxAge = maxAge(*cacheControl);
    }
    return document;
  };
}
