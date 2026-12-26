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
#include <exception>
#include <istream>
#include <memory>
#include <string>
#include <string_view>

#include "yaml/mappingError.hpp"
#include "yaml/mappingOptions.hpp"

namespace anch::yaml::detail {
  class Parser;
}

namespace anch::yaml {

  /*!
   * \brief YAML reader event
   *
   * \since 0.5
   */
  enum class EventType {
    /*! Null value: \c null , \c Null , \c NULL , \c ~ or nothing */
    VNULL = 0,

    /*! Boolean value: \c true , \c True or \c TRUE */
    TRUE,

    /*! Boolean value: \c false , \c False or \c FALSE */
    FALSE,

    /*! Name of a field, its value is given by the next events */
    FIELD,

    /*! Number. The text is a JSON number which has all the digits of the document ( \c +1 is given as \c 1 , \c .5 as
     * \c 0.5 , \c 0x1F as \c 31 ; hexadecimal and octal integers over 64 bits are rounded to the nearest \c double ),
     * except for the values which JSON does not have: \c .inf , \c -.inf and \c .nan . */
    NUMBER,

    /*! String */
    STRING,

    /*! Beginning of an object (mapping) */
    BEGIN_OBJECT,

    /*! End of an object */
    END_OBJECT,

    /*! Beginning of an array (sequence) */
    BEGIN_ARRAY,

    /*! End of an array */
    END_ARRAY,

    /*! End of a document */
    END_DOCUMENT,

    /*! End of the input, after its last document */
    END_STREAM
  };

  /*!
   * \brief YAML 1.2 pull reader: low level API of the YAML readers
   *
   * The reader gives the events of the documents one by one ( \ref next ), in the data model of JSON: objects, arrays,
   * and scalars which have the types of the YAML 1.2 core schema ( \c yes , \c on , \c 1:30 and dates are strings).
   * - Names of the fields are strings, converted as ECMAScript does: \c 200 is \c "200" , \c 1.50 is \c "1.5" , \c true
   *   is \c "true" and null is an empty name. Two fields with the same name are an error, raised at the latest at the
   *   end of the object.
   * - With the option \ref MappingOptions::raw_scalars "raw_scalars" , texts of the scalars and names of the fields are
   *   the ones of the document: \c 007 , \c True , \c 1.50 .
   * - Aliases are replaced by the events of the node they refer to. \c << is an ordinary name.
   * - The tags of the core schema ( \c !!str , \c !!int , \c !!float , \c !!bool , \c !!null , \c !!map , \c !!seq )
   *   are applied, a value which does not match its tag is an error. With another tag, a scalar is a string and the
   *   tag of a collection is ignored.
   * - The whole syntax of YAML 1.2.2 is read, except objects and arrays used as names of fields ( \c UNSUPPORTED ).
   *   The text must be encoded in UTF-8 (byte order mark accepted).
   *
   * Untrusted documents: payload, depth and aliases expansion are limited ( \ref MappingOptions ) ; time is
   * proportional to the size of the text and of the aliased values (with sorts for the names of the fields and of the
   * anchors), memory to the size of the text. The whole text is kept in memory.\n
   * \n
   * After an error, the reader can not read the next events: \ref next raises the same error again.
   *
   * \author Vincent Lachenal
   *
   * \since 0.5
   */
  class ANCH_YAML_EXPORT ReaderContext {

    // Attributes +
  private:
    /*! Options */
    anch::yaml::MappingOptions _options;

    /*! Input stream buffer, \c nullptr when the text has been given */
    std::streambuf* _input;

    /*! Text read from the input stream */
    std::string _buffer;

    /*! Text of the documents */
    std::string_view _yaml;

    /*! The text has been given to the parser */
    bool _opened;

    /*! Parser of the text */
    std::unique_ptr<anch::yaml::detail::Parser> _parser;

    /*! Error which has stopped the reader */
    std::exception_ptr _error;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ReaderContext constructor
     *
     * \param yaml the text of the documents. It is not copied: it must exist as long as the reader.
     * \param options the options (limits)
     */
    explicit ReaderContext(std::string_view yaml,
			   const anch::yaml::MappingOptions& options = anch::yaml::DEFAULT_MAPPING_OPTIONS);

    /*!
     * \ref ReaderContext constructor
     *
     * \param input the input stream, read until its end by the first call of \ref next
     * \param options the options (limits)
     */
    explicit ReaderContext(std::istream& input,
			   const anch::yaml::MappingOptions& options = anch::yaml::DEFAULT_MAPPING_OPTIONS);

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
     * \return the event, \c EventType::END_STREAM once the end of the input has been reached
     *
     * \throw anch::yaml::MappingError on invalid document or limit
     */
    anch::yaml::EventType next();

    /*!
     * Skip the current value: on \c EventType::BEGIN_OBJECT or \c EventType::BEGIN_ARRAY , read until its end (the
     * current event becomes its \c EventType::END_OBJECT or \c EventType::END_ARRAY ) ; on \c EventType::FIELD , read
     * the value of the field ; nothing to do on other events
     *
     * \throw anch::yaml::MappingError on invalid document or limit
     */
    void skip();

    /*!
     * Raise an error at the position of the current event (used by the applications which map the values)
     *
     * \param code the error code
     * \param message the error message
     *
     * \throw anch::yaml::MappingError always
     */
    [[noreturn]] void fail(anch::yaml::ErrorCode code, std::string_view message) const;
    // Methods -

    // Accessors +
  public:
    /*!
     * Current event getter
     *
     * \return the event ( \c EventType::END_DOCUMENT before the first call of \ref next )
     */
    anch::yaml::EventType event() const noexcept;

    /*!
     * Text getter: name of a \c EventType::FIELD , value of a \c EventType::STRING or a \c EventType::NUMBER (of any
     * scalar with the option \ref MappingOptions::raw_scalars "raw_scalars" )
     *
     * \return the text, valid until the next call of \ref next (empty for the other events)
     */
    std::string_view text() const noexcept;

    /*!
     * Depth getter: level of the current object or array on its first and last events ( \c 1 for the root one), number
     * of open objects and arrays on the other events
     *
     * \return the depth
     */
    std::size_t depth() const noexcept;

    /*!
     * Line getter
     *
     * \return the line of the current event (from 1) ; events given by an alias have the position of the alias
     */
    std::size_t line() const noexcept;

    /*!
     * Column getter
     *
     * \return the column of the current event (characters, from 1)
     */
    std::size_t column() const noexcept;

    /*!
     * Options getter
     *
     * \return the options
     */
    const anch::yaml::MappingOptions& options() const noexcept;
    // Accessors -

  protected:
    /*!
     * Read the next bytes of the input stream
     *
     * \param data the buffer
     * \param size the available size
     *
     * \return the number of bytes read ( \c 0 at the end of the input)
     */
    virtual std::streamsize refillBuffer(char* data, std::streamsize size);

  private:
    /*!
     * Read the input stream until its end, or until the limit of the payload
     */
    void load();

  };

}  // anch::yaml
