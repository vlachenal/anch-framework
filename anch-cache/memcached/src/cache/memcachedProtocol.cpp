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
#include "cache/detail/memcachedProtocol.hpp"

#include "cache/cacheException.hpp"
#include "crypto/algorithms.hpp"
#include "crypto/b2t/base64.hpp"
#include "crypto/digest.hpp"

#include <algorithm>
#include <charconv>

using anch::cache::CacheException;
using anch::cache::memcached::Response;
using anch::cache::memcached::ResponseParser;
using anch::cache::memcached::Ring;

namespace {

  /*! Maximum length of a reply line */
  constexpr std::size_t MAX_LINE = 8192;

  /*! memcached default port (ketama points names) */
  constexpr uint16_t DEFAULT_PORT = 11211;

  /*! Points by server */
  constexpr std::size_t POINTS = 160;

  /*! Delay after which an expiration time is a Unix time */
  constexpr int64_t RELATIVE_LIMIT = 60 * 60 * 24 * 30;

  /*!
   * Split a line on spaces
   *
   * \param line the line
   *
   * \return the tokens
   */
  std::vector<std::string_view>
  tokens(std::string_view line) {
    std::vector<std::string_view> res;
    std::size_t pos = 0;
    while(pos < line.size()) {
      const std::size_t space = line.find(' ', pos);
      const std::size_t end = (space == std::string_view::npos) ? line.size() : space;
      if(end > pos) {
	res.push_back(line.substr(pos, end - pos));
      }
      pos = end + 1;
    }
    return res;
  }

  /*!
   * Unsigned 32 bits integer of 4 bytes of a digest (little endian)
   *
   * \param digest the digest
   * \param offset the first byte
   *
   * \return the integer
   */
  template<typename D>
  uint32_t
  littleEndian(const D& digest, std::size_t offset) {
    return static_cast<uint32_t>(std::to_integer<uint8_t>(digest[offset]))
      | (static_cast<uint32_t>(std::to_integer<uint8_t>(digest[offset + 1])) << 8)
      | (static_cast<uint32_t>(std::to_integer<uint8_t>(digest[offset + 2])) << 16)
      | (static_cast<uint32_t>(std::to_integer<uint8_t>(digest[offset + 3])) << 24);
  }

  /*!
   * Check a memcached key
   *
   * \param key the key
   *
   * \return \c true when it is valid
   */
  bool
  valid(std::string_view key) {
    return !key.empty() && key.size() <= 250 && std::all_of(key.begin(), key.end(), [](char car) {
      const unsigned char byte = static_cast<unsigned char>(car);
      return byte > 32 && byte != 127;
    });
  }

}

// ResponseParser +
ResponseParser::ResponseParser(std::size_t maxValueSize): _buffer(), _start(0), _maxValueSize(maxValueSize) {
  // Nothing to do
}

void
ResponseParser::feed(std::string_view bytes) {
  if(_start > 0 && _start >= _buffer.size() / 2) {
    _buffer.erase(0, _start);
    _start = 0;
  }
  _buffer.append(bytes);
}

std::optional<Response>
ResponseParser::next() {
  const std::string_view pending = std::string_view(_buffer).substr(_start);
  const std::size_t eol = pending.find("\r\n");
  if(eol == std::string_view::npos) {
    if(pending.size() > MAX_LINE) {
      throw CacheException("memcached: reply line too long");
    }
    return std::nullopt;
  }
  if(eol > MAX_LINE) {
    throw CacheException("memcached: reply line too long");
  }
  const std::string_view line = pending.substr(0, eol);
  std::vector<std::string_view> words = tokens(line);
  if(words.empty()) {
    throw CacheException("memcached: empty reply");
  }
  Response res;
  std::size_t consumed = eol + 2;
  const std::string_view code = words.front();
  if(code == "VA") {
    std::size_t size = 0;
    if(words.size() < 2) {
      throw CacheException("memcached: value without size");
    }
    auto [end, error] = std::from_chars(words[1].data(), words[1].data() + words[1].size(), size);
    if(error != std::errc() || end != words[1].data() + words[1].size()) {
      throw CacheException("memcached: invalid value size '" + std::string(words[1]) + '\'');
    }
    if(size > _maxValueSize) {
      throw CacheException("memcached: value of " + std::to_string(size) + " bytes is too large");
    }
    if(pending.size() - consumed < size + 2) {
      return std::nullopt;
    }
    if(pending.substr(consumed + size, 2) != "\r\n") {
      throw CacheException("memcached: value not terminated by CRLF");
    }
    res.type = Response::Type::VALUE;
    res.data = std::string(pending.substr(consumed, size));
    consumed += size + 2;
    for(std::size_t i = 2 ; i < words.size() ; ++i) {
      res.flags.emplace_back(words[i]);
    }
  } else if(code == "CLIENT_ERROR" || code == "SERVER_ERROR") {
    res.type = (code == "CLIENT_ERROR") ? Response::Type::CLIENT_ERROR : Response::Type::SERVER_ERROR;
    const std::size_t space = line.find(' ');
    res.data = (space == std::string_view::npos) ? std::string() : std::string(line.substr(space + 1));
  } else {
    if(code == "HD") {
      res.type = Response::Type::HEAD;
    } else if(code == "NS") {
      res.type = Response::Type::NOT_STORED;
    } else if(code == "EN") {
      res.type = Response::Type::MISS;
    } else if(code == "NF") {
      res.type = Response::Type::NOT_FOUND;
    } else if(code == "EX") {
      res.type = Response::Type::EXISTS;
    } else if(code == "MN") {
      res.type = Response::Type::NOOP;
    } else if(code == "STORED") {
      res.type = Response::Type::STORED;
    } else if(code == "ERROR") {
      res.type = Response::Type::ERROR;
    } else {
      throw CacheException("memcached: unexpected reply '" + std::string(line.substr(0, 64)) + '\'');
    }
    for(std::size_t i = 1 ; i < words.size() ; ++i) {
      res.flags.emplace_back(words[i]);
    }
  }
  _start += consumed;
  if(_start == _buffer.size()) {
    _buffer.clear();
    _start = 0;
  }
  return res;
}

