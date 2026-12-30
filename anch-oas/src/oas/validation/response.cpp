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
#include "oas/detail/validation/response.hpp"

#include <algorithm>
#include <array>
#include <ranges>
#include <utility>

#include "json/mappingError.hpp"
#include "json/mappingOptions.hpp"

#include "oas/detail/validation/evaluation.hpp"
#include "oas/detail/validation/values.hpp"

using anch::json::Array;
using anch::json::Field;
using anch::json::Object;
using anch::json::Value;
using anch::oas::Difference;
using anch::oas::HttpResponse;
using anch::oas::ResponseValidation;
using anch::oas::Validation;
using anch::oas::Violation;
using anch::oas::detail::validation::Document;
using anch::oas::detail::validation::MAX_TEXT;
using anch::oas::detail::validation::ResponseCheck;
using anch::oas::detail::validation::join;
using anch::oas::detail::validation::shorten;

namespace {

  /*! Maximum number of references followed from one to another: they can be a loop */
  constexpr std::size_t MAX_REFERENCES = 100;

  /*! Maximum number of bytes of a message */
  constexpr std::size_t MAX_MESSAGE = 1000;

  /*! Maximum number of bytes of a name in a difference */
  constexpr std::size_t MAX_NAME = 200;

  constexpr std::string_view CONTENT_TYPE = "Content-Type";

  // Names of headers and media types +
  constexpr char
  lower(char character) noexcept {
    return (character >= 'A' && character <= 'Z') ? static_cast<char>(character - 'A' + 'a') : character;
  }

  /*! Compare two names, whatever their case is */
  bool
  same(std::string_view left, std::string_view right) noexcept {
    return std::ranges::equal(left, right, {}, lower, lower);
  }

  /*! Media type without its parameters */
  std::string_view
  withoutParameters(std::string_view type) noexcept {
    constexpr std::string_view SPACES = " \t";
    type = type.substr(0, type.find(';'));
    type.remove_prefix(std::min(type.find_first_not_of(SPACES), type.size()));
    return type.substr(0, type.find_last_not_of(SPACES) + 1);
  }

  /*! Check the characters of the type or of the subtype of a media type (RFC 9110) */
  bool
  isToken(std::string_view text) noexcept {
    return !text.empty() && std::ranges::all_of(text, [](char character) {
      return (character >= '0' && character <= '9') || (lower(character) >= 'a' && lower(character) <= 'z')
	|| std::string_view("!#$%&'*+-.^_`|~").contains(character);
    });
  }

  /*! Split a media type into its type and its subtype, which is empty when there is none */
  std::pair<std::string_view, std::string_view>
  split(std::string_view type) noexcept {
    const std::size_t slash = std::min(type.find('/'), type.size());
    return {type.substr(0, slash), type.substr(std::min(slash + 1, type.size()))};
  }

  /*!
   * Precision of a media type of the document, which can be a range ( <tt>text/&lowast;</tt> ,
   * <tt>application/&lowast;+json</tt> , <tt>&lowast;/&lowast;</tt> ), for the one of the response
   *
   * \param described the media type of the document
   * \param received the one of the response, without parameters
   *
   * \return the precision: \c 0 when it does not accept the one of the response, no value when it is malformed
   */
  std::optional<unsigned int>
  precision(std::string_view described, std::string_view received) noexcept {
    const auto [type, subtype] = split(withoutParameters(described));
    if(!isToken(type) || !isToken(subtype)) {
      return std::nullopt;
    }
    const auto [receivedType, receivedSubtype] = split(received);
    if(type != "*" && !same(type, receivedType)) {
      return 0;
    }
    const unsigned int precision = (type == "*") ? 1 : 4;
    if(subtype == "*") {
      return precision;
    }
    if(subtype.starts_with("*+")) {
      const std::string_view suffix = subtype.substr(1);
      return (receivedSubtype.size() > suffix.size() && same(receivedSubtype.substr(receivedSubtype.size() - suffix.size()), suffix))
	? precision + 1 : 0;
    }
    return same(subtype, receivedSubtype) ? precision + 2 : 0;
  }

  /*!
   * Write the media type of the response in a difference
   *
   * \param type the media type: the server can send any byte
   * \param max the maximum number of bytes which are kept
   *
   * \return the media type, where U+FFFD replaces the bytes which are not ASCII: the texts of the differences are UTF-8
   */
  std::string
  describeType(std::string_view type, std::size_t max) {
    std::string res;
    for(const char character : shorten(type, max)) {
      if(static_cast<unsigned char>(character) < 0x80) {
	res += character;
      } else {
	res += "\xEF\xBF\xBD";
      }
    }
    return res;
  }

