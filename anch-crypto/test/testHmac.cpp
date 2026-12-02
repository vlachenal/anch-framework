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
#include "crypto/hash/md5.hpp"
#include "crypto/hmac.hpp"
#include "crypto/hash/sha1.hpp"
#include "crypto/hash/sha224.hpp"
#include "crypto/hash/sha256.hpp"
#include "crypto/hash/sha384.hpp"
#include "crypto/hash/sha512.hpp"

#include <iostream>
#include <sstream>
#include <fstream>
#include <iomanip>
#include <chrono>
#include <array>
#include <string>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::MD5;
using anch::crypto::SHA1;
using anch::crypto::SHA224;
using anch::crypto::SHA256;
using anch::crypto::SHA384;
using anch::crypto::SHA512;
using anch::crypto::HMAC;

const std::string KEY("key");
const std::string MSG("The quick brown fox jumps over the lazy dog");

void
testHmacMD5() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in HMAC-MD5 test" << std::endl;
  std::ostringstream out;
  start = std::chrono::high_resolution_clock::now();
  out << HMAC<MD5>(KEY, MSG);
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  std::string res = out.str();
  anch::ut::assertTrue(res == "80070713463e7749b90c2dc24911e275");
  std::cout << "Found HMAC-MD5 " << res << std::endl;
  std::cout << "HMAC-MD5 duration: " << duration.count() << "µs" << std::endl;
  std::cout << "Exit HMAC-MD5 test" << std::endl;
}

void
testHmacSHA1() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in HMAC-SHA1 test" << std::endl;
  std::ostringstream out;
  start = std::chrono::high_resolution_clock::now();
  out << HMAC<SHA1>(KEY, MSG);
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  std::string res = out.str();
  anch::ut::assertTrue(res == "de7c9b85b8b78aa6bc8a7a36f70a90701c9db4d9");
  std::cout << "Found HMAC-SHA1 " << res << std::endl;
  std::cout << "HMAC-SHA1 duration: " << duration.count() << "µs" << std::endl;
  std::cout << "Exit HMAC-SHA1 test" << std::endl;
}

void
testHmacSHA224() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in HMAC-SHA224 test" << std::endl;
  std::ostringstream out;
  start = std::chrono::high_resolution_clock::now();
  out << HMAC<SHA224>(KEY, MSG);
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  std::string res = out.str();
  anch::ut::assertTrue(res == "88ff8b54675d39b8f72322e65ff945c52d96379988ada25639747e69");
  std::cout << "Found HMAC-SHA224 " << res << std::endl;
  std::cout << "HMAC-SHA224 duration: " << duration.count() << "µs" << std::endl;
  std::cout << "Exit HMAC-SHA224 test" << std::endl;
}

void
testHmacSHA256() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in HMAC-SHA256 test" << std::endl;
  std::ostringstream out;
  start = std::chrono::high_resolution_clock::now();
  out << HMAC<SHA256>(KEY, MSG);
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  std::string res = out.str();
  anch::ut::assertTrue(res == "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8");
  std::cout << "Found HMAC-SHA256 " << res << std::endl;
  std::cout << "HMAC-SHA256 duration: " << duration.count() << "µs" << std::endl;
  std::cout << "Exit HMAC-SHA256 test" << std::endl;
}

void
testHmacSHA384() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in HMAC-SHA384 test" << std::endl;
  start = std::chrono::high_resolution_clock::now();
  auto plop = HMAC<SHA384>(KEY, MSG);
  std::ostringstream out;
  out << plop;
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  std::string res = out.str();
  anch::ut::assertTrue(res == "d7f4727e2c0b39ae0f1e40cc96f60242d5b7801841cea6fc592c5d3e1ae50700582a96cf35e1e554995fe4e03381c237");
  std::cout << "Found HMAC-SHA384 " << res << std::endl;
  std::cout << "HMAC-SHA384 duration: " << duration.count() << "µs" << std::endl;
  std::cout << "Exit HMAC-SHA384 test" << std::endl;
}

