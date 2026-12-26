/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2014 Vincent Lachenal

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
#include "crypto/experimental/padding/ansiX923.hpp"
#include "crypto/experimental/padding/pkcs5Padding.hpp"
#include "crypto/experimental/padding/iso7816_4Padding.hpp"

#include <algorithm>
#include <initializer_list>
#include <iostream>
#include <iomanip>
#include <array>
#include <string>
#include <string.h>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::experimental::ANSIX923;
using anch::crypto::experimental::PKCS5Padding;
using anch::crypto::experimental::ISO7816_4Padding;


const std::array<uint8_t,16> INIT_DATA = {{
    0xDD,0xDD,0xDD,0xDD,0xDD,0xDD,0xDD,0xDD,0xDD,0xDD,0x01,0x01,0x01,0x01,
    0x01,0x01
  }};

std::array<uint8_t,16> data;

void
before() {
  data = INIT_DATA;
}

void
testANSIX923() {
  std::cout << "ANSI X.923" << std::endl;
  ANSIX923::pad(data.data(),10,16);
  std::cout << "Result: " << std::hex;
  for(std::size_t i = 0 ; i < 16 ; i++) {
    std::cout << "0x" << std::hex << std::setw(2) << std::setfill('0') << static_cast<uint16_t>(data[i]) << ',';
  }
  std::cout << std::endl;
  for(std::size_t i = 0 ; i < 10 ; i++) {
    anch::ut::assertTrue(data[i] == INIT_DATA[i]);
  }
  std::size_t len = ANSIX923::length(data.data(),16);
  std::cout << "Data length: " << std::dec << len << std::endl;
  anch::ut::assertTrue(len == 10);
}

void
testPKCS7() {
  std::cout << "PKCS#7" << std::endl;
  PKCS5Padding::pad(data.data(),10,16);
  std::cout << "Result: " << std::hex;
  for(std::size_t i = 0 ; i < 16 ; i++) {
    std::cout << "0x" << std::setw(2) << std::setfill('0') << static_cast<uint16_t>(data[i]) << ',';
  }
  std::cout << std::endl;
  for(std::size_t i = 0 ; i < 10 ; i++) {
    anch::ut::assertTrue(data[i] == INIT_DATA[i]);
  }
  std::size_t len = PKCS5Padding::length(data.data(),16);
  std::cout << "Data length: " << std::dec << len << std::endl;
  anch::ut::assertTrue(len == 10);
}

void
testISO7816_4() {
  std::cout << "ISO/IEC 7816-4" << std::endl;
  ISO7816_4Padding::pad(data.data(),10,16);
  std::cout << "Result: " << std::hex;
  for(std::size_t i = 0 ; i < 16 ; i++) {
    std::cout << "0x" << std::hex << std::setw(2) << std::setfill('0') << static_cast<uint16_t>(data[i]) << ',';
  }
  std::cout << std::endl;
  for(std::size_t i = 0 ; i < 10 ; i++) {
    anch::ut::assertTrue(data[i] == INIT_DATA[i]);
  }
  std::size_t len = ISO7816_4Padding::length(data.data(),16);
  std::cout << "Data length: " << std::dec << len << std::endl;
  anch::ut::assertTrue(len == 10);
}

template<typename Padding>
void
checkSizes(const std::string& name) {
  for(const uint8_t value : std::initializer_list<uint8_t>{0x00, 0x01, 0x10, 0x80}) { // data which look like a padding
    for(std::size_t size = 0 ; size < 16 ; ++size) {
      std::array<uint8_t,18> block; // the first and the last bytes are not in the block to pad
      block.fill(value);
      Padding::pad(block.data() + 1, size, 16);
      const std::size_t length = Padding::length(block.data() + 1, 16);
      anch::ut::assertThat(length == size, "{}: length {} instead of {} with {:#04x}", name, length, size, value);
      const auto isValue = [value](uint8_t byte) { return byte == value; };
      anch::ut::assertThat(std::all_of(block.data(), block.data() + 1 + size, isValue) && isValue(block.back()),
			   "{}: data modified for {} bytes with {:#04x}", name, size, value);
    }
  }
}

void
testSizes() {
  checkSizes<ANSIX923>("ANSI X.923");
  checkSizes<PKCS5Padding>("PKCS#7");
  checkSizes<ISO7816_4Padding>("ISO/IEC 7816-4");
}

// Data without valid padding: the length is the one of the block
void
testInvalid() {
  const auto length = [](auto padding, uint8_t value, uint8_t last) {
    data.fill(value);
    data.back() = last;
    return decltype(padding)::length(data.data(), 16);
  };
  for(const uint8_t last : std::initializer_list<uint8_t>{0x00, 0x11, 0xff}) { // number of bytes out of the block
    anch::ut::assertThat(length(ANSIX923(), 0x00, last) == 16, "ANSI X.923: {:#04x} accepted", last);
    anch::ut::assertThat(length(PKCS5Padding(), last, last) == 16, "PKCS#7: {:#04x} accepted", last);
  }
  for(const uint8_t last : std::initializer_list<uint8_t>{0x02, 0x10}) { // the other bytes are not the expected ones
    anch::ut::assertThat(length(ANSIX923(), 0x01, last) == 16, "ANSI X.923: other bytes accepted for {}", last);
    anch::ut::assertThat(length(PKCS5Padding(), 0x01, last) == 16, "PKCS#7: other bytes accepted for {}", last);
  }
  anch::ut::assertTrue(length(ISO7816_4Padding(), 0x00, 0x00) == 16, "ISO/IEC 7816-4: no marker");
  anch::ut::assertTrue(length(ISO7816_4Padding(), 0x80, 0x01) == 16, "ISO/IEC 7816-4: other byte after the marker");
}


void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH padding unit tests")
    .description("Test AnCH padding library")
    .beforeTest(before)
    .add("ANSIX923", testANSIX923)
    .add("PKCS7", testPKCS7)
    .add("ISO7816_4", testISO7816_4)
    .add("sizes", testSizes)
    .add("invalid", testInvalid)
    ;
}
