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
#include <ios>
#include <istream>
#include <string_view>

#include "events/observable.hpp"
#include "yaml/mappingError.hpp"
#include "yaml/mappingOptions.hpp"
#include "yaml/readerContext.hpp"

namespace anch::yaml {

  /*!
   * \brief YAML event notified by the SAX reader ( \ref Reader )
   *
   * Notifications are synchronous: the text is a view which is valid during the notification only (copy it to keep
   * it).
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_YAML_EXPORT YAMLItem {

    // Attributes +
  private:
    /*! Event type */
    anch::yaml::EventType _type;

    /*! Text */
    std::string_view _text;

    /*! Depth */
    std::size_t _depth;
    // Attributes -

    // Constructors +
  public:
    /*!
     * Forbids \ref YAMLItem default constructor
     */
    YAMLItem() = delete;

    /*!
     * \ref YAMLItem constructor
     *
     * \param context the reader context on the event
     */
    explicit YAMLItem(const anch::yaml::ReaderContext& context) noexcept;
    // Constructors -

    // Accessors +
  public:
    /*!
     * Event type getter
     *
     * \return the type
     */
    anch::yaml::EventType getType() const noexcept;

    /*!
     * Text getter: name of a \c EventType::FIELD , value of a \c EventType::STRING or a \c EventType::NUMBER (of any
     * scalar with the option \ref MappingOptions::raw_scalars "raw_scalars" )
     *
     * \return the text (empty for the other events)
     */
    std::string_view getText() const noexcept;

    /*!
     * Depth getter: level of the current object or array on its first and last events ( \c 1 for the root one), number
     * of open objects and arrays on the other events
     *
     * \return the depth
     */
    std::size_t getDepth() const noexcept;
    // Accessors -

  };

  /*!
   * \brief YAML SAX reader based on events
   *
   * \ref parse reads the whole input and notifies the observers of each event ( \ref YAMLItem , until
   * \c EventType::END_STREAM ), of the number of bytes read on each read of the input stream and of the error which
   * stops the parsing ( \ref MappingError ). Notifications are synchronous ( \c anch::events ), in document order.\n
   * The events, the checks and the limits of the options are the ones of \ref ReaderContext .
   *
   * \snippet{trimleft} anch-yaml/examples/yaml.cpp sax
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_YAML_EXPORT Reader:
    public anch::events::Observable<anch::yaml::YAMLItem>,
    public anch::events::Observable<std::streamsize>,
    public anch::events::Observable<anch::yaml::MappingError>,
    private anch::yaml::ReaderContext {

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
     * \param yaml the text of the documents. It is not copied: it must exist as long as the reader.
     * \param options the options (limits)
     */
    explicit Reader(std::string_view yaml,
		    const anch::yaml::MappingOptions& options = anch::yaml::DEFAULT_MAPPING_OPTIONS);

    /*!
     * \ref Reader constructor
     *
     * \param input the input stream to read
     * \param options the options (limits)
     */
    explicit Reader(std::istream& input,
		    const anch::yaml::MappingOptions& options = anch::yaml::DEFAULT_MAPPING_OPTIONS);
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
     * Parse the input.\n
     * A parsing error stops the parsing and is notified to the \ref MappingError observers.
     */
    void parse() noexcept;

    /*!
     * Observable \ref YAMLItem cast utility method
     *
     * \return this as observable \ref YAMLItem
     */
    anch::events::Observable<anch::yaml::YAMLItem>& itemObs();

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
    anch::events::Observable<anch::yaml::MappingError>& errorObs();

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

}  // anch::yaml
