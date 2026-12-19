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
#pragma once

#include "anch-json-export.hpp"

#include <string>
#include <string_view>

namespace anch::json {

  /*!
   * \brief JSON field name prepared for writing
   *
   * The name is escaped and quoted once, with the field/value separator ( \c "name": ): fields of described
   * objects are written without escaping their names again ( \ref WriterContext::writeField ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_JSON_EXPORT FieldName {

    // Attributes +
  private:
    /*! Field name */
    std::string _name;

    /*! Escaped and quoted field name followed by the field/value separator */
    std::string _prefix;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref FieldName constructor
     *
     * \param name the field name
     */
    explicit FieldName(std::string_view name);
    // Constructors -

    // Accessors +
  public:
    /*!
     * Field name getter
     *
     * \return the field name (not escaped)
     */
    const std::string& name() const noexcept;

    /*!
     * JSON prefix getter
     *
     * \return the escaped and quoted field name followed by ':' ( \c "name": )
     */
    std::string_view prefix() const noexcept;
    // Accessors -

  };

}

#include "json/impl/fieldName.hpp"
