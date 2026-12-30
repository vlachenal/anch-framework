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

#include "ut/assert.hpp"
#include "ut/unit.hpp"

#include <stdexcept>

using anch::msg::stomp::Frame;
using anch::msg::stomp::FrameParser;

namespace {

  /*!
   * Parse a frame which has to be complete
   *
   * \param data the encoded frame
   *
   * \return the frame
   */
  Frame
  parse(std::string_view data) {
    FrameParser parser;
    parser.feed(data);
    std::optional<Frame> frame = parser.next();
    anch::ut::assertThat(frame.has_value(), "Frame expected");
    return *frame;
  }

  /*!
   * Check that a frame is refused
   *
   * \param data the encoded frame
   * \param what what is tested
   */
  void
  refused(std::string_view data, std::string_view what) {
    bool raised = false;
    try {
      FrameParser parser(1024);
      parser.feed(data);
      parser.next();
    } catch(const std::invalid_argument&) {
      raised = true;
    }
    anch::ut::assertThat(raised, "{} should be refused", what);
  }

}

void
testRoundTrip() {
  Frame frame{"SEND", {}, std::string("body\0with NUL", 13)};
  frame.add("destination", "/queue/a:b").add("x-key", "line\nbreak\\back\rreturn");
  const std::string encoded = frame.encode();
  anch::ut::assertThat(encoded.find("destination:/queue/a\\cb\n") != std::string::npos, "Colon should be escaped");
  anch::ut::assertThat(encoded.find("content-length:13\n") != std::string::npos, "content-length expected");
  Frame parsed = parse(encoded);
  anch::ut::assertThat(parsed.command == "SEND", "Unexpected command {}", parsed.command);
  anch::ut::assertThat(parsed.header("destination") == "/queue/a:b", "Unexpected destination");
  anch::ut::assertThat(parsed.header("x-key") == "line\nbreak\\back\rreturn", "Unexpected escaped header");
  anch::ut::assertThat(parsed.body == frame.body, "Body with NUL should be kept");

  // CONNECT headers are not escaped
  Frame connect{"CONNECT", {}, {}};
  connect.add("passcode", "a:b\\c");
  Frame raw = parse(connect.encode());
  anch::ut::assertThat(raw.header("passcode") == "a:b\\c", "CONNECT header should not be escaped: {}",
		       raw.header("passcode").value_or(""));
}

void
testIncremental() {
  using namespace std::string_literals;
  const std::string data = "\n\r\nMESSAGE\r\nsubscription:1\r\nsubscription:2\r\n\r\nhello\0\nRECEIPT\nreceipt-id:7\n\n\0"s;
  FrameParser parser;
  std::vector<Frame> frames;
  for(char c : data) {
    parser.feed(std::string_view(&c, 1));
    while(std::optional<Frame> frame = parser.next()) {
      frames.push_back(*frame);
    }
  }
  anch::ut::assertThat(frames.size() == 2, "Two frames expected ; found {}", frames.size());
  anch::ut::assertThat(frames[0].command == "MESSAGE" && frames[0].body == "hello", "Unexpected first frame");
  anch::ut::assertThat(frames[0].header("subscription") == "1", "First value of a repeated header expected");
  anch::ut::assertThat(frames[1].command == "RECEIPT" && frames[1].header("receipt-id") == "7",
		       "Unexpected second frame");
}

void
testInvalid() {
  refused(std::string("SEND\nkey:a\\tb\n\n", 15) + std::string(1, '\0'), "Undefined escape sequence");
  refused(std::string("SEND\nno colon\n\n") + std::string(1, '\0'), "Header without colon");
  refused(std::string("SEND\r\r\n\n") + std::string(1, '\0'), "Carriage return in command");
  refused(std::string("CONNECT\nkey:a\rb\n\n") + std::string(1, '\0'), "Carriage return in header");
  refused(std::string("SEND\ncontent-length:x\n\n") + std::string(1, '\0'), "Invalid content-length");
  refused(std::string("SEND\ncontent-length:2\n\nabc") + std::string(1, '\0'), "Body longer than content-length");
  refused(std::string("SEND\ncontent-length:4096\n\n"), "Frame larger than the maximum size");
  refused(std::string(2048, 'A'), "Headers larger than the maximum size");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH messaging STOMP frames tests")
    .description("Test STOMP 1.2 frames encoding and parsing")
    .add("msg-stomp-frame-round-trip", testRoundTrip)
    .add("msg-stomp-frame-incremental", testIncremental)
    .add("msg-stomp-frame-invalid", testInvalid)
    ;
}
