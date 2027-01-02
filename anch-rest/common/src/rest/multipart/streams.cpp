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

#include "rest/multipart/detail.hpp"

using anch::codec::MediaType;

namespace anch::rest::detail::multipart {

  Reader::Reader(std::istream& input, std::size_t maxSize): _input(input), _maxSize(maxSize) {
  }

  std::string_view
  Reader::view() const noexcept {
    return std::string_view(_buffer).substr(_pos);
  }

  void
  Reader::consume(std::size_t count) noexcept {
    _pos += count;
  }

  bool
  Reader::fill(std::size_t count) {
    while(_buffer.size() - _pos < count && !_eof) {
      if(_pos > 0) {
	_buffer.erase(0, _pos);
	_pos = 0;
      }
      const std::size_t size = _buffer.size();
      _buffer.resize(size + BLOCK);
      _input.read(_buffer.data() + size, static_cast<std::streamsize>(BLOCK));
      const auto read = static_cast<std::size_t>(_input.gcount());
      _buffer.resize(size + read);
      if(read == 0) {
	_eof = true;
	break;
      }
      if(read > _maxSize - _total) {
	throw anch::codec::ContentTooLarge("Content is larger than " + std::to_string(_maxSize) + " bytes");
      }
      _total += read;
    }
    return _buffer.size() - _pos >= count;
  }

  bool
  Reader::more() {
    return fill(view().size() + 1);
  }

  TemporaryFile::TemporaryFile(const std::filesystem::path& directory) {
    std::string pattern = ((directory.empty() ? std::filesystem::temp_directory_path() : directory) / "anch-part-XXXXXX").string();
    const int fd = ::mkstemp(pattern.data());
    if(fd < 0) {
      throw std::system_error(errno, std::generic_category(), "Unable to create multipart temporary file in '" + pattern + "'");
    }
    ::close(fd);
    _path = pattern;
    _out.open(_path, std::ios::binary | std::ios::trunc);
    if(!_out) {
      std::error_code ignored;
      std::filesystem::remove(_path, ignored);
      throw std::runtime_error("Unable to write multipart temporary file '" + _path.string() + "'");
    }
  }

  TemporaryFile::~TemporaryFile() {
    if(_owned) {
      _out.close();
      std::error_code ignored;
      std::filesystem::remove(_path, ignored);
    }
  }

  void
  TemporaryFile::write(std::string_view data) {
    _out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if(!_out) {
      throw std::runtime_error("Unable to write multipart temporary file '" + _path.string() + "'");
    }
  }

  std::filesystem::path
  TemporaryFile::release() {
    _out.close();
    if(!_out) {
      throw std::runtime_error("Unable to write multipart temporary file '" + _path.string() + "'");
    }
    _owned = false;
    return _path;
  }

  PartContent::PartContent(const FormLimits& limits): _limits(limits) {
  }

  void
  PartContent::write(std::string_view data) {
    if(data.size() > _limits.maxPartSize - _size) {
      throw anch::codec::ContentTooLarge("Multipart part is larger than " + std::to_string(_limits.maxPartSize) + " bytes");
    }
    _size += data.size();
    if(!_file && _memory.size() + data.size() > _limits.maxMemoryPartSize) {
      _file = std::make_unique<TemporaryFile>(_limits.temporaryDirectory);
      _file->write(_memory);
      _memory.clear();
      _memory.shrink_to_fit();
    }
    if(_file) {
      _file->write(data);
    } else {
      _memory.append(data);
    }
  }

  Part
  PartContent::toPart(PartHeaders&& headers) {
    Part part;
    if(_file) {
      MediaType type = headers.mediaType.value_or(headers.filename ? MediaType("application", "octet-stream") : MediaType("text", "plain"));
      part = Part::fromTemporaryFile(headers.name, _file->release(), std::move(type), headers.filename);
    } else if(headers.filename) {
      part = Part(headers.name, *headers.filename, headers.mediaType.value_or(MediaType("application", "octet-stream")), std::move(_memory));
    } else {
      part = Part(headers.name, std::move(_memory));
      if(headers.mediaType) {
	part.setMediaType(std::move(*headers.mediaType));
      }
    }
    for(const auto& [header, value] : headers.others) {
      part.getHeaders().add(header, value);
    }
    return part;
  }

  BodyBuffer::BodyBuffer(Form form, std::string_view delimiter): _form(std::move(form)) {
    std::size_t index = 0;
    for(const Part& part : _form) {
      _segments.emplace_back(partHeaders(part, delimiter));
      _segments.emplace_back(index++);
      _segments.emplace_back(std::string(CRLF));
    }
    _segments.emplace_back(std::string(delimiter) + "--" + std::string(CRLF));
  }

  std::uint64_t
  BodyBuffer::size() const {
    std::uint64_t res = 0;
    for(const auto& segment : _segments) {
      res += std::holds_alternative<std::string>(segment) ? std::get<std::string>(segment).size() : _form.getParts()[std::get<std::size_t>(segment)].size();
    }
    return res;
  }

  BodyBuffer::int_type
  BodyBuffer::underflow() {
    while(_index < _segments.size()) {
      auto& segment = _segments[_index];
      if(std::holds_alternative<std::string>(segment)) {
	std::string& text = std::get<std::string>(segment);
	if(!_started && !text.empty()) {
	  _started = true;
	  setg(text.data(), text.data(), text.data() + text.size());
	  return traits_type::to_int_type(*gptr());
	}
      } else {
	const Part& part = _form.getParts()[std::get<std::size_t>(segment)];
	if(part.isInMemory()) {
	  if(!_started && part.size() != 0) {
	    _started = true;
	    std::string_view content = part.content();
	    char* data = const_cast<char*>(content.data()); // read only get area
	    setg(data, data, data + content.size());
	    return traits_type::to_int_type(*gptr());
	  }
	} else {
	  if(!_part) {
	    _part = part.open();
	  }
	  _part->read(_buffer.data(), static_cast<std::streamsize>(_buffer.size()));
	  const std::streamsize read = _part->gcount();
	  if(read > 0) {
	    setg(_buffer.data(), _buffer.data(), _buffer.data() + read);
	    return traits_type::to_int_type(*gptr());
	  }
	  if(_part->bad()) {
	    throw std::runtime_error("Unable to read multipart part '" + part.getName() + "'");
	  }
	}
      }
      ++_index;
      _started = false;
      _part.reset();
    }
    return traits_type::eof();
  }

  BodyBuffer::pos_type
  BodyBuffer::seekoff(off_type offset, std::ios_base::seekdir direction, std::ios_base::openmode) {
    const bool start = direction == std::ios_base::beg
      || (direction == std::ios_base::cur && _index == 0 && !_started);
    if(offset != 0 || !start) {
      return pos_type(off_type(-1));
    }
    _index = 0;
    _started = false;
    _part.reset();
    setg(nullptr, nullptr, nullptr);
    return pos_type(off_type(0));
  }

  BodyBuffer::pos_type
  BodyBuffer::seekpos(pos_type position, std::ios_base::openmode mode) {
    return seekoff(off_type(position), std::ios_base::beg, mode);
  }

  BodyInput::BodyInput(std::unique_ptr<BodyBuffer> body): std::istream(body.get()), _body(std::move(body)) {
  }

}