void
testHmacSHA512() {
  std::chrono::time_point<std::chrono::high_resolution_clock> start, end;
  std::chrono::microseconds duration;

  std::cout << "Enter in HMAC-SHA512 test" << std::endl;
  std::ostringstream out;
  start = std::chrono::high_resolution_clock::now();
  out << HMAC<SHA512>(KEY, MSG);
  end = std::chrono::high_resolution_clock::now();
  duration = std::chrono::duration_cast<std::chrono::microseconds>(end.time_since_epoch()) - std::chrono::duration_cast<std::chrono::microseconds>(start.time_since_epoch());
  std::string res = out.str();
  anch::ut::assertTrue(res == "b42af09057bac1e2d41708e48a902e09b5ff7f12ab428a4fe86653c73dd248fb82f948a549f7b791a5b41915ee4d1ec3935357e4e2317250d0372afa2ebeeb3a");
  std::cout << "Found HMAC-SHA512 " << res << std::endl;
  std::cout << "HMAC-SHA512 duration: " << duration.count() << "µs" << std::endl;
  std::cout << "Exit HMAC-SHA512 test" << std::endl;
}

// RFC 4231 and RFC 2202 test vectors +
/*! HMAC test vector */
struct Vector {
  /*! Key */
  std::string key;
  /*! Data */
  std::string data;
};

/*!
 * Bytes 0x01 to 0x19 (key of test case 4)
 *
 * \return the key
 */
std::string
incrementingKey() {
  std::string key;
  for(char c = 0x01 ; c <= 0x19 ; ++c) {
    key.push_back(c);
  }
  return key;
}

/*!
 * RFC 4231 test case (HMAC-SHA224 to HMAC-SHA512)
 *
 * \param number the test case number (1 to 7)
 *
 * \return the test vector
 */
Vector
rfc4231(int number) {
  switch(number) {
  case 1:
    return {std::string(20, '\x0b'), "Hi There"};
  case 2:
    return {"Jefe", "what do ya want for nothing?"};
  case 3:
    return {std::string(20, '\xaa'), std::string(50, '\xdd')};
  case 4:
    return {incrementingKey(), std::string(50, '\xcd')};
  case 5:
    return {std::string(20, '\x0c'), "Test With Truncation"};
  case 6:
    return {std::string(131, '\xaa'), "Test Using Larger Than Block-Size Key - Hash Key First"};
  default:
    return {std::string(131, '\xaa'),
	    "This is a test using a larger than block-size key and a larger than block-size data."
	    " The key needs to be hashed before being used by the HMAC algorithm."};
  }
}

/*!
 * RFC 2202 test case (HMAC-MD5 and HMAC-SHA1)
 *
 * \param number the test case number (1 to 7)
 * \param keySize the size of the keys of test cases 1, 3 and 5 (16 for MD5, 20 for SHA-1)
 *
 * \return the test vector
 */
Vector
rfc2202(int number, std::size_t keySize) {
  switch(number) {
  case 1:
    return {std::string(keySize, '\x0b'), "Hi There"};
  case 2:
    return {"Jefe", "what do ya want for nothing?"};
  case 3:
    return {std::string(keySize, '\xaa'), std::string(50, '\xdd')};
  case 4:
    return {incrementingKey(), std::string(50, '\xcd')};
  case 5:
    return {std::string(keySize, '\x0c'), "Test With Truncation"};
  case 6:
    return {std::string(80, '\xaa'), "Test Using Larger Than Block-Size Key - Hash Key First"};
  default:
    return {std::string(80, '\xaa'), "Test Using Larger Than Block-Size Key and Larger Than One Block-Size Data"};
  }
}

/*!
 * Check an HMAC against its expected hexadecimal value
 *
 * \param name the algorithm name
 * \param number the test case number
 * \param vector the test vector
 * \param expected the expected HMAC
 */
template<typename H>
void
checkHmac(const std::string& name, int number, const Vector& vector, const std::string& expected) {
  std::ostringstream out;
  out << HMAC<H>(vector.key, vector.data);
  anch::ut::assertThat(out.str() == expected, "HMAC-{} test case {}: found {}, expected {}", name, number, out.str(), expected);
}