void
ResponseParser::reset() {
  _buffer.clear();
  _start = 0;
}
// ResponseParser -

// Ring +
Ring::Ring(const std::vector<std::pair<std::string, uint16_t>>& servers): _points() {
  if(servers.empty()) {
    throw CacheException("memcached: no server");
  }
  _points.reserve(servers.size() * POINTS);
  for(std::size_t index = 0 ; index < servers.size() ; ++index) {
    const auto& [host, port] = servers[index];
    const std::string name = (port == DEFAULT_PORT) ? host : host + ':' + std::to_string(port);
    for(std::size_t i = 0 ; i < POINTS / 4 ; ++i) {
      const auto digest = anch::crypto::Digest<anch::crypto::Md5>::of(name + '-' + std::to_string(i));
      for(std::size_t part = 0 ; part < 4 ; ++part) {
	_points.emplace_back(littleEndian(digest, part * 4), index);
      }
    }
  }
  std::sort(_points.begin(), _points.end());
}

std::size_t
Ring::server(std::string_view key) const {
  const uint32_t value = hash(key);
  auto iter = std::lower_bound(_points.begin(), _points.end(), std::make_pair(value, std::size_t(0)));
  if(iter == _points.end()) {
    iter = _points.begin();
  }
  return iter->second;
}

uint32_t
Ring::hash(std::string_view key) {
  return littleEndian(anch::crypto::Digest<anch::crypto::Md5>::of(key), 0);
}
// Ring -

// Commands +
std::string
anch::cache::memcached::keyOf(std::string_view key) {
  if(valid(key)) {
    return std::string(key);
  }
  std::string res;
  const std::size_t colon = key.find(':');
  if(colon != std::string_view::npos && colon < 64 && valid(key.substr(0, colon + 1))) {
    res = std::string(key.substr(0, colon + 1));
  }
  const auto digest = anch::crypto::Digest<anch::crypto::Sha256>::of(key);
  const std::string bytes(reinterpret_cast<const char*>(digest.data()), digest.size());
  res += '#';
  res += anch::crypto::Base64::encode(bytes, anch::crypto::Base64::STD);
  return res;
}

int64_t
anch::cache::memcached::expirationOf(std::chrono::milliseconds ttl, std::chrono::system_clock::time_point now) {
  if(ttl.count() <= 0) {
    return 0;
  }
  const int64_t seconds = (ttl.count() + 999) / 1000;
  if(seconds <= RELATIVE_LIMIT) {
    return seconds;
  }
  return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count() + seconds;
}

std::string
anch::cache::memcached::getCommand(std::string_view key) {
  std::string res("mg ");
  res += key;
  res += " v\r\n";
  return res;
}

std::string
anch::cache::memcached::setCommand(std::string_view key, std::string_view value, int64_t expiration, bool add) {
  std::string res("ms ");
  res += key;
  res += ' ';
  res += std::to_string(value.size());
  res += " T";
  res += std::to_string(expiration);
  if(add) {
    res += " ME";
  }
  res += "\r\n";
  res += value;
  res += "\r\n";
  return res;
}

std::string
anch::cache::memcached::deleteCommand(std::string_view key) {
  std::string res("md ");
  res += key;
  res += "\r\n";
  return res;
}

std::string
anch::cache::memcached::authCommand(std::string_view user, std::string_view password) {
  const std::string credentials = std::string(user) + ' ' + std::string(password);
  return "set auth 0 0 " + std::to_string(credentials.size()) + "\r\n" + credentials + "\r\n";
}
// Commands -
