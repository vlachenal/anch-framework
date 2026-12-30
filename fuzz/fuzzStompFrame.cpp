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

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace {

  /*!
   * Headers without content-length (computed by encode)
   *
   * \param frame the frame
   *
   * \return the headers
   */
  std::vector<std::pair<std::string, std::string>>
  headers(const anch::msg::stomp::Frame& frame) {
    std::vector<std::pair<std::string, std::string>> res;
    for(const auto& header : frame.headers) {
      if(header.first != "content-length") {
	res.push_back(header);
      }
    }
    return res;
  }

}

// First byte: size of the chunks given to the parser (frames received in several parts)
extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  if(size == 0) {
    return 0;
  }
  const std::size_t chunk = static_cast<std::size_t>(data[0]) + 1;
  const std::string_view input(reinterpret_cast<const char*>(data) + 1, size - 1);
  anch::msg::stomp::FrameParser parser(65536);
  try {
    for(std::size_t pos = 0 ; pos < input.size() ; pos += chunk) {
      parser.feed(input.substr(pos, chunk));
      while(std::optional<anch::msg::stomp::Frame> frame = parser.next()) {
	// An encoded frame is parsed again as the same frame
	anch::msg::stomp::FrameParser again;
	again.feed(frame->encode());
	std::optional<anch::msg::stomp::Frame> parsed = again.next();
	if(!parsed || parsed->command != frame->command || headers(*parsed) != headers(*frame)
	   || parsed->body != frame->body) {
	  std::abort();
	}
      }
    }
  } catch(const std::invalid_argument&) {
    // Invalid frame
  }
  return 0;
}
