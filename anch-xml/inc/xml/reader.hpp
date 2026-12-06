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
#include <deque>
#include <istream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "xml/mappingError.hpp"
#include "xml/mappingOptions.hpp"

namespace anch::xml {

  /*!
   * \brief Event of the XML \ref Reader
   *
   * \since 0.4
   */
  enum class Event {
    /*! Start of an element (an empty element gives a start and an end) */
    START_ELEMENT,
    /*! End of an element */
    END_ELEMENT,
    /*! Text between two tags: character data, CDATA sections and references (comments and processing instructions
     * are skipped) */
    TEXT,
    /*! End of the document (after the root element) */
    END_DOCUMENT
  };

  /*!
   * \brief Name of an element or an attribute, with its namespace
   *
   * Views are valid until the next call of \ref Reader::next .
   *
   * \since 0.4
   */
  struct QName {
    /*! Namespace URI (empty without namespace) */
    std::string_view uri;
    /*! Prefix (empty without prefix) */
    std::string_view prefix;
    /*! Local name */
    std::string_view local;
  };

  /*!
   * \brief Attribute of an element (namespace declarations excluded)
   *
   * Views are valid until the next call of \ref Reader::next .
   *
   * \since 0.4
   */
  struct Attribute {
    /*! Attribute name (an attribute without prefix has no namespace) */
    anch::xml::QName name;
    /*! Normalized value (references replaced, white spaces replaced by spaces) */
    std::string_view value;
  };

  /*!
   * \brief XML 1.0 pull reader with namespaces
   *
   * The reader gives the events of a document one by one ( \ref next ). It checks that the document is well-formed
   * and resolves namespaces (Namespaces in XML 1.0).\n
   * \n
   * Security by construction:
   * - document type declarations ( \c &lt;!DOCTYPE ) are refused: no external entity, no entity expansion ;
   * - only UTF-8 documents (declared encoding \c UTF-8 or none, optional byte order mark) ;
   * - limits of the mapping options: payload, depth, names size, attributes count, texts size.
   *
   * \snippet{trimleft} anch-xml/examples/xml.cpp reader
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT Reader {

    /*!
     * \brief Open element
     */
    struct Element {
      /*! Qualified name */
      std::string qualified;
      /*! Prefix size ( \c 0 without prefix) */
      std::size_t prefix;
      /*! Namespace URI */
      std::string uri;
      /*! Namespace declarations of the element */
      std::size_t bindings;
    };

    /*!
     * \brief Namespace declaration
     */
    struct Binding {
      /*! Prefix (empty for the default namespace) */
      std::string prefix;
      /*! Namespace URI (empty to undeclare the default namespace) */
      std::string uri;
    };

    /*!
     * \brief Attribute read in a start tag
     */
    struct RawAttribute {
      /*! Qualified name */
      std::string qualified;
      /*! Prefix size */
      std::size_t prefix;
      /*! Value */
      std::string value;
      /*! Namespace URI */
      std::string uri;
    };

