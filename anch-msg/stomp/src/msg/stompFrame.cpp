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
#include "msg/detail/stompFrame.hpp"

#include <charconv>
#include <stdexcept>

using anch::msg::stomp::Frame;
using anch::msg::stomp::FrameParser;

namespace {

  /*!
   * \c true for frames whose headers are not escaped
   *
   * \param command the command
   *
   * \return \c true for \c CONNECT and \c CONNECTED
   */
  bool
  raw(std::string_view command) {
    return command == "CONNECT" || command == "CONNECTED";
  }

  /*!
   * Escape a header name or value
   *
   * \param value the value
   * \param out the encoded frame
   */
  void
  escape(std::string_view value, std::string& out) {
    for(char c : value) {
      switch(c) {
      case '\\':
	out += "\\\\";
	break;
      case '\n':
	out += "\\n";
	break;
      case '\r':
	out += "\\r";
	break;
      case ':':
	out += "\\c";
	break;
      default:
	out += c;
      }
    }
  }

  /*!
   * Unescape a header name or value
   *
   * \param value the escaped value
   *
   * \return the value
   *
   * \throw std::invalid_argument on undefined escape sequence
   */
  std::string
  unescape(std::string_view value) {
    std::string res;
    res.reserve(value.size());
    for(std::size_t i = 0 ; i < value.size() ; ++i) {
      if(value[i] != '\\') {
	res += value[i];
	continue;
      }
      if(++i == value.size()) {
	throw std::invalid_argument("STOMP header ends with an escape character");
      }
      switch(value[i]) {
      case '\\':
	res += '\\';
	break;
      case 'n':
	res += '\n';
	break;
      case 'r':
	res += '\r';
	break;
      case 'c':
	res += ':';
	break;
      default:
	throw std::invalid_argument("Undefined STOMP escape sequence");
      }
    }
    return res;
  }

  /*!
   * Line without its end (\c \\n or \c \\r\\n ): other carriage returns are refused (escaped in headers)
   *
   * \param line the line with its \c \\n removed
   *
   * \return the line
   */
  std::string_view
  trimEnd(std::string_view line) {
    if(!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    return line;
  }

}

// Frame +
std::optional<std::string_view>
Frame::header(std::string_view name) const {
  for(const auto& [key, value] : headers) {
    if(key == name) {
      return std::string_view(value);
    }
  }
  return std::nullopt;
}

Frame&
Frame::add(std::string_view name, std::string_view value) {
  headers.emplace_back(name, value);
  return *this;
}

void
Frame::set(std::string_view name, std::string_view value) {
  for(auto& [key, current] : headers) {
    if(key == name) {
      current = value;
      return;
    }
  }
  headers.emplace_back(name, value);
}

std::string
Frame::encode() const {
  std::string out;
  out.reserve(command.size() + body.size() + 64 * (headers.size() + 1));
  out += command;
  out += '\n';
  const bool noEscape = raw(command);
  for(const auto& [key, value] : headers) {
    if(key == "content-length") {
      continue;
    }
    if(noEscape) {
      out += key;
      out += ':';
      out += value;
    } else {
      escape(key, out);
      out += ':';
      escape(value, out);
    }
    out += '\n';
  }
  if(!body.empty() || command == "SEND" || command == "MESSAGE" || command == "ERROR") {
    out += "content-length:";
    out += std::to_string(body.size());
    out += '\n';
  }
  out += '\n';
  out += body;
  out += '\0';
  return out;
}
// Frame -

// FrameParser +
FrameParser::FrameParser(std::size_t maxFrameSize): _buffer(), _maxFrameSize(maxFrameSize) {
  // Nothing to do
}

void
FrameParser::feed(std::string_view data) {
  _buffer.append(data);
}

std::optional<Frame>
FrameParser::next() {
  // Heart-beats and end of lines between frames
  std::size_t start = 0;
  while(start < _buffer.size() && (_buffer[start] == '\n' || _buffer[start] == '\r')) {
    ++start;
  }
  if(start > 0) {
    _buffer.erase(0, start);
  }
  if(_buffer.empty()) {
    return std::nullopt;
  }
  // Command and headers end with an empty line
  std::size_t headersEnd = std::string::npos;
  std::size_t bodyStart = 0;
  for(std::size_t pos = _buffer.find('\n') ; pos != std::string::npos ; pos = _buffer.find('\n', pos + 1)) {
    const std::size_t next = pos + 1;
    if(next < _buffer.size() && _buffer[next] == '\n') {
      headersEnd = pos;
      bodyStart = next + 1;
      break;
    }
    if(next + 1 < _buffer.size() && _buffer[next] == '\r' && _buffer[next + 1] == '\n') {
      headersEnd = pos;
      bodyStart = next + 2;
      break;
    }
  }
  if(headersEnd == std::string::npos) {
    if(_buffer.size() > _maxFrameSize) {
      throw std::invalid_argument("STOMP frame is too large");
    }
    return std::nullopt;
  }
  Frame frame;
  std::string_view head(_buffer.data(), headersEnd);
  std::size_t lineEnd = head.find('\n');
  frame.command = std::string(trimEnd(head.substr(0, lineEnd)));
  if(frame.command.empty() || frame.command.find_first_of(std::string_view("\0\r", 2)) != std::string::npos) {
    throw std::invalid_argument("Invalid STOMP command");
  }
  const bool noEscape = raw(frame.command);
  std::optional<std::size_t> contentLength;
  while(lineEnd != std::string_view::npos) {
    const std::size_t lineStart = lineEnd + 1;
    lineEnd = head.find('\n', lineStart);
    std::string_view line = trimEnd(head.substr(lineStart, lineEnd == std::string_view::npos
						? std::string_view::npos : lineEnd - lineStart));
    const std::size_t colon = line.find(':');
    if(colon == std::string_view::npos || line.find('\r') != std::string_view::npos) {
      throw std::invalid_argument("Invalid STOMP header line");
    }
    std::string name = noEscape ? std::string(line.substr(0, colon)) : unescape(line.substr(0, colon));
    std::string value = noEscape ? std::string(line.substr(colon + 1)) : unescape(line.substr(colon + 1));
    if(name == "content-length" && !contentLength) {
      std::size_t length = 0;
      const auto [ptr, error] = std::from_chars(value.data(), value.data() + value.size(), length);
      if(error != std::errc() || ptr != value.data() + value.size()) {
	throw std::invalid_argument("Invalid STOMP content-length");
      }
      if(length > _maxFrameSize) {
	throw std::invalid_argument("STOMP frame is too large");
      }
      contentLength = length;
    }
    frame.headers.emplace_back(std::move(name), std::move(value));
  }
  // Body
  std::size_t bodyEnd = 0;
  if(contentLength) {
    if(_buffer.size() - bodyStart < *contentLength + 1) {
      return std::nullopt;
    }
    bodyEnd = bodyStart + *contentLength;
    if(_buffer[bodyEnd] != '\0') {
      throw std::invalid_argument("STOMP body does not end with NUL");
    }
  } else {
    bodyEnd = _buffer.find('\0', bodyStart);
    if(bodyEnd == std::string::npos) {
      if(_buffer.size() > _maxFrameSize) {
	throw std::invalid_argument("STOMP frame is too large");
      }
      return std::nullopt;
    }
  }
  frame.body = _buffer.substr(bodyStart, bodyEnd - bodyStart);
  _buffer.erase(0, bodyEnd + 1);
  return frame;
}
// FrameParser -
