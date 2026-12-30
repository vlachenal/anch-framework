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
#include "yaml/detail/directives.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

using anch::yaml::ErrorCode;
using anch::yaml::detail::Directives;
using anch::yaml::detail::Tag;

namespace {

  /*! Prefix of the tags of the core schema */
  constexpr std::string_view CORE = "tag:yaml.org,2002:";

  /*! Tags of the core schema, without their prefix */
  constexpr std::array<std::pair<std::string_view, Tag>, 7> TAGS = {{
      {"str", Tag::STR},
      {"int", Tag::INT},
      {"float", Tag::FLOAT},
      {"bool", Tag::BOOL},
      {"null", Tag::NUL},
      {"map", Tag::MAP},
      {"seq", Tag::SEQ}
    }};

  /*! Size of the longest tag of the core schema */
  constexpr std::size_t MAX_SIZE = CORE.size() + 5;

  /*!
   * Check the characters of a text
   */
  bool
  isAll(std::string_view text, unsigned classes) noexcept {
    return std::ranges::all_of(text, [classes](char c) { return anch::yaml::detail::is(c, classes); });
  }

  /*!
   * Handle of a tag: '!', '!!' or '!name!'
   */
  bool
  isHandle(std::string_view handle) noexcept {
    return handle == "!"
      || (handle.size() > 1 && handle.front() == '!' && handle.back() == '!'
	  && isAll(handle.substr(1, handle.size() - 2), anch::yaml::detail::WORD));
  }

  /*!
   * Number of a version
   */
  bool
  isNumber(std::string_view text) noexcept {
    return !text.empty() && std::ranges::all_of(text, anch::yaml::detail::isDigit);
  }

}

// Constructors +
Directives::Directives(anch::yaml::detail::Scanner& scanner, const anch::yaml::MappingOptions& options):
  _scanner(scanner), _options(options), _prefixes(), _version(false) {
  // Nothing to do
}
// Constructors -

// Directives +
void
Directives::read() {
  const std::size_t offset = _scanner.offset();
  const std::string_view name = word();
  if(name == "%YAML") {
    readVersion(word(), offset);
  } else if(name == "%TAG") {
    const std::string_view handle = word();
    readPrefix(handle, word(), offset);
  } else {
    _scanner.skipLine();
  }
  _scanner.checkLineEnd("a directive");
}

std::string_view
Directives::word() noexcept {
  _scanner.skipBlanks();
  const char* const begin = _scanner.current();
  if(_scanner.peek() == '#') { // comment
    return std::string_view();
  }
  const char* iter = begin;
  while(iter != _scanner.end() && !is(*iter, BLANK | BREAK)) {
    ++iter;
  }
  _scanner.move(iter);
  return std::string_view(begin, iter);
}

void
Directives::readVersion(std::string_view version, std::size_t offset) {
  const std::size_t dot = std::min(version.find('.'), version.size());
  const std::string_view major = version.substr(0, dot);
  if(!isNumber(major) || dot == version.size() || !isNumber(version.substr(dot + 1))) {
    _scanner.fail("invalid %YAML directive", offset);
  }
  if(_version) {
    _scanner.fail("%YAML directive is repeated", offset);
  }
  if(major != "1" || (version == "1.1" && !_options.accept_version_1_1)) {
    _scanner.fail("YAML version " + quote(version) + " is not supported", offset, ErrorCode::UNSUPPORTED);
  }
  _version = true;
}

void
Directives::readPrefix(std::string_view handle, std::string_view prefix, std::size_t offset) {
  if(!isHandle(handle) || prefix.empty() || is(prefix.front(), FLOW) || !isAll(prefix, URI)) {
    _scanner.fail("invalid %TAG directive", offset);
  }
  if(!_prefixes.emplace(handle, prefix).second) {
    _scanner.fail("%TAG directive of the handle " + quote(handle) + " is repeated", offset);
  }
}

void
Directives::clear() noexcept {
  _prefixes.clear();
  _version = false;
}
// Directives -

// Tags +
Tag
Directives::tag() {
  const std::size_t offset = _scanner.offset();
  const char* const begin = _scanner.current();
  const char* const end = _scanner.end();
  const char* iter = begin + 1; // '!'
  if(iter != end && *iter == '<') { // verbatim tag
    const char* const uri = ++iter;
    while(iter != end && is(*iter, URI)) {
      ++iter;
    }
    const std::string_view suffix(uri, iter);
    if(iter == end || *iter != '>' || suffix.empty() || suffix == "!") {
      _scanner.fail("invalid verbatim tag", offset);
    }
    _scanner.move(iter + 1);
    return resolve(std::string_view(), suffix, offset);
  }
  const char* suffix = iter; // after the handle
  while(iter != end && is(*iter, URI) && !is(*iter, FLOW)) {
    ++iter;
    if(iter[-1] == '!') {
      suffix = iter;
    }
  }
  _scanner.move(iter);
  if(iter == begin + 1) {
    return Tag::NON_SPECIFIC;
  }
  const std::string_view handle(begin, suffix);
  if(suffix == iter || !isHandle(handle)) {
    _scanner.fail("invalid tag " + quote(std::string_view(begin, iter)), offset);
  }
  return resolve(prefix(handle, offset), std::string_view(suffix, iter), offset);
}

std::string_view
Directives::prefix(std::string_view handle, std::size_t offset) const {
  const auto iter = _prefixes.find(handle);
  if(iter != _prefixes.end()) {
    return iter->second;
  }
  if(handle == "!!") {
    return CORE;
  }
  if(handle != "!") {
    _scanner.fail("tag handle " + quote(handle) + " is not declared", offset);
  }
  return handle;
}

Tag
Directives::resolve(std::string_view prefix, std::string_view suffix, std::size_t offset) const {
  // Escape sequences +
  std::string decoded;
  if(suffix.contains('%')) {
    for(std::size_t i = 0 ; i < suffix.size() ; ++i) {
      if(suffix[i] != '%') {
	decoded += suffix[i];
	continue;
      }
      const int high = (i + 1 < suffix.size()) ? hexValue(suffix[i + 1]) : -1;
      const int low = (i + 2 < suffix.size()) ? hexValue(suffix[i + 2]) : -1;
      if(high < 0 || low < 0) {
	_scanner.fail("invalid escape sequence in a tag", offset);
      }
      decoded += static_cast<char>(high * 16 + low);
      i += 2;
    }
    suffix = decoded;
  }
  // Escape sequences -
  // The size is checked first: a long prefix is not copied for each tag
  std::string text;
  if(prefix != CORE) {
    if(prefix.size() + suffix.size() > MAX_SIZE) {
      return Tag::OTHER;
    }
    text.append(prefix).append(suffix);
    if(!text.starts_with(CORE)) {
      return Tag::OTHER;
    }
    suffix = std::string_view(text).substr(CORE.size());
  }
  const auto iter = std::ranges::find(TAGS, suffix, &std::pair<std::string_view, Tag>::first);
  return iter == TAGS.end() ? Tag::OTHER : iter->second;
}
// Tags -