/*!
 * Check an RFC 4231 test case with SHA-224, SHA-256, SHA-384 and SHA-512
 *
 * \param number the test case number
 * \param sha224 the expected HMAC-SHA224
 * \param sha256 the expected HMAC-SHA256
 * \param sha384 the expected HMAC-SHA384
 * \param sha512 the expected HMAC-SHA512
 */
void
checkRfc4231(int number, const std::string& sha224, const std::string& sha256,
	     const std::string& sha384, const std::string& sha512) {
  Vector vector = rfc4231(number);
  checkHmac<SHA224>("SHA224", number, vector, sha224);
  checkHmac<SHA256>("SHA256", number, vector, sha256);
  checkHmac<SHA384>("SHA384", number, vector, sha384);
  checkHmac<SHA512>("SHA512", number, vector, sha512);
}

void
testRfc4231Case1() {
  checkRfc4231(1,
	       "896fb1128abbdf196832107cd49df33f47b4b1169912ba4f53684b22",
	       "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7",
	       "afd03944d84895626b0825f4ab46907f15f9dadbe4101ec682aa034c7cebc59cfaea9ea9076ede7f4af152e8b2fa9cb6",
	       "87aa7cdea5ef619d4ff0b4241a1d6cb02379f4e2ce4ec2787ad0b30545e17cdedaa833b7d6b8a702038b274eaea3f4e4be9d914eeb61f1702e696c203a126854");
}

void
testRfc4231Case2() {
  checkRfc4231(2,
	       "a30e01098bc6dbbf45690f3a7e9e6d0f8bbea2a39e6148008fd05e44",
	       "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843",
	       "af45d2e376484031617f78d2b58a6b1b9c7ef464f5a01b47e42ec3736322445e8e2240ca5e69e2c78b3239ecfab21649",
	       "164b7a7bfcf819e2e395fbe73b56e0a387bd64222e831fd610270cd7ea2505549758bf75c05a994a6d034f65f8f0e6fdcaeab1a34d4a6b4b636e070a38bce737");
}

void
testRfc4231Case3() {
  checkRfc4231(3,
	       "7fb3cb3588c6c1f6ffa9694d7d6ad2649365b0c1f65d69d1ec8333ea",
	       "773ea91e36800e46854db8ebd09181a72959098b3ef8c122d9635514ced565fe",
	       "88062608d3e6ad8a0aa2ace014c8a86f0aa635d947ac9febe83ef4e55966144b2a5ab39dc13814b94e3ab6e101a34f27",
	       "fa73b0089d56a284efb0f0756c890be9b1b5dbdd8ee81a3655f83e33b2279d39bf3e848279a722c806b485a47e67c807b946a337bee8942674278859e13292fb");
}

void
testRfc4231Case4() {
  checkRfc4231(4,
	       "6c11506874013cac6a2abc1bb382627cec6a90d86efc012de7afec5a",
	       "82558a389a443c0ea4cc819899f2083a85f0faa3e578f8077a2e3ff46729665b",
	       "3e8a69b7783c25851933ab6290af6ca77a9981480850009cc5577c6e1f573b4e6801dd23c4a7d679ccf8a386c674cffb",
	       "b0ba465637458c6990e5a8c5f61d4af7e576d97ff94b872de76f8050361ee3dba91ca5c11aa25eb4d679275cc5788063a5f19741120c4f2de2adebeb10a298dd");
}

void
testRfc4231Case5() {
  // The RFC gives the first 128 bits: complete values are checked
  checkRfc4231(5,
	       "0e2aea68a90c8d37c988bcdb9fca6fa8099cd857c7ec4a1815cac54c",
	       "a3b6167473100ee06e0c796c2955552bfa6f7c0a6a8aef8b93f860aab0cd20c5",
	       "3abf34c3503b2a23a46efc619baef897f4c8e42c934ce55ccbae9740fcbc1af4ca62269e2a37cd88ba926341efe4aeea",
	       "415fad6271580a531d4179bc891d87a650188707922a4fbb36663a1eb16da008711c5b50ddd0fc235084eb9d3364a1454fb2ef67cd1d29fe6773068ea266e96b");
}

