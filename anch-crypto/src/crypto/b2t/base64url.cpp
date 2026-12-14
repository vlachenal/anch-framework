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
#include "crypto/b2t/base64url.hpp"
#include "crypto/b2t/base64.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <typeinfo>

using anch::crypto::Base64;
using anch::crypto::Base64Url;


std::string
Base64Url::encode(std::span<const std::byte> data) {
  return Base64::encode(reinterpret_cast<const std::uint8_t*>(data.data()), data.size(), Base64::URL | Base64::NOPADDING);
}

std::string
Base64Url::encode(std::string_view data) {
  return encode(std::as_bytes(std::span(data.data(), data.size())));
}

std::string
Base64Url::decodeText(std::string_view text) {
  const bool alphabet = std::ranges::all_of(text, [](char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
  });
  // A last group of one character is not a byte
  if(!alphabet || text.size() % 4 == 1) {
    throw std::invalid_argument("Invalid base64url text");
  }
  std::string decoded;
  try {
    decoded = Base64::decode(text.data(), text.size(), Base64::URL | Base64::NOPADDING);
  } catch(const std::bad_cast&) {
    throw std::invalid_argument("Invalid base64url text");
  }
  // Unused bits of the last character are 0: one text per value
  if(encode(decoded) != text) {
    throw std::invalid_argument("Base64url text is not canonical");
  }
  return decoded;
}

std::vector<std::byte>
Base64Url::decode(std::string_view text) {
  const std::string decoded = decodeText(text);
  const auto* bytes = reinterpret_cast<const std::byte*>(decoded.data());
  return std::vector<std::byte>(bytes, bytes + decoded.size());
}
