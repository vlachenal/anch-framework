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
#include "json/fieldName.hpp"

#include <sstream>

#include "json/constants.hpp"
#include "json/mappingOptions.hpp"
#include "json/writerContext.hpp"

using anch::json::FieldName;


// Constructors +
FieldName::FieldName(std::string_view name): _name(name), _prefix() {
  // Escaped once, by the writer context which writes the other strings (options do not change escaping)
  std::ostringstream out;
  {
    anch::json::WriterContext context(out, anch::json::MappingOptions());
    context.writeString(name);
    context.write(anch::json::FIELD_VALUE_SEPARATOR);
  }
  _prefix = std::move(out).str();
}
// Constructors -
