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
#include "codec/mediaType.hpp"

#include "convert.hpp"

#include <algorithm>
#include <functional>

using anch::codec::MediaType;

namespace {

  constexpr char
  lower(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  }

  std::string
  toLower(std::string_view value) {
    std::string res(value);
    std::transform(res.begin(), res.end(), res.begin(), lower);
    return res;
  }

  std::string_view
  trim(std::string_view value) noexcept {
    const std::size_t first = value.find_first_not_of(" \t");
    if(first == std::string_view::npos) {
      return std::string_view();
    }
    const std::size_t last = value.find_last_not_of(" \t");
    return value.substr(first, last - first + 1);
  }

  // RFC 9110 token
  bool
  isToken(std::string_view value) noexcept {
    if(value.empty()) {
      return false;
    }
    for(char c : value) {
      const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
      if(!alnum && std::string_view("!#$%&'*+-.^_`|~").find(c) == std::string_view::npos) {
	return false;
      }
    }
    return true;
  }

  // Parts of a value separated by a character outside quoted strings (read one by one, without copy)
  class Parts {

    // Attributes +
  private:
    // Characters which have not been read yet
    std::string_view _rest;

    // Parts separator
    char _separator;

    // Every part has been read
    bool _end;
    // Attributes -

    // Constructors +
  public:
    Parts(std::string_view value, char separator) noexcept: _rest(value), _separator(separator), _end(false) {
      // Nothing to do
    }
    // Constructors -

    // Methods +
  public:
    // Get the next part: false when every part has been read (a value has at least one part, maybe empty)
    bool
    next(std::string_view& part) noexcept {
      if(_end) {
	return false;
      }
      bool quoted = false;
      for(std::size_t i = 0 ; i < _rest.size() ; ++i) {
	const char c = _rest[i];
	if(quoted && c == '\\') {
	  ++i;
	} else if(c == '"') {
	  quoted = !quoted;
	} else if(!quoted && c == _separator) {
	  part = _rest.substr(0, i);
	  _rest.remove_prefix(i + 1);
	  return true;
	}
      }
      part = _rest;
      _end = true;
      return true;
    }
    // Methods -

  };

  // Parameter value: token or quoted string
  std::optional<std::string>
  parseValue(std::string_view value) {
    if(value.size() >= 2 && value.front() == '"' && value.back() == '"') {
      std::string res;
      for(std::size_t i = 1 ; i + 1 < value.size() ; ++i) {
	if(value[i] == '\\' && i + 2 < value.size()) {
	  ++i;
	}
	res += value[i];
      }
      return res;
    }
    if(!isToken(value)) {
      return std::nullopt;
    }
    return std::string(value);
  }

  // RFC 9110 qvalue: 0[.ddd] or 1[.000]
  std::optional<double>
  parseQuality(std::string_view value) {
    if(value.empty() || value.size() > 5 || (value[0] != '0' && value[0] != '1')
       || (value.size() > 1 && value[1] != '.')) {
      return std::nullopt;
    }
    std::expected<double, std::errc> res = anch::tryConvert<double>(value);
    if(!res || *res > 1.0) {
      return std::nullopt;
    }
    return *res;
  }

}

MediaType::MediaType(std::string_view type, std::string_view subtype):
  _type(toLower(type)),
  _subtype(toLower(subtype)),
  _parameters(),
  _quality(1.0) {
  // Nothing to do
}

std::optional<MediaType>
MediaType::parse(std::string_view value) {
  return parseType(value, NULL);
}

std::optional<MediaType>
MediaType::parseType(std::string_view value, std::optional<std::string>* quality) {
  Parts parts(value, ';');
  std::string_view part;
  parts.next(part);
  std::string_view essence = trim(part);
  const std::size_t slash = essence.find('/');
  if(slash == std::string_view::npos) {
    return std::nullopt;
  }
  std::string_view type = essence.substr(0, slash);
  std::string_view subtype = essence.substr(slash + 1);
  if(!isToken(type) || !isToken(subtype) || (type == "*" && subtype != "*")) {
    return std::nullopt;
  }
  MediaType res(type, subtype);
  while(parts.next(part)) {
    std::string_view param = trim(part);
    if(param.empty()) {
      continue;
    }
    const std::size_t equal = param.find('=');
    if(equal == std::string_view::npos || !isToken(param.substr(0, equal))) {
      return std::nullopt;
    }
    std::optional<std::string> paramValue = parseValue(param.substr(equal + 1));
    if(!paramValue) {
      return std::nullopt;
    }
    std::string name = toLower(param.substr(0, equal));
    if(quality != NULL && name == "q") {
      *quality = std::move(paramValue); // the last one is kept, as other parameters
    } else {
      res._parameters[std::move(name)] = std::move(*paramValue);
    }
  }
  return res;
}

