/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2020 Vincent Lachenal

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

#include "anch-json-export.hpp"

#include <array>
#include <ostream>
#include <streambuf>
#include <string_view>
#include <string>
#include <functional>
#include <stdint.h>

#include "json/fieldName.hpp"
#include "json/mappingOptions.hpp"

namespace anch::json {

  /*!
   * \brief JSON writer context
   *
   * Context is used to store mapping options and serialization buffers
   *
   * \author Vincent Lachenal
   *
   * \since 0.1
   */
  class ANCH_JSON_EXPORT WriterContext {

    // Attributes +
  public:
    /*! Number of buffered characters which triggers a write in output stream buffer */
    static constexpr std::size_t BUFFER_SIZE = 8192;

    /*! The input stream to parse */
    std::ostream& output;

  private:
    /*! Mapping options */
    anch::json::MappingOptions _options;

    /*! Nothing has been written yet in the current object or array: no separator before the next field or value */
    bool _first;

    /*! Number of objects and arrays being written (indentation level) */
    std::size_t _depth;

    /*! Output stream buffer (written directly to avoid \c std::ostream sentry on each write) */
    std::streambuf* _sbuf;

    /*! Characters not written yet in output stream buffer (one write for many small ones) */
    std::array<char, BUFFER_SIZE> _buffer;

    /*! Number of characters in buffer */
    std::size_t _buffered;
    // Attributes -

    // Constructors +
  public:
    /*!
     * Forbids \c WriterContext default constructor
     */
    WriterContext() = delete;

    /*!
     * Forbids \c WriterContext copy constructor
     *
     * \param context the context not to copy
     */
    WriterContext(const WriterContext& context) = delete;

    /*!
     * Forbids \c WriterContext move constructor
     *
     * \param context the context not to move
     */
    WriterContext(WriterContext&& context) = delete;

    /*!
     * \c WriterContext constructor
     *
     * \param os the ouput stream to write in
     * \param options the mapping options to use
     */
    WriterContext(std::ostream& os, const anch::json::MappingOptions& options) noexcept;
    // Constructors -

    // Destructor +
  public:
    /*!
     * \c WriterContext destructor\n
     *
     * Write buffered characters ( \ref flush ) and flush output stream
     */
    virtual ~WriterContext() noexcept;
    // Destructor -

    // Methods +
  public:
    /*!
     * Mapping options getter
     *
     * \return the mapping options
     *
     * \since 0.2
     */
    const anch::json::MappingOptions& options() const noexcept;

    /*!
     * Write \c null value or not according to options
     *
     * \param field the field name
     *
     * \return \c true when \c null value has been serialize, \c false otherwise
     */
    bool writeNull(const anch::json::FieldName& field);

    /*!
     * Write empty collection according to options.\n
     * When serialize, it will be serialized as '"<field>":[]'
     *
     * \param field the field name
     */
    bool writeEmptyArray(const anch::json::FieldName& field);

    /*!
     * Write empty object (map) according to options.\n
     * When serialize, it will be serialized as '"<field>":{}'
     *
     * \param field the field name
     */
    bool writeEmptyObject(const anch::json::FieldName& field);

    /*!
     * Write field prepared for writing ( \c "name": ) with ',' before it when it is not the first field of the
     * object
     *
     * \param field the field name
     *
     * \since 0.5
     */
    void writeField(const anch::json::FieldName& field);

    /*!
     * Write field and add ':' into output stream, with ',' before it when it is not the first field of the
     * object.\n
     * The field name is escaped on each call: names known in advance are written faster from a
     * \ref anch::json::FieldName .
     *
     * \param field the field
     */
    void writeField(std::string_view field);

    /*!
     * Write field without escaping it and add ':' into output stream, with ',' before it when it is not the
     * first field of the object.\n
     * Field has to be already escaped (it can contain formatting such as console colors).
     *
     * \param field the field
     */
    void writeRawField(std::string_view field);

    /*!
     * Write begin array ('['): its first value is written without separator
     */
    void beginArray();

    /*!
     * Write end array (']')
     */
    void endArray();

    /*!
     * Write begin object ('{'): its first field is written without separator
     */
    void beginObject();

    /*!
     * Write end object ('}')
     */
    void endObject();

    /*!
     * Write field/value delimiter (',') according to context (first field or value of the current object or
     * array or not).\n
     * Has to be called before each value of an array, and before each field of an object (field writing methods
     * call it).
     */
    void next();

    /*!
     * Write a character.\n
     * Characters are buffered: they are written in output stream buffer by blocks of \ref BUFFER_SIZE characters,
     * by \ref flush and by destructor. Output stream \c badbit is set when they can not be written.
     *
     * \param c the character to write
     */
    void write(char c);

    /*!
     * Write characters.\n
     * Characters are buffered: they are written in output stream buffer by blocks of \ref BUFFER_SIZE characters,
     * by \ref flush and by destructor. Output stream \c badbit is set when they can not be written.
     *
     * \param str the characters to write
     */
    void write(std::string_view str);

    /*!
     * Write buffered characters in output stream buffer.\n
     * Has to be called before writing directly in \ref output while the context is used: characters written
     * through the context are buffered. Output stream \c badbit is set when characters can not be written.
     *
     * \since 0.4.1
     */
    void flush();

    /*!
     * Write number in output stream buffer with \c std::to_chars .\n
     * Floating point numbers are written with the shortest representation which can be read back
     * without precision loss.
     *
     * \tparam T the number type
     *
     * \param value the number to write
     */
    template<typename T>
    void writeNumber(T value);

    /*!
     * Write JSON string: '"', escaped characters, '"'.\n
     * See \ref writeEscaped for escaped characters.
     *
     * \param str the characters to write
     */
    void writeString(std::string_view str);

    /*!
     * Write characters escaped according to RFC 8259 (without '"' around): '"', '\\' and control characters
     * (\c \\b, \c \\f, \c \\n, \c \\r, \c \\t, \c \\u00XX for the others). Other characters (UTF-8 included)
     * are written as is.
     *
     * \param str the characters to write
     */
    void writeEscaped(std::string_view str);

  private:
    /*!
     * Manage indentation according to context
     */
    void indent();

    /*!
     * Write escape sequence of character
     *
     * \param c the character to escape
     */
    void writeEscapeSequence(char c);

    /*!
     * Write characters which do not fit in the remaining buffer: buffer is written first, then the characters are
     * buffered, or written directly when they are larger than the buffer
     *
     * \param str the characters to write
     */
    void writeLarge(std::string_view str);
    // Methods -

  };

}

#include "json/impl/writerContext.hpp"
