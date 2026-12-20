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
// Format plugins with an external schema (Protobuf, Thrift): codecs, selection in anch::codec::Available and
// media types of Available. Each plugin is tested when it is built (ANCH_CODEC_*_ENABLED from codec/all.hpp).
#include "codec/all.hpp"

#include <algorithm>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

#ifdef ANCH_CODEC_PROTOBUF_ENABLED
#include "pet.pb.h"
#endif
#if defined(ANCH_CODEC_THRIFT_ENABLED) && !defined(ANCH_CODEC_TEST_NO_THRIFT_COMPILER)
#include "pet_types.h"
#endif

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::codec::Available;
using anch::codec::MediaType;
using anch::codec::Side;

namespace {

  bool
  available(std::string_view essence) {
    const std::vector<MediaType> types = Available::mediaTypes();
    return std::any_of(types.begin(), types.end(), [essence](const MediaType& type) { return type.essence() == essence; });
  }

}

#ifdef ANCH_CODEC_PROTOBUF_ENABLED
using ProtoPet = anch::test::protobuf::Pet;
// Json does not handle Protobuf messages: Available selects Protobuf codecs
static_assert(!anch::codec::Serializer<anch::codec::Json, ProtoPet> && anch::codec::Serializer<anch::codec::ProtobufJson, ProtoPet>);
static_assert(Available::SERIALIZES<ProtoPet> && Available::DESERIALIZES<ProtoPet>);

void
testProtobuf() {
  ProtoPet pet;
  pet.set_id(3);
  pet.set_name("Rex");
  // Binary
  std::ostringstream binary;
  auto type = Available::serialize(pet, binary, MediaType::parseAccept("application/x-protobuf"), Side::CLIENT);
  anch::ut::assertThat(type && type->essence() == "application/x-protobuf", "Protobuf codec expected");
  ProtoPet read;
  std::istringstream binaryInput(binary.str());
  anch::ut::assertThat(Available::deserialize(read, binaryInput, *type, Side::SERVER) && read.id() == 3 && read.name() == "Rex",
		       "Unexpected binary pet");
  // JSON (ProtobufJson, not Json)
  std::ostringstream json;
  type = Available::serialize(pet, json, MediaType::parseAccept("application/json"), Side::SERVER);
  anch::ut::assertThat(type && type->essence() == "application/json" && json.str() == R"({"id":"3","name":"Rex"})",
		       "Unexpected Protobuf JSON '{}'", json.str());
  ProtoPet fromJson;
  std::istringstream jsonInput(R"({"id":"4","name":"Médor"})");
  anch::ut::assertThat(Available::deserialize(fromJson, jsonInput, MediaType("application", "json"), Side::SERVER)
		       && fromJson.id() == 4 && fromJson.name() == "Médor", "Unexpected JSON pet");
  // Without Accept: first codec which serializes Protobuf messages
  std::ostringstream first;
  type = Available::serialize(pet, first, {}, Side::SERVER);
  anch::ut::assertThat(type && type->essence() == "application/x-protobuf", "Protobuf codec expected without Accept");
  anch::ut::assertThat(available("application/x-protobuf"), "Protobuf codec expected in Available");
}
#endif

#if defined(ANCH_CODEC_THRIFT_ENABLED) && !defined(ANCH_CODEC_TEST_NO_THRIFT_COMPILER)
using ThriftPet = anch::test::thrift::Pet;
using anch::codec::ThriftProtocol;
static_assert(!anch::codec::Serializer<anch::codec::Json, ThriftPet> && Available::SERIALIZES<ThriftPet>
	      && Available::DESERIALIZES<ThriftPet>);
static_assert(std::is_same_v<anch::codec::ThriftConcreteProtocol<ThriftProtocol::COMPACT>,
			     apache::thrift::protocol::TCompactProtocolT<apache::thrift::transport::TMemoryBuffer>>
	      && std::is_same_v<anch::codec::ThriftConcreteProtocol<ThriftProtocol::BINARY, apache::thrift::transport::TTransport>,
				apache::thrift::protocol::TBinaryProtocol>
	      && std::is_same_v<anch::codec::ThriftConcreteProtocol<ThriftProtocol::JSON>, apache::thrift::protocol::TJSONProtocol>);

/*!
 * Check that the protocol created on a memory buffer is the concrete protocol (created by the library, cast here)
 *
 * \tparam P the protocol
 *
 * \return \c true when the protocol is a \c ThriftConcreteProtocol<P>
 */
template<ThriftProtocol P>
bool
isConcrete() {
  auto protocol = anch::codec::thriftProtocol(P, std::make_shared<apache::thrift::transport::TMemoryBuffer>());
  return dynamic_cast<anch::codec::ThriftConcreteProtocol<P>*>(protocol.get()) != nullptr;
}

void
testThrift() {
  // Code generated with templates and instantiated on ThriftConcreteProtocol recognizes the protocols on memory buffers
  anch::ut::assertThat(isConcrete<ThriftProtocol::BINARY>() && isConcrete<ThriftProtocol::COMPACT>() && isConcrete<ThriftProtocol::JSON>(),
		       "Protocols created on a memory buffer have to be ThriftConcreteProtocol");
  ThriftPet pet;
  pet.id = 5;
  pet.name = "Rex";
  for(ThriftProtocol protocol : {ThriftProtocol::BINARY, ThriftProtocol::COMPACT, ThriftProtocol::JSON}) {
    const std::string_view mediaType = anch::codec::thriftMediaType(protocol);
    std::ostringstream out;
    auto type = Available::serialize(pet, out, MediaType::parseAccept(mediaType), Side::CLIENT);
    anch::ut::assertThat(type && type->essence() == mediaType, "{} codec expected", mediaType);
    // Codecs write with the concrete protocol (structure generated with templates) the bytes of the generic one
    const std::string generic = anch::codec::thriftWrite(protocol, [&pet](apache::thrift::protocol::TProtocol* encoder) { pet.write(encoder); });
    anch::ut::assertThat(out.str() == generic, "{} codec has to write the bytes of the generic protocol", mediaType);
    ThriftPet read;
    std::istringstream input(out.str());
    anch::ut::assertThat(Available::deserialize(read, input, *type, Side::SERVER) && read.id == 5 && read.name == "Rex",
			 "Unexpected {} pet", mediaType);
  }
  ThriftPet invalid;
  // Truncated structure: string field 2 without its length. Field types are valid ones: libthrift converts the read
  // byte to TType without check (undefined behavior reported by UBSan for out of range values such as 0xff)
  std::istringstream garbage(std::string("\x0b\x00\x02\x00", 4));
  bool raised = false;
  try {
    Available::deserialize(invalid, garbage, MediaType("application", "vnd.apache.thrift.binary"), Side::SERVER);
  } catch(const std::invalid_argument&) {
    raised = true;
  }
  anch::ut::assertThat(raised, "Invalid Thrift structure has to raise std::invalid_argument");
  anch::ut::assertThat(available(anch::codec::thriftMediaType(anch::codec::ThriftProtocol::BINARY)), "Thrift codecs expected in Available");
}
#endif

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH codec schema plugins unit tests")
    .description("Test AnCH codec Protobuf and Thrift plugins")
#ifdef ANCH_CODEC_PROTOBUF_ENABLED
    .add("protobuf", testProtobuf)
#endif
#if defined(ANCH_CODEC_THRIFT_ENABLED) && !defined(ANCH_CODEC_TEST_NO_THRIFT_COMPILER)
    .add("thrift", testThrift)
#endif
    ;
}
