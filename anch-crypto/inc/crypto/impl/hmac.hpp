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

namespace anch::crypto {

  template<typename H>
  H HMAC(const std::string& key, const std::string& message) {
    // Treatment on key +
    // Keys longer than the block are replaced by their digest (raw bytes), shorter ones are padded with zeros
    const std::size_t block = H::getBlockSize();
    std::array<uint8_t,block> keyArray;
    keyArray.fill(0x00);
    if(key.length() > block) {
      H keyHash(key);
      std::memcpy(keyArray.data(), keyHash.digest().data(), H::getOutputSize());
    } else {
      std::memcpy(keyArray.data(), key.data(), key.length());
    }
    // Treatment on key -

    // Compute paddings +
    std::size_t msgLen = message.length();
    std::vector<uint8_t> inPad(block + msgLen);
    std::array<uint8_t, (block + H::getOutputSize())> outPad;
    // 'Magic numbers' 0x36 and 0x5c are specified in RFC2104 to have a large hamming distance
    for(std::size_t i = 0 ; i < block ; ++i) {
      inPad[i] = static_cast<uint8_t>(0x36) ^ keyArray[i];
      outPad[i] = static_cast<uint8_t>(0x5c) ^ keyArray[i];
    }
    // Compute paddings -

    // First hash +
    std::memcpy(inPad.data() + block, message.data(), msgLen);
    H inHash(inPad.data(), inPad.size());
    // First hash -

    // Second hash +
    std::memcpy(outPad.data() + block, inHash.digest().data(), H::getOutputSize());
    return H(outPad.data(), outPad.size());
    // Second hash -
  }

}
