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

#include <istream>
#include <optional>
#include <span>
#include <string_view>

#include "events/observable.hpp"
#include "xml/mappingError.hpp"
#include "xml/mappingOptions.hpp"
#include "xml/readerContext.hpp"

namespace anch::xml {

  /*!
   * \brief XML event notified by the SAX reader ( \ref Reader )
   *
   * Notifications are synchronous: names, attributes and texts are views which are valid during the notification
   * only (copy them to keep them).
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT XMLItem {

    // Attributes +
  private:
    /*! Event type */
    anch::xml::EventType _type;

    /*! Name */
    anch::xml::QName _name;

    /*! Attributes */
    std::span<const anch::xml::Attribute> _attributes;

    /*! Namespace declarations */
    std::span<const anch::xml::Namespace> _namespaces;

    /*! Text */
    std::string_view _text;

    /*! Depth */
    std::size_t _depth;
    // Attributes -

    // Constructors +
  public:
    /*!
     * Forbids \ref XMLItem default constructor
     */
    XMLItem() = delete;

    /*!
     * \ref XMLItem constructor
     *
     * \param context the reader context on the event
     */
    explicit XMLItem(const anch::xml::ReaderContext& context) noexcept;
    // Constructors -

    // Accessors +
  public:
    /*!
     * Event type getter
     *
     * \return the type
     */
    anch::xml::EventType getType() const noexcept;

    /*!
     * Name getter: element name ( \c EventType::START_ELEMENT and \c EventType::END_ELEMENT ), processing
     * instruction target (local name, \c EventType::PROCESSING_INSTRUCTION )
     *
     * \return the name
     */
    const anch::xml::QName& getName() const noexcept;

    /*!
     * Attributes getter ( \c EventType::START_ELEMENT ), in document order, namespace declarations excluded
     *
     * \return the attributes
     */
    std::span<const anch::xml::Attribute> getAttributes() const noexcept;

    /*!
     * Attribute value getter ( \c EventType::START_ELEMENT )
     *
     * \param local the local name
     * \param uri the namespace URI (empty for an attribute without prefix)
     *
     * \return the value, if the attribute is present
     */
    std::optional<std::string_view> getAttribute(std::string_view local, std::string_view uri = {}) const noexcept;

    /*!
     * Namespace declarations getter ( \c EventType::START_ELEMENT ), in document order
     *
     * \return the namespace declarations of the element
     */
    std::span<const anch::xml::Namespace> getNamespaces() const noexcept;

    /*!
     * Text getter ( \c EventType::TEXT , content of a \c EventType::COMMENT , data of a
     * \c EventType::PROCESSING_INSTRUCTION )
     *
     * \return the text
     */
    std::string_view getText() const noexcept;

    /*!
     * Depth getter: level of the element ( \c 1 for the root element), number of open elements for the other events
     *
     * \return the depth
     */
    std::size_t getDepth() const noexcept;
    // Accessors -

  };

  /*!
   * \brief XML SAX reader based on events
   *
   * \ref parse reads the whole document and notifies the observers of each event ( \ref XMLItem : start and end of
   * elements, texts, comments and processing instructions with \ref MappingOptions::read_comments , end of
   * document), of the number of bytes read on each read of the input stream and of the error which stops the
   * parsing ( \ref MappingError ). Notifications are synchronous ( \c anch::events ), in document order.\n
   * The reader checks the documents as \ref ReaderContext does (well-formed documents, namespaces, no DTD, limits of
   * the options).
   *
   * \snippet{trimleft} anch-xml/examples/xml.cpp sax
   *
   * \author Vincent Lachenal
   *
   * \since 0.4
   */
  class ANCH_XML_EXPORT Reader:
    public anch::events::Observable<anch::xml::XMLItem>,
    public anch::events::Observable<std::streamsize>,
    public anch::events::Observable<anch::xml::MappingError>,
    private anch::xml::ReaderContext {

    // Constructors +
  public:
    /*!
     * Forbids \ref Reader default constructor
     */
    Reader() = delete;

    /*!
     * Forbids \ref Reader copy constructor
     *
     * \param reader the reader not to copy
     */
    Reader(const Reader& reader) = delete;

    /*!
     * Forbids \ref Reader move constructor
     *
     * \param reader the reader not to move
     */
    Reader(Reader&& reader) = delete;

    /*!
     * \ref Reader constructor
     *
     * \param input the input stream to read
     * \param options the mapping options to use
     */
    Reader(std::istream& input, const anch::xml::MappingOptions& options = anch::xml::DEFAULT_MAPPING_OPTIONS);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref Reader destructor
     */
    virtual ~Reader() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Parse the input stream.\n
     * A parsing error stops the parsing and is notified to the \ref MappingError observers.
     */
    void parse() noexcept;

    /*!
     * Observable \ref XMLItem cast utility method
     *
     * \return this as observable \ref XMLItem
     */
    anch::events::Observable<anch::xml::XMLItem>& itemObs();

    /*!
     * Observable \c streamsize cast utility method
     *
     * \return this as observable \c streamsize
     */
    anch::events::Observable<std::streamsize>& sizeObs();

    /*!
     * Observable \ref MappingError cast utility method
     *
     * \return this as observable \ref MappingError
     */
    anch::events::Observable<anch::xml::MappingError>& errorObs();

  protected:
    /*!
     * Read the input stream and notify the number of bytes read
     *
     * \param data the buffer
     * \param size the available size
     *
     * \return the number of bytes read ( \c 0 at the end of the input)
     */
    std::streamsize refillBuffer(char* data, std::streamsize size) override;
    // Methods -

  };

}  // anch::xml