std::vector<MediaType>
MediaType::parseAccept(std::string_view value) {
  std::vector<MediaType> res;
  res.reserve(static_cast<std::size_t>(std::ranges::count(value, ',')) + 1);
  Parts ranges(value, ',');
  std::string_view range;
  while(ranges.next(range)) {
    if(trim(range).empty()) {
      continue;
    }
    std::optional<std::string> quality;
    std::optional<MediaType> mediaType = parseType(range, &quality);
    if(!mediaType) {
      continue;
    }
    if(quality) {
      std::optional<double> q = parseQuality(*quality);
      if(!q) {
	continue;
      }
      mediaType->_quality = *q;
    }
    res.push_back(std::move(*mediaType));
  }
  // Media ranges are usually sent by decreasing quality: no sort (std::stable_sort allocates a buffer)
  if(!std::ranges::is_sorted(res, std::ranges::greater(), &MediaType::_quality)) {
    std::ranges::stable_sort(res, std::ranges::greater(), &MediaType::_quality);
  }
  return res;
}

bool
MediaType::includes(const MediaType& other) const noexcept {
  if(_type == "*") {
    return true;
  }
  if(_type != other._type) {
    return false;
  }
  return _subtype == "*" || _subtype == other._subtype;
}

int
MediaType::specificity() const noexcept {
  if(_type == "*") {
    return 0;
  }
  return _subtype == "*" ? 1 : 2;
}

std::string
MediaType::essence() const {
  return _type + '/' + _subtype;
}

std::string
MediaType::toString() const {
  std::string res = essence();
  for(const auto& [name, value] : _parameters) {
    res += ';';
    res += name;
    res += '=';
    if(isToken(value)) {
      res += value;
    } else {
      res += '"';
      for(char c : value) {
	if(c == '"' || c == '\\') {
	  res += '\\';
	}
	res += c;
      }
      res += '"';
    }
  }
  return res;
}

bool
MediaType::operator==(const MediaType& other) const noexcept {
  return _type == other._type && _subtype == other._subtype && _parameters == other._parameters;
}

const std::string&
MediaType::getType() const noexcept {
  return _type;
}

const std::string&
MediaType::getSubtype() const noexcept {
  return _subtype;
}

const std::map<std::string, std::string>&
MediaType::getParameters() const noexcept {
  return _parameters;
}

std::optional<std::string_view>
MediaType::getParameter(std::string_view name) const {
  auto iter = _parameters.find(std::string(name));
  if(iter == _parameters.end()) {
    return std::nullopt;
  }
  return std::string_view(iter->second);
}

void
MediaType::setParameter(std::string_view name, std::string_view value) {
  _parameters[toLower(name)] = std::string(value);
}

double
MediaType::getQuality() const noexcept {
  return _quality;
}

std::optional<std::size_t>
anch::codec::negotiate(const std::vector<MediaType>& accept, const std::vector<MediaType>& available) {
  if(available.empty()) {
    return std::nullopt;
  }
  if(accept.empty()) {
    return 0;
  }
  std::optional<std::size_t> selected;
  double selectedQuality = 0.0;
  for(std::size_t i = 0 ; i < available.size() ; ++i) {
    // Quality of the most specific media range which includes this media type
    int specificity = -1;
    double quality = 0.0;
    for(const MediaType& range : accept) {
      if(range.includes(available[i]) && range.specificity() > specificity) {
	specificity = range.specificity();
	quality = range.getQuality();
      }
    }
    if(quality > selectedQuality) {
      selected = i;
      selectedQuality = quality;
    }
  }
  return selected;
}
