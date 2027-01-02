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

#include "rest/multipartCodec.hpp"
#include "stringUtils.hpp"

#include <array>
#include <cstdlib>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <stdexcept>
#include <system_error>
#include <variant>

#include <unistd.h>

#include "rest/headers.hpp"
#include "rest/request.hpp"

namespace anch::rest::detail::multipart {

  constexpr std::string_view CRLF = "\r\n";

  constexpr std::string_view OWS = " \t";

  /*! Part headers: name, file name, media type and other headers */
  struct PartHeaders {
    std::string name;
    std::optional<std::string> filename;
    std::optional<anch::codec::MediaType> mediaType;
    anch::rest::Headers others;
  };

  /*! Parse part headers block (header lines ended by CRLF) */
  PartHeaders
  parsePartHeaders(std::string_view headers);

  /*! Body reader: sliding buffer over input stream, body size limit */
  class Reader {
  private:
    /*! Read block size */
    static constexpr std::size_t BLOCK = 64 * 1024;

    std::istream& _input;
    std::size_t _maxSize;
    std::string _buffer;
    std::size_t _pos = 0;
    std::size_t _total = 0;
    bool _eof = false;

  public:
    Reader(std::istream& input, std::size_t maxSize);

    /*! Available data */
    std::string_view
    view() const noexcept;

    void
    consume(std::size_t count) noexcept;

    /*! Read until \c count bytes are available: \c false at end of input with less bytes */
    bool
    fill(std::size_t count);

    /*! Read more data: \c false at end of input */
    bool
    more();
  };

  /*! Temporary file being written, removed when it is not handed over to a part */
  class TemporaryFile {
  private:
    std::filesystem::path _path;
    std::ofstream _out;
    bool _owned = true;

  public:
    explicit TemporaryFile(const std::filesystem::path& directory);

    TemporaryFile(const TemporaryFile&) = delete;

    TemporaryFile& operator=(const TemporaryFile&) = delete;

    ~TemporaryFile();

    void
    write(std::string_view data);

    /*! Close file and hand it over (to a part) */
    std::filesystem::path
    release();
  };

  /*! Part content: in memory, then in a temporary file over memory limit */
  class PartContent {
  private:
    const FormLimits& _limits;
    std::string _memory;
    std::unique_ptr<TemporaryFile> _file;
    std::size_t _size = 0;

  public:
    explicit PartContent(const FormLimits& limits);

    void
    write(std::string_view data);

    Part
    toPart(PartHeaders&& headers);
  };

  /*! Check if a part in memory contains value (files are not read) */
  bool
  contains(const Form& form, std::string_view value);

  /*! Part headers block written before its content */
  std::string
  partHeaders(const Part& part, std::string_view delimiter);

  /*! Check that boundary does not appear in parts in memory */
  void
  checkParts(const Form& form, std::string_view inner);

  /*! Multipart body stream: generated headers and parts contents, read on demand */
  class BodyBuffer: public std::streambuf {
  private:
    /*! Body segments: text or part index */
    std::vector<std::variant<std::string, std::size_t>> _segments;
    /*! Form copy (parts files are shared) */
    Form _form;
    /*! Current segment */
    std::size_t _index = 0;
    /*! Current segment is started */
    bool _started = false;
    /*! Current part stream */
    std::unique_ptr<std::istream> _part;
    /*! Part read buffer */
    std::array<char, 64 * 1024> _buffer;

  public:
    BodyBuffer(Form form, std::string_view delimiter);

    /*! Body size */
    std::uint64_t
    size() const;

  protected:
    virtual int_type
    underflow() override;

    /*! The body can be read again from its start (the only supported position) */
    virtual pos_type
    seekoff(off_type offset, std::ios_base::seekdir direction, std::ios_base::openmode mode) override;

    /*! The body can be read again from its start (the only supported position) */
    virtual pos_type
    seekpos(pos_type position, std::ios_base::openmode mode) override;
  };

  /*! Input stream which owns its buffer */
  class BodyInput: public std::istream {
  private:
    std::unique_ptr<BodyBuffer> _body;

  public:
    explicit BodyInput(std::unique_ptr<BodyBuffer> body);
  };

}
