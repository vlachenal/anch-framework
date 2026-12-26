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

// Core schema of YAML 1.2: types of the plain scalars (internal to anch-yaml)

#include <string>
#include <string_view>

#include "yaml/readerContext.hpp"

namespace anch::yaml::detail {

  /*!
   * \brief Value of a scalar
   */
  struct Value {
    /*! Type: \c VNULL , \c TRUE , \c FALSE , \c NUMBER or \c STRING */
    anch::yaml::EventType type = anch::yaml::EventType::VNULL;
    /*! Text of a string ; JSON text of a number, or \c .inf , \c -.inf , \c .nan ; empty for the other types. Text of
     * the document for all the types with the option \c raw_scalars . */
    std::string_view text = "";
    /*! The text is in a buffer: it is valid until the next scalar */
    bool copied = false;
    /*! The number has neither fraction nor exponent */
    bool integer = false;
  };

  /*!
   * Get the value of a plain scalar
   *
   * \param text the text of the scalar
   * \param buffer the buffer used when the text of a number is not its JSON text
   * \param value the value: its text is \c text (not \c copied ) or is in \c buffer ( \c copied )
   */
  void resolve(std::string_view text, std::string& buffer, anch::yaml::detail::Value& value);

  /*!
   * Convert a value to the name of a field, as ECMAScript does ( \c String() ), except that integers keep all their
   * digits and that null is an empty name
   *
   * \param value the value
   * \param buffer the buffer used when the name of a number is not its text
   *
   * \return the name: a string, which is the text of the value or which is in \c buffer ( \c copied )
   */
  anch::yaml::detail::Value fieldName(const anch::yaml::detail::Value& value, std::string& buffer);

}  // anch::yaml::detail
