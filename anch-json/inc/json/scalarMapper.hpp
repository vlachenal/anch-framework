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
#pragma once

#include <stdexcept>
#include <string>

#include "mapping.hpp"

#include "json/genericMapper.hpp"
#include "json/lexer.hpp"
#include "json/mappingError.hpp"

namespace anch::json {

  template<typename T>
  class Factory;

  /*!
   * \brief JSON mapper of value types mapped by \c anch::ScalarMapping : JSON strings
   *
   * \tparam T the value type
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  template<anch::MappedScalar T>
  class ScalarMapper: public anch::json::GenericMapper<ScalarMapper<T>, T> {
    friend class anch::json::Factory<T>;

    // Constructors +
  private:
    /*!
     * \ref ScalarMapper default constructor
     */
    ScalarMapper() = default;

  public:
    ScalarMapper(const ScalarMapper&) = delete;

    ScalarMapper(ScalarMapper&&) = delete;
    // Constructors -

    // Destructor +
  private:
    /*!
     * \ref ScalarMapper destructor
     */
    virtual ~ScalarMapper() = default;
    // Destructor -

    // Methods +
  public:
    /*!
     * Serialize a value (JSON string)
     *
     * \param value the value
     * \param context the writer context
     *
     * \throw anch::json::MappingError when the value has no text
     */
    void serializeValue(const T& value, anch::json::WriterContext& context) const;

    /*!
     * Deserialize a value (JSON string)
     *
     * \param value the value
     * \param context the reader context
     *
     * \return \c false when value is \c null
     *
     * \throw anch::json::MappingError when the text is not a value of \c T
     */
    bool deserializeValue(T& value, anch::json::ReaderContext& context) const;
    // Methods -

  };

}  // anch::json

namespace anch::json {

  template<anch::MappedScalar T>
  void
  ScalarMapper<T>::serializeValue(const T& value, anch::json::WriterContext& context) const {
    std::string text;
    try {
      text = anch::scalarToString(value);
    } catch(const std::invalid_argument& error) {
      throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, error.what());
    }
    context.writeString(text);
  }

  template<anch::MappedScalar T>
  bool
  ScalarMapper<T>::deserializeValue(T& value, anch::json::ReaderContext& context) const {
    std::string text;
    if(!anch::json::lexString(text, context)) {
      return false;
    }
    try {
      value = anch::scalarFromString<T>(text);
    } catch(const std::invalid_argument& error) {
      throw anch::json::MappingError(anch::json::ErrorCode::INVALID_FORMAT, context, error.what());
    }
    return true;
  }

}  // anch::json
