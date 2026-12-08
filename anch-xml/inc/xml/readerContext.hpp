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
   * \brief Event type of the XML readers ( \ref ReaderContext and \ref Reader )
   *
   * \since 0.4
   */
  enum class EventType {
    /*! Start of an element (an empty element gives a start and an end) */
    START_ELEMENT,
    /*! End of an element */
    END_ELEMENT,
    /*! Text between two tags: character data, CDATA sections and references (split by comments and processing
     * instructions when they are reported) */
    TEXT,
    /*! Comment, reported when \ref MappingOptions::read_comments is \c true (text: its content) */
    COMMENT,
    /*! Processing instruction, reported when \ref MappingOptions::read_comments is \c true (name: its target,
     * text: its data) */
    PROCESSING_INSTRUCTION,
    /*! End of the document (after the root element) */
    END_DOCUMENT
  };

  /*!
   * \brief Name of an element or an attribute, with its namespace
   *
   * Views are valid until the next call of \ref ReaderContext::next .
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
   * Views are valid until the next call of \ref ReaderContext::next .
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
   * \brief Namespace declaration of an element ( \c xmlns and \c xmlns:prefix attributes)
   *
   * Views are valid until the next call of \ref ReaderContext::next .
   *
   * \since 0.4
   */
  struct Namespace {
    /*! Prefix (empty for the default namespace) */
    std::string_view prefix;
    /*! Namespace URI (empty to undeclare the default namespace) */
    std::string_view uri;
  };

  /*!
   * \brief XML 1.0 pull reader with namespaces: low level API of the mappers, the SAX reader and the DOM
   *
   * The reader gives the events of a document one by one ( \ref next ). It checks that the document is well-formed
   * and resolves namespaces (Namespaces in XML 1.0). Applications use the SAX reader ( \ref Reader ), the DOM or the
   * objects mapping instead.\n
   * \n
   * Security by construction:
   * - document type declarations ( \c &lt;!DOCTYPE ) are refused: no external entity, no entity expansion ;
   * - only UTF-8 documents (declared encoding \c UTF-8 or none, optional byte order mark) ;
   * - limits of the mapping options: payload, depth, names size, attributes count, texts size.
   *
   * \snippet{trimleft} anch-xml/examples/xml.cpp context
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT ReaderContext {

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
    anch::xml::EventType _event;
    /*! The XML declaration has been read */
    bool _started;
    /*! The root element has not been read yet */
    bool _prolog;
    /*! Event read after the text of the current event (comment or processing instruction) */
    std::optional<anch::xml::EventType> _pending;
    /*! Text of the pending event */
    std::string _pendingText;
    /*! Target of the pending processing instruction */
    std::string _pendingTarget;
    /*! Target of the current processing instruction */
    std::string _target;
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
    /*! Namespace declarations views of the current start tag */
    std::vector<anch::xml::Namespace> _declarations;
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
     * \ref ReaderContext constructor
     *
     * \param input the input stream
     * \param options the options (limits)
     */
    ReaderContext(std::istream& input, const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);

    ReaderContext(const ReaderContext&) = delete;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref ReaderContext destructor
     */
    virtual ~ReaderContext() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Read the next event
     *
     * \return the event
     *
     * \throw anch::xml::MappingError on invalid document or limit
     */
    anch::xml::EventType next();

    /*!
     * Skip the current element: on \c EventType::START_ELEMENT , read until its end (the current event becomes its
     * \c EventType::END_ELEMENT ) ; nothing to do on other events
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
    anch::xml::EventType event() const noexcept;

    /*!
     * Name getter: element name ( \c EventType::START_ELEMENT and \c EventType::END_ELEMENT ), processing
     * instruction target (local name, \c EventType::PROCESSING_INSTRUCTION )
     *
     * \return the name
     */
    const anch::xml::QName& name() const noexcept;

    /*!
     * Attributes getter ( \c EventType::START_ELEMENT ), in document order
     *
     * \return the attributes
     */
    std::span<const anch::xml::Attribute> attributes() const noexcept;

    /*!
     * Attribute value getter ( \c EventType::START_ELEMENT )
     *
     * \param local the local name
     * \param uri the namespace URI (empty for an attribute without prefix)
     *
     * \return the value, if the attribute is present
     */
    std::optional<std::string_view> attribute(std::string_view local, std::string_view uri = {}) const noexcept;

    /*!
     * Namespace declarations getter ( \c EventType::START_ELEMENT ), in document order
     *
     * \return the namespace declarations of the element
     */
    std::span<const anch::xml::Namespace> namespaces() const noexcept;

    /*!
     * Namespace URI of a prefix in the scope of the current element (values which are qualified names, such as
     * \c xsi:type )
     *
     * \param prefix the prefix (empty for the default namespace)
     *
     * \return the URI, if the prefix is bound (empty URI for the default namespace when it is not declared)
     */
    std::optional<std::string_view> lookupNamespace(std::string_view prefix) const noexcept;

    /*!
     * Text getter ( \c EventType::TEXT , content of a \c EventType::COMMENT , data of a
     * \c EventType::PROCESSING_INSTRUCTION )
     *
     * \return the text
     */
    std::string_view text() const noexcept;

    /*!
     * Check if the text contains white spaces only ( \c EventType::TEXT : indentation between elements)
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
     * Options getter
     *
     * \return the options
     */
    const anch::xml::MappingOptions& options() const noexcept;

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

  protected:
    /*!
     * Read the input stream at the end of the buffer (the SAX reader notifies the number of bytes read)
     *
     * \param data the buffer
     * \param size the available size
     *
     * \return the number of bytes read ( \c 0 at the end of the input)
     */
    virtual std::streamsize refillBuffer(char* data, std::streamsize size);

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
     * Read the start of the document: byte order mark and XML declaration
     */
    void readStart();

    /*!
     * Read the prolog until the root element: comments, processing instructions
     *
     * \return the event
     */
    anch::xml::EventType readProlog();

    /*!
     * Read the XML declaration ( \c <?xml already read)
     */
    void readDeclaration();

    /*!
     * Read a comment ( \c &lt;!-- already read)
     *
     * \param content the comment content, kept when \ref MappingOptions::read_comments is \c true
     */
    void readComment(std::string& content);

    /*!
     * Read a processing instruction ( \c <? already read)
     *
     * \param target the target
     * \param data the data, kept when \ref MappingOptions::read_comments is \c true
     */
    void readInstruction(std::string& target, std::string& data);

    /*!
     * Current event becomes a comment or a processing instruction
     *
     * \param event the event
     *
     * \return the event
     */
    anch::xml::EventType markup(anch::xml::EventType event);

    /*!
     * Read a CDATA section ( \c &lt;![CDATA[ already read)
     */
    void readCData();

    /*!
     * Read a start tag ( \c < already read)
     *
     * \return the event
     */
    anch::xml::EventType readStartTag();

    /*!
     * Read an end tag ( \c </ already read)
     *
     * \return the event
     */
    anch::xml::EventType readEndTag();

    /*!
     * Close the current element
     *
     * \return the event
     */
    anch::xml::EventType close();

    /*!
     * Read text and markup until the next tag
     *
     * \return the event
     */
    anch::xml::EventType readContent();

    /*!
     * Read the end of the document
     *
     * \return the event
     */
    anch::xml::EventType readEpilog();
  };

}  // anch::xml
