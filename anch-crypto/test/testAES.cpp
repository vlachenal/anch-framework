/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2013 Vincent Lachenal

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
#include "crypto/experimental/cipher/aes128.hpp"
#include "crypto/experimental/cipher/aes192.hpp"
#include "crypto/experimental/cipher/aes256.hpp"

#include <iostream>
#include <sstream>
#include <iomanip>

#include "ut/assert.hpp"
#include "ut/unit.hpp"


std::string
formatData(uint8_t* data, std::size_t len) {
  std::ostringstream out;
  out << std::hex;
  for(std::size_t i = 0 ; i < len ; i++) {
    out << std::setw(2) << std::setfill('0') << static_cast<uint32_t>(data[i]);
  }
  return out.str();
}

std::array<uint8_t,16> input = {
  0x00,
  0x11,
  0x22,
  0x33,
  0x44,
  0x55,
  0x66,
  0x77,
  0x88,
  0x99,
  0xAA,
  0xBB,
  0xCC,
  0xDD,
  0xEE,
  0xFF
};

std::array<uint8_t,32> key;

void
startup() {
  for(uint8_t i = 0 ; i < 32 ; i++) {
    key[i] = i;
  }
}

void
testAES128() {
  std::array<uint8_t,16> decInput;
  std::array<uint8_t,16> output;
  std::cout << "AES-128 - Cipher" << std::endl;
  anch::crypto::experimental::AES128 aes128(key.data());
  std::array<uint8_t,16> expRes = {{
      0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a
    }};
  std::cout << "Encrypt " << formatData(input.data(),16) << " uisng key " << formatData(key.data(),16) << std::endl;
  aes128.cipher(input, output);
  std::cout << "Found " << formatData(output.data(),16) << std::endl;
  anch::ut::assertTrue(expRes == output);
  decInput = output;
  std::cout << std::endl << "AES-128 - Decipher" << std::endl;
  std::cout << "Decrypt " << formatData(output.data(),16) << " using key " << formatData(key.data(),16) << std::endl;
  aes128.decipher(decInput, output);
  std::cout << "Found " << formatData(output.data(),16) << std::endl;
  anch::ut::assertTrue(input == output);
}

void
testAES192() {
  std::array<uint8_t,16> decInput;
  std::array<uint8_t,16> output;
  std::cout << std::endl << "AES-192 - Cipher" << std::endl;
  anch::crypto::experimental::AES192 aes192(key.data());
  std::array<uint8_t,16> expRes = {{
      0xdd,0xa9,0x7c,0xa4,0x86,0x4c,0xdf,0xe0,0x6e,0xaf,0x70,0xa0,0xec,0x0d,0x71,0x91
    }};
  std::cout << "Encrypt " << formatData(input.data(),16) << " uisng key " << formatData(key.data(),24) << std::endl;
  aes192.cipher(input, output);
  std::cout << "Found " << formatData(output.data(),16) << std::endl;
  anch::ut::assertTrue(expRes == output);
  decInput = output;
  std::cout << std::endl << "AES-192 - Decipher" << std::endl;
  std::cout << "Decrypt " << formatData(output.data(),16) << " using key " << formatData(key.data(),24) << std::endl;
  aes192.decipher(decInput, output);
  std::cout << "Found " << formatData(output.data(),16) << std::endl;
  anch::ut::assertTrue(input == output);
}

void
testAES256() {
  std::array<uint8_t,16> decInput;
  std::array<uint8_t,16> output;
  std::cout << std::endl << "AES-256 - Cipher" << std::endl;
  anch::crypto::experimental::AES256 aes256(key.data());
  std::array<uint8_t,16> expRes = {{
      0x8e,0xa2,0xb7,0xca,0x51,0x67,0x45,0xbf,0xea,0xfc,0x49,0x90,0x4b,0x49,0x60,0x89
    }};
  std::cout << "Encrypt " << formatData(input.data(),16) << " uisng key " << formatData(key.data(),32) << std::endl;
  aes256.cipher(input, output);
  std::cout << "Found " << formatData(output.data(),16) << std::endl;
  anch::ut::assertTrue(expRes == output);
  decInput = output;
  std::cout << std::endl << "AES-256 - Decipher" << std::endl;
  std::cout << "Decrypt " << formatData(output.data(),16) << " using key " << formatData(key.data(),32) << std::endl;
  aes256.decipher(decInput, output);
  std::cout << "Found " << formatData(output.data(),16) << std::endl;
  anch::ut::assertTrue(input == output);
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH AES block unit tests")
    .description("Test AnCH AES library")
    .initialize(startup)
    .add("128", testAES128)
    .add("192", testAES192)
    .add("256", testAES256)
    ;
}
