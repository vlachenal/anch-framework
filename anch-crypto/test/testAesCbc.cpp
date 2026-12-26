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
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

#include "crypto/experimental/cipher/cbc.hpp"
#include "crypto/experimental/cipher/aes128.hpp"
#include "crypto/experimental/cipher/aes192.hpp"
#include "crypto/experimental/cipher/aes256.hpp"
#include "crypto/experimental/hash/sha1.hpp"

#include "crypto/experimental/padding/pkcs5Padding.hpp"
#include "crypto/experimental/padding/iso7816_4Padding.hpp"
#include "crypto/experimental/padding/ansiX923.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::experimental::CBC;
using anch::crypto::experimental::InvalidBlockException;
using anch::crypto::experimental::AES128;
using anch::crypto::experimental::AES192;
using anch::crypto::experimental::AES256;
using anch::crypto::experimental::SHA1;
using anch::crypto::experimental::ISO7816_4Padding;
using anch::crypto::experimental::PKCS5Padding;
using anch::crypto::experimental::ANSIX923;

const std::array<uint8_t, 16> IV = { {
    'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o','p'
  } };

std::array<uint8_t,20> initHash;

std::array<uint8_t,20>
hashSHA1(const std::string& path) {
  std::cout << "Compute " << path << " hash using SHA1" << std::endl;
  std::ifstream input(path, std::ifstream::binary);
  SHA1 hash(input);
  return hash.digest();
}

void
beforeAll() {
  initHash = hashSHA1("COPYING");
}

void
testISO7816_4sequential128() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES128 and ISO7816_4 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes128.ISO7816_4.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES128,ISO7816_4Padding> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes128.ISO7816_4.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes128.ISO7816_4.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes128.ISO7816_4.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes128.ISO7816_4.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES128 and ISO7816_4 padding tests" << std::endl;
}

void
testISO7816_4parallel128() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES128 and ISO7816_4 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes128.ISO7816_4.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES128,ISO7816_4Padding> cbc(IV,3);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes128.ISO7816_4.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes128.ISO7816_4.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes128.ISO7816_4.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes128.ISO7816_4.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES128 and ISO7816_4 padding tests" << std::endl;
}

void testPKCS7sequential128() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES128 and PKCS#7 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes128.pkcs5.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES128,PKCS5Padding> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes128.pkcs5.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes128.pkcs5.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes128.pkcs5.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes128.pkcs5.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES128 and PKCS#7 padding tests" << std::endl;
}

void testPKCS7parallel128() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES128 and PKCS#7 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes128.pkcs5.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES128,PKCS5Padding> cbc(IV,2);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes128.pkcs5.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes128.pkcs5.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes128.pkcs5.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes128.pkcs5.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES128 and PKCS#7 padding tests" << std::endl;
}



void testANSIX923sequential128() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES128 and ANSIX923 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes128.ANSIX923.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES128,ANSIX923> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes128.ANSIX923.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes128.ANSIX923.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes128.ANSIX923.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes128.ANSIX923.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES128 and ANSIX923 padding tests" << std::endl;
}

void testANSIX923parallel128() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES128 and ANSIX923 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes128.ANSIX923.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES128,ANSIX923> cbc(IV,2);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes128.ANSIX923.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes128.ANSIX923.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes128.ANSIX923.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes128.ANSIX923.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES128 and ANSIX923 padding tests" << std::endl;
}

void testISO7816_4sequential192() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES192 and ISO7816_4 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes192.ISO7816_4.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES192,ISO7816_4Padding> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes192.ISO7816_4.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes192.ISO7816_4.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes192.ISO7816_4.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes192.ISO7816_4.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES192 and ISO7816_4 padding tests" << std::endl;
}

void testISO7816_4parallel192() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES192 and ISO7816_4 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes192.ISO7816_4.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES192,ISO7816_4Padding> cbc(IV,3);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes192.ISO7816_4.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes192.ISO7816_4.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes192.ISO7816_4.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes192.ISO7816_4.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES192 and ISO7816_4 padding tests" << std::endl;
}

