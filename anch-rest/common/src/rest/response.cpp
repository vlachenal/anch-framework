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
#include "rest/response.hpp"

#include <sstream>
#include <utility>

using anch::rest::BodyWriter;
using anch::rest::Headers;
using anch::rest::Response;
using anch::rest::SetCookie;
using anch::rest::Status;

Response::Response(Status status): _status(status), _headers(), _body() {
  // Nothing to do
}

Response&
Response::header(std::string_view name, std::string_view value) & {
  _headers.set(name, value);
  return *this;
}

Response&&
Response::header(std::string_view name, std::string_view value) && {
  return std::move(header(name, value));
}

Response&
Response::cookie(const SetCookie& cookie) & {
  _headers.add(anch::rest::header::SET_COOKIE, cookie.format());
  return *this;
}

Response&&
Response::cookie(const SetCookie& cookie) && {
  return std::move(this->cookie(cookie));
}

Response&
Response::contentType(std::string_view mediaType) & {
  return header(anch::rest::header::CONTENT_TYPE, mediaType);
}

Response&&
Response::contentType(std::string_view mediaType) && {
  return std::move(contentType(mediaType));
}

Response&
Response::body(std::string content) & {
  _body.emplace<std::string>(std::move(content));
  return *this;
}

Response&&
Response::body(std::string content) && {
  return std::move(body(std::move(content)));
}

Response&
Response::stream(BodyWriter writer) & {
  if(writer) {
    _body.emplace<BodyWriter>(std::move(writer));
  } else {
    _body.emplace<std::monostate>();
  }
  return *this;
}

Response&&
Response::stream(BodyWriter writer) && {
  return std::move(stream(std::move(writer)));
}

bool
Response::hasBody() const noexcept {
  return !std::holds_alternative<std::monostate>(_body);
}

void
Response::writeBody(std::ostream& out) const {
  if(const std::string* content = std::get_if<std::string>(&_body)) {
    out.write(content->data(), static_cast<std::streamsize>(content->size()));
  } else if(const BodyWriter* writer = std::get_if<BodyWriter>(&_body)) {
    (*writer)(out);
  }
}

std::string
Response::content() const & {
  if(const std::string* content = std::get_if<std::string>(&_body)) {
    return *content;
  }
  std::ostringstream out;
  writeBody(out);
  return std::move(out).str();
}

std::string
Response::content() && {
  if(std::string* content = std::get_if<std::string>(&_body)) {
    return std::move(*content);
  }
  return std::as_const(*this).content();
}

void
Response::clearBody() noexcept {
  _body.emplace<std::monostate>();
}

Status
Response::getStatus() const noexcept {
  return _status;
}

void
Response::setStatus(Status status) noexcept {
  _status = status;
}

Headers&
Response::getHeaders() noexcept {
  return _headers;
}

const Headers&
Response::getHeaders() const noexcept {
  return _headers;
}
