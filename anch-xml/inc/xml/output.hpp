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

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "xml/mappingOptions.hpp"
#include "xml/writerContext.hpp"

namespace anch::xml::detail {

  /*!
   * \brief Output of the objects mapping: writer context with namespace declarations
   *
   * Elements are written in their namespace with default namespace declarations ( \c xmlns ) when the namespace
   * changes ; attributes with a namespace get a prefix ( \c ns1 , ...), declared on their element.
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT Output {

    /*!
     * \brief Namespace declaration in scope
     */
    struct Binding {
      /*! Prefix (empty for the default namespace) */
      std::string prefix;
      /*! Namespace URI */
      std::string uri;
    };

    // Attributes +
  private:
    /*! Writer context */
    anch::xml::WriterContext _writer;
    /*! Options */
    const anch::xml::MappingOptions& _options;
    /*! Namespace declarations in scope */
    std::vector<Binding> _bindings;
    /*! Number of declarations in scope at the start of each open element */
    std::vector<std::size_t> _starts;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Output constructor
     *
     * \param output the output stream
     * \param options the options
     */
    Output(std::ostream& output, const anch::xml::MappingOptions& options);
    // Constructors -

    // Methods +
  public:
    /*!
     * Options getter
     *
     * \return the options
     */
    const anch::xml::MappingOptions& options() const noexcept;

    /*!
     * Write the XML declaration
     */
    void declaration();

    /*!
     * Start an element
     *
     * \param local the local name
     * \param uri the namespace URI
     */
    void startElement(std::string_view local, std::string_view uri);

    /*!
     * Write an attribute of the current element
     *
     * \param local the local name
     * \param uri the namespace URI (empty for an attribute without namespace)
     * \param value the value
     */
    void attribute(std::string_view local, std::string_view uri, std::string_view value);

    /*!
     * Write a text
     *
     * \param value the text
     */
    void text(std::string_view value);

    /*!
     * End the current element
     */
    void endElement();
    // Methods -

  private:
    /*!
     * Namespace URI of a prefix
     *
     * \param prefix the prefix
     *
     * \return the URI, empty when the prefix is not bound
     */
    std::string_view lookup(std::string_view prefix) const noexcept;
  };

}  // anch::xml::detail
