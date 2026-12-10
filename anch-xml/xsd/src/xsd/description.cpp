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
#include "xsd/description.hpp"

using anch::xsd::QName;
using anch::xsd::SimpleDescription;
using anch::xsd::SimpleKind;
using anch::xsd::SimpleType;
using anch::xsd::TypeRef;

void
SimpleDescription::addPattern(const std::string& pattern) {
  if(facets.patterns.empty()) {
    facets.patterns.push_back(pattern);
  } else {
    patterns.push_back(pattern);
  }
}

void
SimpleDescription::minLength(std::size_t value) {
  if(kind == SimpleKind::STRING) {
    facets.minLength = value;
  } else {
    note("minLength " + std::to_string(value));
  }
}

void
SimpleDescription::maxLength(std::size_t value) {
  if(kind == SimpleKind::STRING) {
    facets.maxLength = value;
  } else {
    note("maxLength " + std::to_string(value));
  }
}

void
SimpleDescription::length(std::size_t value) {
  if(kind == SimpleKind::STRING) {
    facets.length = value;
  } else {
    note("length " + std::to_string(value));
  }
}

void
SimpleDescription::pattern(const std::string& source, bool xsd) {
  if(xsd) {
    addPattern(source);
  } else {
    note("pattern (ECMAScript) '" + source + "'");
  }
}

void
SimpleDescription::allowed(std::vector<std::string> values) {
  if(kind == SimpleKind::BOOLEAN) {
    note("allowed values");
  } else {
    facets.enumeration = std::move(values);
  }
}

void
SimpleDescription::totalDigits(std::size_t value) {
  if(kind == SimpleKind::DECIMAL) {
    facets.totalDigits = value;
  } else {
    note("totalDigits " + std::to_string(value));
  }
}

void
SimpleDescription::fractionDigits(std::size_t value) {
  if(kind == SimpleKind::DECIMAL) {
    facets.fractionDigits = value;
  } else {
    note("fractionDigits " + std::to_string(value));
  }
}

void
SimpleDescription::format(const std::string& name) {
  if(kind == SimpleKind::STRING && name == "uuid") {
    addPattern(std::string(anch::xsd::detail::UUID_PATTERN));
  } else {
    note("format '" + name + "'");
  }
}

void
SimpleDescription::note(std::string note) {
  notes.push_back(std::move(note));
}

void
SimpleDescription::bound(const std::optional<std::string>& text, bool exclusive, bool minimum,
			 std::string description) {
  if(!text) {
    note(std::move(description));
    return;
  }
  if(minimum) {
    (exclusive ? facets.minExclusive : facets.minInclusive) = *text;
  } else {
    (exclusive ? facets.maxExclusive : facets.maxInclusive) = *text;
  }
}

TypeRef
SimpleDescription::build() const {
  TypeRef type;
  type.name = QName{std::string(anch::xsd::XS_URI), builtin};
  if(!facets.empty()) {
    auto restriction = std::make_shared<SimpleType>();
    restriction->base = std::move(type);
    restriction->facets = facets;
    type = TypeRef();
    type.simple = std::move(restriction);
  }
  for(const std::string& pattern : patterns) {
    auto restriction = std::make_shared<SimpleType>();
    restriction->base = std::move(type);
    restriction->facets.patterns.push_back(pattern);
    type = TypeRef();
    type.simple = std::move(restriction);
  }
  return type;
}
