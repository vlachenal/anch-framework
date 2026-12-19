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
#include "rest/request.hpp"
#include "stringUtils.hpp"

#include <algorithm>
#include <sstream>
#include <stdexcept>

using anch::rest::Headers;
using anch::codec::MediaType;
using anch::rest::Method;
using anch::rest::Request;

namespace {

  /*!
   * Trim spaces and tabulations
   *
   * \param value the string
   *
   * \return the trimmed string
   */
  std::string_view
  trim(std::string_view value) noexcept {
    const std::size_t start = value.find_first_not_of(" \t");
    if(start == std::string_view::npos) {
      return {};
    }
    return value.substr(start, value.find_last_not_of(" \t") - start + 1);
  }

}

// Request +
Request::Request(): Request(Method::GET, "/") {
  // Nothing to do
}

Request::Request(Method method, std::string_view target):
  _method(method),
  _path(),
  _query(),
  _headers(),
  _body(),
  _pathParameters() {
  setTarget(target);
}

void
Request::setTarget(std::string_view target) {
  const std::size_t fragment = target.find('#');
  if(fragment != std::string_view::npos) {
    target = target.substr(0, fragment);
  }
  _query.clear();
  const std::size_t question = target.find('?');
  _path = target.substr(0, question);
  if(question == std::string_view::npos) {
    return;
  }
  std::string_view query = target.substr(question + 1);
  while(!query.empty()) {
    const std::size_t amp = query.find('&');
    std::string_view param = query.substr(0, amp);
    query = (amp == std::string_view::npos) ? std::string_view() : query.substr(amp + 1);
    if(param.empty()) {
      continue;
    }
    const std::size_t equal = param.find('=');
    std::string_view name = param.substr(0, equal);
    std::string_view value = (equal == std::string_view::npos) ? std::string_view() : param.substr(equal + 1);
    // Invalid encoding is kept as is
    _query.emplace_back(anch::percentDecode(name, true).value_or(std::string(name)),
			anch::percentDecode(value, true).value_or(std::string(value)));
  }
}

std::optional<std::string_view>
Request::getQueryParameter(std::string_view name) const {
  for(const auto& [key, value] : _query) {
    if(key == name) {
      return std::string_view(value);
    }
  }
  return std::nullopt;
}

void
Request::addQueryParameter(std::string_view name, std::string_view value) {
  _query.emplace_back(name, value);
}

std::optional<std::string_view>
Request::getPathParameter(std::string_view name) const {
  for(const auto& [key, value] : _pathParameters) {
    if(key == name) {
      return std::string_view(value);
    }
  }
  return std::nullopt;
}

std::optional<std::string_view>
Request::getCookie(std::string_view name) const {
  for(const auto& [key, value] : getCookies()) {
    if(key == name) {
      return value;
    }
  }
  return std::nullopt;
}

std::vector<std::pair<std::string_view, std::string_view>>
Request::getCookies() const {
  // cookie-string = cookie-pair *( ";" SP cookie-pair ), cookie-pair = name "=" ["] value ["]
  std::vector<std::pair<std::string_view, std::string_view>> cookies;
  for(const auto& [name, header] : _headers) {
    if(!anch::rest::equalsIgnoreCase(name, anch::rest::header::COOKIE)) {
      continue;
    }
    std::string_view rest = header;
    while(!rest.empty()) {
      const std::size_t end = std::min(rest.find(';'), rest.size());
      const std::string_view pair = trim(rest.substr(0, end));
      rest.remove_prefix(std::min(end + 1, rest.size()));
      const std::size_t equal = pair.find('=');
      if(equal == std::string_view::npos) {
	continue;
      }
      std::string_view value = pair.substr(equal + 1);
      if(value.size() >= 2 && value.front() == '"' && value.back() == '"') {
	value = value.substr(1, value.size() - 2);
      }
      cookies.emplace_back(pair.substr(0, equal), value);
    }
  }
  return cookies;
}

std::optional<MediaType>
Request::getContentType() const {
  std::optional<std::string_view> header = _headers.get(anch::rest::header::CONTENT_TYPE);
  if(!header) {
    return std::nullopt;
  }
  return MediaType::parse(*header);
}

std::vector<MediaType>
Request::getAccept() const {
  if(_headers.count(anch::rest::header::ACCEPT) > 1) {
    return MediaType::parseAccept(*_headers.format(anch::rest::header::ACCEPT));
  }
  // One header (in most cases) is parsed in place
  std::optional<std::string_view> header = _headers.get(anch::rest::header::ACCEPT);
  if(!header) {
    return std::vector<MediaType>();
  }
  return MediaType::parseAccept(*header);
}

bool
Request::hasBody() const noexcept {
  return static_cast<bool>(_body);
}

std::istream&
Request::getBody() const {
  if(!_body) {
    throw std::logic_error("Request has no body");
  }
  return *_body;
}

void
Request::setBody(std::unique_ptr<std::istream> body) {
  _body = std::move(body);
}

void
Request::setBody(std::string body) {
  _body = std::make_unique<std::istringstream>(std::move(body));
}

Method
Request::getMethod() const noexcept {
  return _method;
}

void
Request::setMethod(Method method) noexcept {
  _method = method;
}

const std::string&
Request::getPath() const noexcept {
  return _path;
}

void
Request::setPath(std::string_view path) {
  _path = path;
}

const std::vector<std::pair<std::string, std::string>>&
Request::getQueryParameters() const noexcept {
  return _query;
}

Headers&
Request::getHeaders() noexcept {
  return _headers;
}

const Headers&
Request::getHeaders() const noexcept {
  return _headers;
}

const std::vector<std::pair<std::string, std::string>>&
Request::getPathParameters() const noexcept {
  return _pathParameters;
}

void
Request::setPathParameters(std::vector<std::pair<std::string, std::string>> parameters) {
  _pathParameters = std::move(parameters);
}
// Request -