void testPKCS7sequential192() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES192 and PKCS#7 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes192.pkcs5.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES192,PKCS5Padding> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes192.pkcs5.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes192.pkcs5.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes192.pkcs5.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes192.pkcs5.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES192 and PKCS#7 padding tests" << std::endl;
}

void testPKCS7parallel192() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES192 and PKCS#7 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes192.pkcs5.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES192,PKCS5Padding> cbc(IV,2);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes192.pkcs5.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes192.pkcs5.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes192.pkcs5.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes192.pkcs5.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES192 and PKCS#7 padding tests" << std::endl;
}



void testANSIX923sequential192() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES192 and ANSIX923 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes192.ANSIX923.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES192,ANSIX923> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes192.ANSIX923.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes192.ANSIX923.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes192.ANSIX923.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes192.ANSIX923.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES192 and ANSIX923 padding tests" << std::endl;
}

void testANSIX923parallel192() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES192 and ANSIX923 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes192.ANSIX923.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES192,ANSIX923> cbc(IV,2);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes192.ANSIX923.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes192.ANSIX923.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes192.ANSIX923.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes192.ANSIX923.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES192 and ANSIX923 padding tests" << std::endl;
}

void testISO7816_4sequential256() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES256 and ISO7816_4 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes256.ISO7816_4.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES256,ISO7816_4Padding> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes256.ISO7816_4.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes256.ISO7816_4.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes256.ISO7816_4.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes256.ISO7816_4.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES256 and ISO7816_4 padding tests" << std::endl;
}

void testISO7816_4parallel256() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES256 and ISO7816_4 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes256.ISO7816_4.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES256,ISO7816_4Padding> cbc(IV,3);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes256.ISO7816_4.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes256.ISO7816_4.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes256.ISO7816_4.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes256.ISO7816_4.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES256 and ISO7816_4 padding tests" << std::endl;
}

void testPKCS7sequential256() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES256 and PKCS#7 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes256.pkcs5.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES256,PKCS5Padding> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes256.pkcs5.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes256.pkcs5.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes256.pkcs5.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes256.pkcs5.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES256 and PKCS#7 padding tests" << std::endl;
}

void testPKCS7parallel256() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES256 and PKCS#7 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes256.pkcs5.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES256,PKCS5Padding> cbc(IV,2);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes256.pkcs5.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes256.pkcs5.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes256.pkcs5.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes256.pkcs5.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES256 and PKCS#7 padding tests" << std::endl;
}



void testANSIX923sequential256() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC sequential with AES256 and ANSIX923 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes256.ANSIX923.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES256,ANSIX923> cbc(IV);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes256.ANSIX923.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes256.ANSIX923.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes256.ANSIX923.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC sequential decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes256.ANSIX923.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with sequential AES256 and ANSIX923 padding tests" << std::endl;
}

void testANSIX923parallel256() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in CBC with parallel AES256 and ANSIX923 padding tests" << std::endl;

  std::ifstream* input = new std::ifstream("COPYING", std::ifstream::binary);
  std::ofstream cbcOutCipher("COPYING.cbc.aes256.ANSIX923.async.cipher", std::ofstream::binary);

  std::cout << "Cipher COPYING" << std::endl;
  CBC<AES256,ANSIX923> cbc(IV,2);
  start = std::chrono::high_resolution_clock::now();
  cbc.cipher(*input, cbcOutCipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutCipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel cipher duration: " << duration.count() << " µs" << std::endl;

  std::cout << "Decipher COPYING.cbc.aes256.ANSIX923.async.cipher" << std::endl;
  input = new std::ifstream("COPYING.cbc.aes256.ANSIX923.async.cipher", std::ifstream::binary);
  std::ofstream cbcOutDecipher("COPYING.cbc.aes256.ANSIX923.async.decipher");
  start = std::chrono::high_resolution_clock::now();
  cbc.decipher(*input, cbcOutDecipher, "foobar    rabooffoobar    raboof");
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  cbcOutDecipher.close();
  input->close();
  delete input;
  std::cout << "CBC parallel decipher duration: " << duration.count() << " µs" << std::endl;

  std::array<uint8_t,20> resHash = hashSHA1("COPYING.cbc.aes256.ANSIX923.async.decipher");
  anch::ut::assertTrue(initHash == resHash);

  std::cout << "Exit CBC with parallel AES256 and ANSIX923 padding tests" << std::endl;
}

