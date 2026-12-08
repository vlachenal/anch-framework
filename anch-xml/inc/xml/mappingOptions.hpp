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

#include "anch-xml-export.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace anch::xml {

  /*!
   * \brief XML mapping options: writing and reading (limits)
   *
   * Options have the same names as the anch-json ones ( \c anch::json::MappingOptions ) when they have the same
   * meaning.
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  struct ANCH_XML_EXPORT MappingOptions {
    // Serialization +
    /*! Indentation number of spaces ( \c 0 : no indentation). Elements which contain text are written on one line.
     * Default to \c 0 */
    uint16_t prettify_nbs = 0;
    /*! Write the XML declaration ( \c &lt;?xml version="1.0" encoding="UTF-8"?> ) before the root element of the
     * objects. Default to \c true */
    bool serialize_declaration = true;
    /*! Check the constraints of the fields (anch-val) when objects are written. Default to \c false */
    bool serialize_check_constraints = false;
    // Serialization -

    // Objects mapping +
    /*! Name of the root element of collections, maps and fluxes of objects (in the namespace of the objects
     * element). Default to \c items */
    std::string collection_name = "items";
    // Objects mapping -

    // Deserialization +
    /*! Maximum number of bytes read from the input stream before raising an error
     * ( \c PAYLOAD_TOO_LARGE ). Use \c 0 value for unlimited payload. Default to \c 0 */
    std::size_t max_payload = 0;
    /*! Maximum nesting depth of elements (root element is level \c 1 ) before raising an error
     * ( \c POTENTIAL_OVERFLOW ). Use \c 0 value for unlimited depth. Default to \c 512 */
    std::size_t max_depth = 512;
    /*! Maximum size of a name (element, attribute, prefix), in bytes. Use \c 0 value for unlimited names. Default to
     * \c 1024 */
    std::size_t max_name_size = 1024;
    /*! Maximum number of attributes of an element (namespace declarations included). Use \c 0 value for unlimited
     * attributes. Default to \c 256 */
    std::size_t max_attributes = 256;
    /*! Maximum size of a text (attribute value, or text between two tags), in bytes. Use \c 0 value for unlimited
     * texts (the length of a field is limited by its \c maxLength constraint). Default to \c 0 */
    std::size_t max_text_size = 0;
    /*! Check the constraints of the fields (anch-val, required fields) when objects are read. Default to \c true */
    bool deserialize_check_constraints = true;
    /*! Ignore the unknown elements and attributes when objects are read, instead of raising an error
     * ( \c UNEXPECTED_FIELD ). Default to \c false */
    bool deserialize_ignore_unknown_field = false;
    /*! Input buffer size. Default to \c 4096 */
    std::size_t buffer_size = 4096;
    /*! Report comments and processing instructions ( \ref anch::xml::Reader and \ref anch::xml::ReaderContext
     * events), which are skipped otherwise. Default to \c false */
    bool read_comments = false;
    /*! Keep the indentation when a DOM is parsed ( \ref anch::xml::dom::parse ): texts which contain white spaces
     * only, in the elements which have other children and no other text. Default to \c false */
    bool dom_whitespace = false;
    // Deserialization -
  };

  /*! Default mapping options. It is not a constant so it can be changed in your application initialization. */
  extern ANCH_XML_EXPORT MappingOptions DEFAULT_MAPPING_OPTIONS;

}  // anch::xml
