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

#include "anch-yaml-export.hpp"

#include <cstddef>

namespace anch::yaml {

  /*!
   * \brief YAML mapping options: reading (limits, texts of the scalars)
   *
   * Options have the same names as the anch-json ones ( \c anch::json::MappingOptions ) when they have the same
   * meaning.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  struct ANCH_YAML_EXPORT MappingOptions {

    // Deserialization +
    /*! Maximum size of the input, in bytes, before raising an error ( \c PAYLOAD_TOO_LARGE ). Use \c 0 value for
     * unlimited payload. Default to \c 0 */
    std::size_t max_payload = 0;

    /*! Maximum nesting depth of objects and arrays, the ones given by aliases included (root object or array is level
     * \c 1 ), before raising an error ( \c POTENTIAL_OVERFLOW ). Use \c 0 value for unlimited depth. Default to
     * \c 512 */
    std::size_t max_depth = 512;

    /*! Maximum number of events and characters given by the aliases of the whole input before raising an error
     * ( \c POTENTIAL_OVERFLOW ): aliases of nodes which contain aliases describe huge values with a small text
     * ("billion laughs" attack). Use \c 0 value for unlimited aliases. Default to \c 16777216 (16 Mi) */
    std::size_t max_alias_expansion = 16 * 1024 * 1024;

    /*! Accept the documents declared as YAML 1.1 ( \c \%YAML \c 1.1 directive). They are read with the rules of
     * YAML 1.2, as the specification asks: \c yes , \c on or \c 010 do not have the value that a YAML 1.1 reader gives
     * them. Use \c false to refuse these documents ( \c UNSUPPORTED ). Default to \c true */
    bool accept_version_1_1 = true;

    /*! Give the scalars as they are written in the document instead of their JSON text: numbers ( \c 007 , \c 0x1F ),
     * booleans ( \c True ), null values ( \c ~ ) and names of the fields ( \c 1.50 ). Events have the same types, and
     * the names are compared as they are written to find the duplicated fields. The conversion to JSON ignores this
     * option. Default to \c false */
    bool raw_scalars = false;

    /*! Size of the first read of an input stream, the next ones are larger. Default to \c 65536 */
    std::size_t buffer_size = 65536;
    // Deserialization -

  };

  /*! Default mapping options. It is not a constant so it can be changed in your application initialization. */
  extern ANCH_YAML_EXPORT MappingOptions DEFAULT_MAPPING_OPTIONS;

}  // anch::yaml
