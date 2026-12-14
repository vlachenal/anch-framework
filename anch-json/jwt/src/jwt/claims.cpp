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
#include "jwt/claims.hpp"

#include <string>

#include "json/lexer.hpp"
#include "json/mappingError.hpp"

using anch::jwt::Audience;
using anch::jwt::detail::AudienceMapper;


const anch::json::MappingOptions&
anch::jwt::detail::claimsOptions() noexcept {
  static const anch::json::MappingOptions options = []() {
    anch::json::MappingOptions opts;
    opts.serialize_empty_col = false;
    opts.serialize_null = false;
    opts.prettify_nbs = 0;
    opts.deserialize_ignore_unknown_field = true;
    opts.deserialize_max_discard_char = -1; // Spaces between values are valid JSON (the token size is limited)
    return opts;
  }();
  return options;
}


// Audience mapper +
AudienceMapper::AudienceMapper(): anch::json::GenericMapper<AudienceMapper, Audience>() {
  // Nothing to do
}

AudienceMapper::~AudienceMapper() {
  // Nothing to do
}

void
AudienceMapper::serializeValue(const Audience& value, anch::json::WriterContext& context) const {
  if(value.values.size() == 1) {
    context.writeString(value.values.front());
    return;
  }
  context.beginArray();
  for(const std::string& item : value.values) {
    context.next();
    context.writeString(item);
  }
  context.endArray();
}

bool
AudienceMapper::deserializeValue(Audience& value, anch::json::ReaderContext& context) const {
  const char current = context.discard();
  context.back();
  value.values.clear();
  if(current != anch::json::ARRAY_BEGIN) {
    std::string item;
    if(!anch::json::lexString(item, context)) {
      return false;
    }
    value.values.push_back(std::move(item));
    return true;
  }
  return anch::json::lexArray([&value](anch::json::ReaderContext& ctx) {
    std::string item;
    if(!anch::json::lexString(item, ctx)) {
      throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, ctx, "Audience can not be null");
    }
    value.values.push_back(std::move(item));
    return true;
  }, context);
}
// Audience mapper -