void
testRfc4231Case6() {
  checkRfc4231(6,
	       "95e9a0db962095adaebe9b2d6f0dbce2d499f112f2d2b7273fa6870e",
	       "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54",
	       "4ece084485813e9088d2c63a041bc5b44f9ef1012a2b588f3cd11f05033ac4c60c2ef6ab4030fe8296248df163f44952",
	       "80b24263c7c1a3ebb71493c1dd7be8b49b46d1f41b4aeec1121b013783f8f3526b56d037e05f2598bd0fd2215d6a1e5295e64f73f63f0aec8b915a985d786598");
}

void
testRfc4231Case7() {
  checkRfc4231(7,
	       "3a854166ac5d9f023f54d517d0b39dbd946770db9c2b95c9f6f565d1",
	       "9b09ffa71b942fcb27635fbcd5b0e944bfdc63644f0713938a7f51535c3a35e2",
	       "6617178e941f020d351e2f254e8fd32c602420feb0b8fb9adccebb82461e99c5a678cc31e799176d3860e6110c46523e",
	       "e37b6a775dc87dbaa4dfa9f96e5e3ffddebd71f8867289865df5a32d20cdc944b6022cac3c4982b10d5eeb55c3e4de15134676fb6de0446065c97440fa8c6a58");
}

void
testRfc2202MD5() {
  const std::array<std::string,7> expected = {
    "9294727a3638bb1c13f48ef8158bfc9d",
    "750c783e6ab0b503eaa86e310a5db738",
    "56be34521d144c88dbb8c733f0e8b3f6",
    "697eaf0aca3a3aea3a75164746ffaa79",
    "56461ef2342edc00f9bab995690efd4c",
    "6b1ab7fe4bd7bf8f0b62e6ce61b9d0cd",
    "6f630fad67cda0ee1fb1f562db3aa53e"
  };
  for(int i = 0 ; i < 7 ; ++i) {
    checkHmac<MD5>("MD5", i + 1, rfc2202(i + 1, 16), expected[static_cast<std::size_t>(i)]);
  }
}

void
testRfc2202SHA1() {
  const std::array<std::string,7> expected = {
    "b617318655057264e28bc0b6fb378c8ef146be00",
    "effcdf6ae5eb2fa2d27416d5f184df9c259a7c79",
    "125d7342b9ac11cd91a39af48aa17b4f63f175d3",
    "4c9007f4026250c6bc8414f9bf50c86c2d7235da",
    "4c1a03424b55e07fe7f27be1d58bb9324a9a5a04",
    "aa4ae5e15272d00e95705637ce8a3b55ed402112",
    "e8e99d0f45237d786d6bbaa7965c7808bbff1a91"
  };
  for(int i = 0 ; i < 7 ; ++i) {
    checkHmac<SHA1>("SHA1", i + 1, rfc2202(i + 1, 20), expected[static_cast<std::size_t>(i)]);
  }
}
// RFC 4231 and RFC 2202 test vectors -

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH HMAC unit tests")
    .description("Test AnCH HMAC library")
    .add("hmac-md5", testHmacMD5)
    .add("hmac-sha1", testHmacSHA1)
    .add("hmac-sha224", testHmacSHA224)
    .add("hmac-sha256", testHmacSHA256)
    .add("hmac-sha384", testHmacSHA384)
    .add("hmac-sha512", testHmacSHA512)
    .add("hmac-rfc4231-1", testRfc4231Case1)
    .add("hmac-rfc4231-2", testRfc4231Case2)
    .add("hmac-rfc4231-3", testRfc4231Case3)
    .add("hmac-rfc4231-4", testRfc4231Case4)
    .add("hmac-rfc4231-5", testRfc4231Case5)
    .add("hmac-rfc4231-6", testRfc4231Case6)
    .add("hmac-rfc4231-7", testRfc4231Case7)
    .add("hmac-rfc2202-md5", testRfc2202MD5)
    .add("hmac-rfc2202-sha1", testRfc2202SHA1)
    ;
}