void
testInvalidData() {
  const std::string key = "foobar    raboof";
  const std::string plain(100, 'x');
  std::istringstream plainInput(plain);
  std::ostringstream cipherOutput;
  CBC<AES128,PKCS5Padding>(IV).cipher(plainInput, cipherOutput, key);
  const std::string ciphered = cipherOutput.str();
  for(unsigned int nbThread : {1u, 4u}) {
    CBC<AES128,PKCS5Padding> cbc(IV, nbThread);
    // Is the data valid ? What has been written ?
    const auto decipher = [&cbc, &key](const std::string& data) {
      std::istringstream input(data);
      std::ostringstream output;
      bool valid = true;
      try {
	cbc.decipher(input, output, key);
      } catch(const InvalidBlockException&) {
	valid = false;
      }
      return std::pair(valid, output.str());
    };
    // Without block, or with 4 bytes in the last one, after 1 block then after more blocks than threads: the complete
    // blocks are written
    for(const std::size_t size : {0uz, 20uz, 100uz}) {
      const std::string expected = plain.substr(0, size - size % AES128::getBlockSize());
      anch::ut::assertThat(decipher(ciphered.substr(0, size)) == std::pair(false, expected),
			   "Wrong result for {} bytes with {} thread(s)", size, nbThread);
    }
    anch::ut::assertThat(decipher(ciphered) == std::pair(true, plain),
			 "Valid data are refused after invalid ones with {} thread(s)", nbThread);
  }
}

void
testReadError() {
  for(unsigned int nbThread : {1u, 4u}) {
    CBC<AES128,PKCS5Padding> cbc(IV, nbThread);
    std::ifstream directory("."); // it can be opened, but not read
    std::ostringstream output;
    cbc.decipher(directory, output, "foobar    raboof");
    anch::ut::assertThat(directory.bad() && output.str().empty(), "Directory deciphered with {} thread(s)", nbThread);
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH AES CBC unit tests")
    .description("Test AnCH CBC ECB library")
    .initialize(beforeAll)
    .add("ISO7816_4-sequential-128", testISO7816_4sequential128)
    .add("ISO7816_4-parallel-128", testISO7816_4parallel128)
    .add("PKCS7-sequential-128", testPKCS7sequential128)
    .add("PKCS7-parallel-128", testPKCS7parallel128)
    .add("ANSIX923-sequential-128", testANSIX923sequential128)
    .add("ANSIX923-parallel-128", testANSIX923parallel128)
    .add("ISO7816_4-sequential-192", testISO7816_4sequential192)
    .add("ISO7816_4-parallel-192", testISO7816_4parallel192)
    .add("PKCS7-sequential-192", testPKCS7sequential192)
    .add("PKCS7-parallel-192", testPKCS7parallel192)
    .add("ANSIX923-sequential-192", testANSIX923sequential192)
    .add("ANSIX923-parallel-192", testANSIX923parallel192)
    .add("ISO7816_4-sequential-256", testISO7816_4sequential256)
    .add("ISO7816_4-parallel-256", testISO7816_4parallel256)
    .add("PKCS7-sequential-256", testPKCS7sequential256)
    .add("PKCS7-parallel-256", testPKCS7parallel256)
    .add("ANSIX923-sequential-256", testANSIX923sequential256)
    .add("ANSIX923-parallel-256", testANSIX923parallel256)
    .add("invalid-data", testInvalidData)
    .add("read-error", testReadError)
    ;
}
