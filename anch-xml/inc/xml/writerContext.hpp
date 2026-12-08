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
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "xml/mappingError.hpp"
#include "xml/mappingOptions.hpp"

namespace anch::xml {

  /*!
   * \brief XML 1.0 writer
   *
   * Elements, attributes and texts are written in document order; texts and attribute values are escaped. Names
   * are qualified names ( \c prefix:local ): their prefixes are declared with \ref namespaceDeclaration . An element
   * without content is written as an empty element ( \c &lt;a/&gt; ).\n
   * Names which are not XML names, texts and values which are not valid UTF-8 or contain characters which XML does
   * not allow (control characters, ...) are refused ( \ref anch::xml::MappingError with \c INVALID_FORMAT ).
   *
   * \snippet{trimleft} anch-xml/examples/xml.cpp writer
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT WriterContext {

    /*!
     * \brief Open element
     */
    struct Element {
      /*! Qualified name */
      std::string name;
      /*! The element has child elements */
      bool children;
      /*! The element has text */
      bool text;
    };

    // Attributes +
  private:
    /*! Output stream */
    std::ostream& _output;
    /*! Options */
    anch::xml::MappingOptions _options;
    /*! Open elements */
    std::vector<Element> _elements;
    /*! The start tag of the current element is not closed (attributes can be written) */
    bool _open;
    /*! Something has been written */
    bool _started;
    /*! The root element has been closed */
    bool _done;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref WriterContext constructor
     *
     * \param output the output stream
     * \param options the options (indentation)
     */
    WriterContext(std::ostream& output, const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

    WriterContext(const WriterContext&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Write the XML declaration ( \c &lt;?xml \c version="1.0" \c encoding="UTF-8"?&gt; ), before the root element
     *
     * \throw std::logic_error after the start of the document
     */
    void declaration();

    /*!
     * Start an element
     *
     * \param name the qualified name
     *
     * \throw anch::xml::MappingError on invalid name
     * \throw std::logic_error after the root element
     */
    void startElement(std::string_view name);

    /*!
     * Declare a namespace on the current element (before its content)
     *
     * \param prefix the prefix (empty for the default namespace)
     * \param uri the namespace URI
     *
     * \throw anch::xml::MappingError on invalid prefix or URI
     * \throw std::logic_error after the content of the element
     */
    void namespaceDeclaration(std::string_view prefix, std::string_view uri);

    /*!
     * Write an attribute of the current element (before its content)
     *
     * \param name the qualified name
     * \param value the value
     *
     * \throw anch::xml::MappingError on invalid name or value
     * \throw std::logic_error after the content of the element
     */
    void attribute(std::string_view name, std::string_view value);

    /*!
     * Write text in the current element
     *
     * \param value the text
     *
     * \throw anch::xml::MappingError on invalid text
     * \throw std::logic_error outside of an element
     */
    void text(std::string_view value);

    /*!
     * Write text in a CDATA section ( \c ]]> is split in two sections ; carriage returns are written as is and read
     * as line feeds)
     *
     * \param value the text
     *
     * \throw anch::xml::MappingError on invalid text
     * \throw std::logic_error outside of an element
     */
    void cdata(std::string_view value);

    /*!
     * Write a comment (in an element, before or after the root element)
     *
     * \param value the comment content
     *
     * \throw anch::xml::MappingError invalid characters, \c -- or final \c -
     */
    void comment(std::string_view value);

    /*!
     * Write a processing instruction (in an element, before or after the root element)
     *
     * \param target the target (a name without colon, not \c xml )
     * \param data the data (no leading white space)
     *
     * \throw anch::xml::MappingError invalid target, characters or \c ?> in the data
     */
    void processingInstruction(std::string_view target, std::string_view data = {});

    /*!
     * End the current element
     *
     * \throw std::logic_error without open element
     */
    void endElement();

    /*!
     * End the open elements
     */
    void end();
    // Methods -

    // Accessors +
  public:
    /*!
     * Depth getter
     *
     * \return the number of open elements
     */
    std::size_t depth() const noexcept;
    // Accessors -

  private:
    /*!
     * Close the current start tag
     */
    void closeTag();

    /*!
     * Start a comment or a processing instruction: close the current start tag, write the indentation
     */
    void startMarkup();

    /*!
     * Write a new line and the indentation of a level
     *
     * \param level the level
     */
    void indent(std::size_t level);

    /*!
     * Write escaped text
     *
     * \param value the text
     * \param attribute \c true for an attribute value
     */
    void escape(std::string_view value, bool attribute);
  };

}  // anch::xml