  /*! Check if a media type is JSON */
  bool
  isJson(std::string_view type) noexcept {
    return std::ranges::any_of(std::array{"/json", "+json"}, [type](std::string_view suffix) {
      return type.size() > suffix.size() && same(type.substr(type.size() - suffix.size()), suffix);
    });
  }
  // Names of headers and media types -

  /*! Create a difference about names of the document, which are listed in the message */
  template<std::ranges::input_range R>
  Difference
  undescribed(Difference::Kind kind, std::string message, R&& names) {
    constexpr std::size_t MAX_NAMES = 100;
    Difference res = {.kind = kind, .message = std::move(message)};
    for(const std::string_view name : std::forward<R>(names) | std::views::take(MAX_NAMES)) {
      res.described.push_back(shorten(name, MAX_NAME));
    }
    res.message += " (described: ";
    res.message += res.described.empty() ? "none" : join(res.described, ", ", [](const std::string& name) { return shorten(name); });
    res.message += ')';
    return res;
  }

}


// Constructors +
ResponseCheck::ResponseCheck(Document& document, const HttpResponse& response):
  _document(document), _response(response), _work(document.options().max_duration), _result() {
  // Nothing to do
}
// Constructors -

// Methods +
ResponseValidation
ResponseCheck::check(std::string_view method, std::string_view path) {
  try {
    const Value* const operation = this->operation(method, path);
    const Value* const description = (operation != nullptr && _response.status != 0) ? this->description(*operation) : nullptr;
    if(description != nullptr) {
      headers(*description);
      if(!_response.body.empty()) {
	body(*operation, *description);
      }
    }
  } catch(const Stopped&) {
    _result.complete = false;
  }
  return std::move(_result);
}

// Document +
std::optional<const Value*>
ResponseCheck::field(const Value* part, std::string_view name) {
  for(std::size_t i = 0 ; i < MAX_REFERENCES && part != nullptr && part->object() != nullptr ; ++i) {
    if(const Value* const value = part->find(name)) {
      return value;
    }
    const Value* const reference = part->find("$ref");
    if(reference == nullptr || reference->text() == nullptr) {
      return nullptr;
    }
    _work.read(*reference->text());
    part = _document.resolve(*reference->text());
  }
  return std::nullopt;
}

const Object*
ResponseCheck::object(const Value* part) {
  for(std::size_t i = 0 ; i < MAX_REFERENCES && part != nullptr ; ++i) {
    const Value* const reference = part->find("$ref");
    if(reference == nullptr || reference->text() == nullptr) {
      return part->object();
    }
    _work.read(*reference->text());
    part = _document.resolve(*reference->text());
  }
  return nullptr;
}

const Value*
ResponseCheck::operation(std::string_view method, std::string_view path) {
  std::string name(method);
  std::ranges::transform(name, name.begin(), lower);
  const Value* part = &_document.root();
  for(const std::string_view step : {std::string_view("paths"), path, std::string_view(name)}) {
    const std::optional<const Value*> found = field(part, step);
    if(found == nullptr) {
      _result.differences.push_back({.kind = Difference::Kind::ENDPOINT,
	  .message = "Endpoint " + shorten(method) + ' ' + shorten(path, MAX_NAME) + " is not described"});
    }
    part = found.value_or(nullptr);
    if(part == nullptr) {
      return nullptr;
    }
  }
  return part;
}

const Value*
ResponseCheck::description(const Value& operation) {
  static const Object NONE;
  const std::optional<const Value*> found = field(&operation, "responses");
  const Object* const responses = (found == nullptr) ? &NONE : object(found.value_or(nullptr));
  if(responses == nullptr) {
    return nullptr;
  }
  const std::string status = std::to_string(_response.status);
  const std::string range = status.substr(0, 1);
  for(const std::string& name : {status, range + "XX", range + "xx", std::string("default")}) {
    if(const Value* const description = responses->find(name)) {
      _result.status = name;
      return description;
    }
  }
  _result.differences.push_back(undescribed(Difference::Kind::STATUS, "Status " + status + " is not described",
					    responses->fields() | std::views::transform(&Field::name)
					    | std::views::filter([](std::string_view name) { return !name.starts_with("x-"); })));
  return nullptr;
}
// Document -

// Headers +
const std::string_view*
ResponseCheck::header(std::string_view name) {
  _work.add(_response.headers.size());
  const auto found = std::ranges::find_if(_response.headers, [name](const auto& header) { return same(header.first, name); });
  return (found != _response.headers.end()) ? &found->second : nullptr;
}

