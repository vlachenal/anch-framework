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
#include "cache/cacheException.hpp"
#include "cache/detail/memcachedProtocol.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

#include <map>

using anch::cache::CacheException;
using anch::cache::memcached::Response;
using anch::cache::memcached::ResponseParser;
using anch::cache::memcached::Ring;

using namespace std::chrono_literals;

namespace {

  /*!
   * Parse replies
   *
   * \param bytes the replies bytes
   *
   * \return the replies
   */
  std::vector<Response>
  parse(std::string_view bytes) {
    ResponseParser parser;
    parser.feed(bytes);
    std::vector<Response> res;
    while(std::optional<Response> reply = parser.next()) {
      res.push_back(std::move(*reply));
    }
    return res;
  }

  /*!
   * Expect a parsing error
   *
   * \param bytes the replies bytes
   * \param what what is tested
   * \param maxValueSize the maximum value size
   */
  void
  expectInvalid(std::string_view bytes, std::string_view what, std::size_t maxValueSize = 1024) {
    bool raised = false;
    try {
      ResponseParser parser(maxValueSize);
      parser.feed(bytes);
      while(parser.next()) {
      }
    } catch(const CacheException&) {
      raised = true;
    }
    anch::ut::assertThat(raised, "{} has to be refused", what);
  }

}

void
testReplies() {
  std::vector<Response> replies = parse("VA 5 t3\r\nhello\r\nEN\r\nHD\r\nNS\r\nNF\r\nEX\r\nMN\r\nSTORED\r\nERROR\r\n"
					"CLIENT_ERROR bad data chunk\r\nSERVER_ERROR out of memory\r\n");
  const std::vector<Response::Type> types = {
    Response::Type::VALUE, Response::Type::MISS, Response::Type::HEAD, Response::Type::NOT_STORED,
    Response::Type::NOT_FOUND, Response::Type::EXISTS, Response::Type::NOOP, Response::Type::STORED,
    Response::Type::ERROR, Response::Type::CLIENT_ERROR, Response::Type::SERVER_ERROR
  };
  anch::ut::assertThat(replies.size() == types.size(), "Unexpected replies count {}", replies.size());
  for(std::size_t i = 0 ; i < types.size() ; ++i) {
    anch::ut::assertThat(replies[i].type == types[i], "Unexpected reply type at {}", i);
  }
  anch::ut::assertThat(replies[0].data == "hello" && replies[0].flags == std::vector<std::string>{"t3"},
		       "Unexpected value {}", replies[0].data);
  anch::ut::assertThat(replies[9].data == "bad data chunk", "Unexpected error message {}", replies[9].data);
}

void
testFragmented() {
  const std::string value("a\r\nb\0c", 6);
  const std::string bytes = "VA 6\r\n" + value + "\r\nEN\r\n";
  ResponseParser parser;
  std::vector<Response> replies;
  for(char car : bytes) {
    parser.feed(std::string_view(&car, 1));
    while(std::optional<Response> reply = parser.next()) {
      replies.push_back(std::move(*reply));
    }
  }
  anch::ut::assertThat(replies.size() == 2, "Unexpected replies count {}", replies.size());
  anch::ut::assertTrue(replies[0].type == Response::Type::VALUE && replies[0].data == value, "Binary value");
  anch::ut::assertTrue(replies[1].type == Response::Type::MISS, "Reply after a binary value");
}

void
testInvalid() {
  expectInvalid("XX\r\n", "Unknown reply");
  expectInvalid("\r\n", "Empty reply");
  expectInvalid("VA\r\n", "Value without size");
  expectInvalid("VA -1\r\n", "Negative size");
  expectInvalid("VA 3x\r\nabc\r\n", "Invalid size");
  expectInvalid("VA 3\r\nabcd\r\n", "Value not terminated by CRLF");
  expectInvalid("VA 2048\r\n", "Value larger than the limit");
  expectInvalid(std::string(9000, 'H'), "Line without end");
}