    // Attributes +
  private:
    /*! Input stream buffer */
    std::streambuf* _input;
    /*! Options */
    anch::xml::MappingOptions _options;
    /*! Input buffer */
    std::string _buffer;
    /*! Position in the buffer */
    std::size_t _position;
    /*! End of the data in the buffer */
    std::size_t _end;
    /*! Bytes read from the input */
    std::size_t _payload;
    /*! End of input reached */
    bool _eof;
    /*! Look-ahead character */
    char32_t _peek;
    /*! A character is in look-ahead */
    bool _peeked;
    /*! Current line */
    std::size_t _line;
    /*! Current column */
    std::size_t _column;
    /*! Current event */
    anch::xml::Event _event;
    /*! The prolog has been read */
    bool _started;
    /*! The root element has been closed */
    bool _done;
    /*! A '<' has been read before the current text event */
    bool _tag;
    /*! The current start element is empty ( \c &lt;a/&gt; ): its end is the next event */
    bool _empty;
    /*! Open elements */
    std::deque<Element> _elements;
    /*! Last closed element */
    Element _closed;
    /*! Namespace declarations in scope */
    std::deque<Binding> _bindings;
    /*! Attributes of the current start tag */
    std::vector<RawAttribute> _raw;
    /*! Attributes views */
    std::vector<anch::xml::Attribute> _attributes;
    /*! Current element name */
    anch::xml::QName _name;
    /*! Text of the current event */
    std::string _text;
    /*! Depth of the current event */
    std::size_t _depth;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Reader constructor
     *
     * \param input the input stream
     * \param options the options (limits)
     */
    Reader(std::istream& input, const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

    Reader(const Reader&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Read the next event
     *
     * \return the event
     *
     * \throw anch::xml::MappingError on invalid document or limit
     */
    anch::xml::Event next();

    /*!
     * Skip the current element: on \c Event::START_ELEMENT , read until its end (the current event becomes its
     * \c Event::END_ELEMENT ) ; nothing to do on other events
     *
     * \throw anch::xml::MappingError on invalid document or limit
     */
    void skip();

    /*!
     * Raise an error at the current position (used by mappers)
     *
     * \param code the error code
     * \param message the error message
     *
     * \throw anch::xml::MappingError always
     */
    [[noreturn]] void fail(anch::xml::ErrorCode code, const std::string& message) const;
    // Methods -

    // Accessors +
  public:
    /*!
     * Current event getter
     *
     * \return the event
     */
    anch::xml::Event event() const noexcept;

    /*!
     * Element name getter ( \c Event::START_ELEMENT and \c Event::END_ELEMENT )
     *
     * \return the name
     */
    const anch::xml::QName& name() const noexcept;

    /*!
     * Attributes getter ( \c Event::START_ELEMENT ), in document order
     *
     * \return the attributes
     */
    std::span<const anch::xml::Attribute> attributes() const noexcept;

    /*!
     * Attribute value getter ( \c Event::START_ELEMENT )
     *
     * \param local the local name
     * \param uri the namespace URI (empty for an attribute without prefix)
     *
     * \return the value, if the attribute is present
     */
    std::optional<std::string_view> attribute(std::string_view local, std::string_view uri = {}) const noexcept;

    /*!
     * Text getter ( \c Event::TEXT )
     *
     * \return the text
     */
    std::string_view text() const noexcept;

    /*!
     * Check if the text contains white spaces only ( \c Event::TEXT : indentation between elements)
     *
     * \return \c true when the text contains white spaces only
     */
    bool whitespace() const noexcept;

    /*!
     * Depth getter: level of the current element ( \c 1 for the root element), number of open elements for a text
     *
     * \return the depth
     */
    std::size_t depth() const noexcept;

    /*!
     * Line getter
     *
     * \return the current line (from 1)
     */
    std::size_t line() const noexcept;

    /*!
     * Column getter
     *
     * \return the current column (characters, from 1)
     */
    std::size_t column() const noexcept;
    // Accessors -

  private:
    /*!
     * Read data in the buffer
     *
     * \param count the bytes needed after the current position
     *
     * \return \c true when they are available
     */
    bool fill(std::size_t count);

    /*!
     * Read the next byte
     *
     * \return the byte, \c -1 at the end of the input
     */
    int byte();

    /*!
     * Decode the next character (line ends normalized, characters checked)
     *
     * \return the character, \ref anch::xml::detail::END at the end of the input
     */
    char32_t decode();

    /*!
     * Next character, not consumed
     *
     * \return the character
     */
    char32_t peek();

    /*!
     * Consume the next character
     *
     * \return the character
     */
    char32_t take();

    /*!
     * Check the next bytes (no look-ahead character)
     *
     * \param text the expected ASCII text
     *
     * \return \c true when the input continues with the text
     */
    bool match(std::string_view text);

    /*!
     * Consume the next bytes when they are the text
     *
     * \param text the expected ASCII text
     *
     * \return \c true when they have been consumed
     */
    bool consume(std::string_view text);

    /*!
     * Consume the text or raise an error
     *
     * \param text the expected ASCII text
     */
    void expect(std::string_view text);

    /*!
     * Skip white spaces
     *
     * \return \c true when at least one white space has been skipped
     */
    bool spaces();

    /*!
     * Read a name (XML Name production, colons included)
     *
     * \param name the name
     *
     * \return the prefix size ( \c 0 without prefix)
     */
    std::size_t readName(std::string& name);

    /*!
     * Read a reference ( \c & already read) and append its character
     *
     * \param out the text
     */
    void readReference(std::string& out);

    /*!
     * Check the size of a text
     *
     * \param text the text
     */
    void checkText(const std::string& text) const;

    /*!
     * Read the prolog: byte order mark, XML declaration, comments, processing instructions
     */
    void readProlog();

    /*!
     * Read the XML declaration ( \c <?xml already read)
     */
    void readDeclaration();

    /*!
     * Read a comment ( \c &lt;!-- already read)
     */
    void readComment();

    /*!
     * Read a processing instruction ( \c <? already read)
     */
    void readInstruction();

    /*!
     * Read a CDATA section ( \c &lt;![CDATA[ already read)
     */
    void readCData();

    /*!
     * Read a start tag ( \c < already read)
     *
     * \return the event
     */
    anch::xml::Event readStartTag();

    /*!
     * Read an end tag ( \c </ already read)
     *
     * \return the event
     */
    anch::xml::Event readEndTag();

    /*!
     * Close the current element
     *
     * \return the event
     */
    anch::xml::Event close();

    /*!
     * Read text and markup until the next tag
     *
     * \return the event
     */
    anch::xml::Event readContent();

    /*!
     * Read the end of the document
     *
     * \return the event
     */
    anch::xml::Event readEpilog();

    /*!
     * Namespace URI of a prefix
     *
     * \param prefix the prefix (empty for the default namespace)
     *
     * \return the URI, if the prefix is bound
     */
    std::optional<std::string_view> resolve(std::string_view prefix) const;
  };

}  // anch::xml