void
ResponseCheck::headers(const Value& description) {
  const Object* const headers = object(field(&description, "headers").value_or(nullptr));
  if(headers == nullptr) {
    return;
  }
  std::size_t left = std::max(_document.options().max_violations, std::size_t{1});
  for(const Field& described : headers->fields()) {
    _work.add();
    const Value* const required = field(&described.value, "required").value_or(nullptr);
    if(required == nullptr || required->boolean() == nullptr || !*required->boolean() || same(described.name, CONTENT_TYPE)
       || header(described.name) != nullptr) {
      continue;
    }
    _result.differences.push_back({.kind = Difference::Kind::HEADER,
	.message = "Missing required header '" + shorten(described.name) + '\'', .name = shorten(described.name, MAX_NAME)});
    if(--left == 0) {
      return;
    }
  }
}
// Headers -

// Body +
void
ResponseCheck::body(const Value& operation, const Value& description) {
  const std::string_view* const contentType = header(CONTENT_TYPE);
  const std::string_view received = (contentType != nullptr) ? withoutParameters(*contentType) : std::string_view();
  const Value* const schema = (_document.root().find("swagger") != nullptr) ? produced(operation, description, received)
    : content(description, received);
  if(schema != nullptr && isJson(received)) {
    json(*schema);
  }
}

const Value*
ResponseCheck::content(const Value& description, std::string_view received) {
  const std::optional<const Value*> found = field(&description, "content");
  if(found == nullptr) {
    _result.differences.push_back({.kind = Difference::Kind::BODY, .message = "Body is not described for the status " + *_result.status});
    return nullptr;
  }
  const Object* const content = object(found.value_or(nullptr));
  if(content == nullptr || content->fields().empty()) {
    return nullptr;
  }
  std::vector<std::string_view> types;
  for(const Field& type : content->fields()) {
    types.push_back(type.name);
  }
  const std::optional<std::size_t> used = mediaType(types, received);
  return used ? field(&content->fields()[*used].value, "schema").value_or(nullptr) : nullptr;
}

const Value*
ResponseCheck::produced(const Value& operation, const Value& description, std::string_view received) {
  const Value* const schema = field(&description, "schema").value_or(nullptr);
  if(schema == nullptr) {
    return nullptr;
  }
  std::vector<std::string_view> types;
  for(const Value* const part : {&operation, &_document.root()}) {
    const Value* const produces = field(part, "produces").value_or(nullptr);
    if(produces != nullptr && produces->array() != nullptr) {
      for(const Value& type : *produces->array()) {
	if(type.text() != nullptr) {
	  types.push_back(*type.text());
	}
      }
      break;
    }
  }
  return (types.empty() || mediaType(types, received)) ? schema : nullptr;
}

std::optional<std::size_t>
ResponseCheck::mediaType(const std::vector<std::string_view>& described, std::string_view received) {
  bool ignored = false;
  unsigned int best = 0;
  std::optional<std::size_t> res;
  for(std::size_t i = 0 ; i < described.size() && !received.empty() ; ++i) {
    _work.read(described[i]);
    const std::optional<unsigned int> found = precision(described[i], received);
    if(!found) {
      ignored = true;
    } else if(*found > best) {
      best = *found;
      res = i;
    }
  }
  if(!res && !ignored) {
    _result.differences.push_back(undescribed(Difference::Kind::MEDIA_TYPE, received.empty() ? "Missing header 'Content-Type'"
					      : "Media type " + describeType(received, MAX_TEXT) + " is not described", described));
    _result.differences.back().name = describeType(received, MAX_NAME);
  }
  return res;
}

void
ResponseCheck::json(const Value& schema) {
  if(_response.body.size() > _document.options().max_body_size) {
    _result.complete = false;
    return;
  }
  anch::json::MappingOptions options; // not the default ones, which the application can change
  options.deserialize_max_discard_char = -1;
  options.deserialize_replace_lone_surrogates = true; // they are valid JSON
  options.max_depth = std::max(_document.options().max_depth, std::size_t{1});
  Value value;
  try {
    value = anch::json::parse(_response.body, options);
  } catch(const anch::json::MappingError& error) {
    if(error.getErrorCode() == anch::json::ErrorCode::INVALID_FORMAT) {
      _result.differences.push_back({.kind = Difference::Kind::JSON,
	  .message = shorten(std::string("Body is not a JSON document: ") + error.what(), MAX_MESSAGE)});
    } else { // too many arrays and objects inside one another
      _result.complete = false;
    }
    return;
  }
  Validation validation = Evaluation(_document, Direction::RESPONSE, _work).validate(schema, value);
  for(Violation& violation : validation.violations) {
    _result.differences.push_back({.kind = Difference::Kind::SCHEMA, .message = std::move(violation.message),
	.path = std::move(violation.path), .keyword = std::move(violation.keyword)});
  }
  _result.complete = validation.complete;
}
// Body -
// Methods -
