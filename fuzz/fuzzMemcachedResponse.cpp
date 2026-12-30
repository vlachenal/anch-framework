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

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <vector>

using anch::cache::memcached::Response;
using anch::cache::memcached::ResponseParser;

namespace {

  /*!
   * Parse replies given in chunks
   *
   * \param input the replies bytes
   * \param chunk the size of the chunks given to the parser
   * \param complete set to \c false when the input is refused
   *
   * \return the replies before an error
   */
  std::vector<Response>
  parse(std::string_view input, std::size_t chunk, bool& complete) {
    ResponseParser parser(4096);
    std::vector<Response> replies;
    complete = true;
    try {
      for(std::size_t pos = 0 ; pos < input.size() ; pos += chunk) {
	parser.feed(input.substr(pos, chunk));
	while(std::optional<Response> reply = parser.next()) {
	  replies.push_back(std::move(*reply));
	}
      }
    } catch(const anch::cache::CacheException&) {
      complete = false;
    }
    return replies;
  }

}

// First byte: size of the chunks given to the parser (replies received in several parts). Replies have to be the
// same as when the input is given at once.
extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  if(size == 0) {
    return 0;
  }
  const std::size_t chunk = static_cast<std::size_t>(data[0]) + 1;
  const std::string_view input(reinterpret_cast<const char*>(data) + 1, size - 1);
  bool chunkedComplete = false;
  bool wholeComplete = false;
  std::vector<Response> chunked = parse(input, chunk, chunkedComplete);
  std::vector<Response> whole = parse(input, input.size() + 1, wholeComplete);
  if(chunkedComplete && wholeComplete) {
    if(chunked.size() != whole.size()) {
      std::abort();
    }
    for(std::size_t i = 0 ; i < whole.size() ; ++i) {
      if(chunked[i].type != whole[i].type || chunked[i].data != whole[i].data || chunked[i].flags != whole[i].flags) {
	std::abort();
      }
    }
  }
  return 0;
}