void
testRing() {
  const std::vector<std::pair<std::string, uint16_t>> servers = {
    {"cache1", 11211}, {"cache2", 11211}, {"cache3", 11212}
  };
  Ring ring(servers);
  Ring same(servers);
  std::map<std::size_t, int> counts;
  for(int i = 0 ; i < 10000 ; ++i) {
    const std::string key = "key-" + std::to_string(i);
    const std::size_t server = ring.server(key);
    anch::ut::assertThat(server == same.server(key), "Key {} has to be on the same server", key);
    ++counts[server];
  }
  for(const auto& [server, count] : counts) {
    anch::ut::assertThat(count > 2000 && count < 4700, "Server {} has {} keys out of 10000", server, count);
  }
  // Removing a server only moves its keys
  Ring two({servers[0], servers[1]});
  for(int i = 0 ; i < 10000 ; ++i) {
    const std::string key = "key-" + std::to_string(i);
    const std::size_t server = ring.server(key);
    if(server != 2) {
      anch::ut::assertThat(two.server(key) == server, "Key {} moved from server {}", key, server);
    }
  }
  bool raised = false;
  try {
    Ring empty({});
  } catch(const CacheException&) {
    raised = true;
  }
  anch::ut::assertTrue(raised, "Ring without server has to be refused");
}

void
testKeys() {
  anch::ut::assertTrue(anch::cache::memcached::keyOf("users:42") == "users:42", "Valid key kept");
  const std::string spaces = anch::cache::memcached::keyOf("users:john doe");
  anch::ut::assertThat(spaces.starts_with("users:#") && spaces.find(' ') == std::string::npos,
		       "Key with spaces: {}", spaces);
  const std::string longKey = anch::cache::memcached::keyOf("users:" + std::string(300, 'x'));
  anch::ut::assertThat(longKey.starts_with("users:#") && longKey.size() <= 250, "Long key: {}", longKey);
  anch::ut::assertTrue(anch::cache::memcached::keyOf("users:" + std::string(300, 'y')) != longKey,
		       "Hashed keys have to be different");
  const std::string noPrefix = anch::cache::memcached::keyOf("no prefix");
  anch::ut::assertThat(noPrefix.starts_with('#'), "Key without prefix: {}", noPrefix);
  anch::ut::assertTrue(anch::cache::memcached::keyOf("") .starts_with('#'), "Empty key");
}

void
testCommands() {
  using namespace anch::cache::memcached;
  anch::ut::assertTrue(getCommand("k") == "mg k v\r\n", "mg command");
  anch::ut::assertTrue(setCommand("k", "abc", 10, false) == "ms k 3 T10\r\nabc\r\n", "ms command");
  anch::ut::assertTrue(setCommand("k", "abc", 0, true) == "ms k 3 T0 ME\r\nabc\r\n", "ms command in add mode");
  anch::ut::assertTrue(deleteCommand("k") == "md k\r\n", "md command");
  anch::ut::assertTrue(authCommand("u", "p") == "set auth 0 0 3\r\nu p\r\n", "Authentication command");
  const auto now = std::chrono::system_clock::time_point(std::chrono::seconds(1700000000));
  anch::ut::assertTrue(expirationOf(0ms, now) == 0, "No limit");
  anch::ut::assertTrue(expirationOf(1ms, now) == 1, "Rounded up to the second");
  anch::ut::assertTrue(expirationOf(1500ms, now) == 2, "Rounded up to the second");
  anch::ut::assertTrue(expirationOf(std::chrono::hours(24 * 30), now) == 2592000, "30 days: relative");
  anch::ut::assertTrue(expirationOf(std::chrono::hours(24 * 31), now) == 1700000000 + 2678400, "31 days: absolute");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH memcached protocol tests")
    .description("Test memcached replies parser, keys distribution and commands")
    .add("memcached-replies", testReplies)
    .add("memcached-fragmented", testFragmented)
    .add("memcached-invalid", testInvalid)
    .add("memcached-ring", testRing)
    .add("memcached-keys", testKeys)
    .add("memcached-commands", testCommands)
    ;
}
