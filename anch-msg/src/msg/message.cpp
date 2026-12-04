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
#include "msg/message.hpp"

using anch::msg::Message;
using anch::codec::MediaType;


// Constructors +
Message::Message(): Message(std::string(), MediaType("application", "octet-stream")) {
  // Nothing to do
}

Message::Message(std::string body, MediaType contentType):
  _id(),
  _timestamp(),
  _correlationId(),
  _replyTo(),
  _groupKey(),
  _contentType(std::move(contentType)),
  _properties(),
  _body(std::move(body)) {
  // Nothing to do
}
// Constructors -

// Accessors +
const anch::UUID&
Message::getId() const noexcept {
  return _id;
}

void
Message::setId(const anch::UUID& id) noexcept {
  _id = id;
}

const anch::date::DateTime&
Message::getTimestamp() const noexcept {
  return _timestamp;
}

void
Message::setTimestamp(const anch::date::DateTime& timestamp) noexcept {
  _timestamp = timestamp;
}

const std::optional<std::string>&
Message::getCorrelationId() const noexcept {
  return _correlationId;
}

void
Message::setCorrelationId(std::optional<std::string> correlationId) {
  _correlationId = std::move(correlationId);
}

const std::optional<anch::msg::Destination>&
Message::getReplyTo() const noexcept {
  return _replyTo;
}

void
Message::setReplyTo(std::optional<anch::msg::Destination> replyTo) {
  _replyTo = std::move(replyTo);
}

const std::optional<std::string>&
Message::getGroupKey() const noexcept {
  return _groupKey;
}

void
Message::setGroupKey(std::optional<std::string> groupKey) {
  _groupKey = std::move(groupKey);
}

const MediaType&
Message::getContentType() const noexcept {
  return _contentType;
}

const std::map<std::string, std::string, std::less<>>&
Message::getProperties() const noexcept {
  return _properties;
}

std::optional<std::string_view>
Message::getProperty(std::string_view name) const {
  auto iter = _properties.find(name);
  if(iter == _properties.end()) {
    return std::nullopt;
  }
  return std::string_view(iter->second);
}

void
Message::setProperty(std::string_view name, std::string_view value) {
  _properties.insert_or_assign(std::string(name), std::string(value));
}

const std::string&
Message::getBody() const noexcept {
  return _body;
}

void
Message::setBody(std::string body, MediaType contentType) {
  _body = std::move(body);
  _contentType = std::move(contentType);
}
// Accessors -
