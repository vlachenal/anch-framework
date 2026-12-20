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
#include <memory>

#include "PetStore.h"
#include "rest/api.hpp"
#include "rest/client.hpp"
#include "codec/thrift.hpp"
#include "rest/thriftRpc.hpp"
#include "rest/thriftTransport.hpp"

pets::Pet
save(pets::Pet pet) {
  pet.id = 2;
  return pet;
}

class PetStoreHandler: public pets::PetStoreIf {
public:
  void getPet(pets::Pet& pet, const int64_t id) override {
    if(id != 1) {
      pets::PetNotFound error;
      error.id = id;
      throw error;
    }
    pet.id = 1;
    pet.name = "Rex";
  }
};

bool
server() {
  anch::rest::Api api;
  //! [thrift codec]
  api.post("/pets", [](anch::rest::Body<pets::Pet> pet) { return save(*pet); })
    .consumes<anch::codec::ThriftBinary>().produces<anch::codec::ThriftBinary>();
  //! [thrift codec]
  //! [thrift rpc]
  auto handler = std::make_shared<PetStoreHandler>();          // implements generated PetStoreIf
  anch::rest::installThrift(api, "/thrift/pets", std::make_shared<pets::PetStoreProcessor>(handler)); // rest/thriftRpc.hpp
  //! [thrift rpc]
  api.validate();
  return true;
}

bool
templatesServer() {
  anch::rest::Api api;
  auto handler = std::make_shared<PetStoreHandler>();
  //! [thrift templates]
  // thrift --gen cpp:templates: processor of the binary protocol, without virtual call per value (others through TProtocol)
  using Binary = anch::codec::ThriftConcreteProtocol<anch::codec::ThriftProtocol::BINARY>;
  anch::rest::installThrift(api, "/thrift/pets", std::make_shared<pets::PetStoreProcessorT<Binary>>(handler));
  //! [thrift templates]
  api.validate();
  return true;
}

// Not called: the server of the example does not exist
void
client(anch::rest::Client& client) {
  //! [thrift client]
  pets::PetStoreClient pets(anch::rest::thriftClientProtocol(client, "/thrift/pets")); // rest/thriftTransport.hpp
  pets::Pet pet;
  pets.getPet(pet, 1); // declared exceptions are raised by the generated client
  //! [thrift client]
}

// Not called: the server of the example does not exist
void
templatesClient(anch::rest::Client& client) {
  //! [thrift templates client]
  // thrift --gen cpp:templates: client of the compact protocol, without virtual call per value
  constexpr anch::codec::ThriftProtocol COMPACT = anch::codec::ThriftProtocol::COMPACT;
  using Compact = anch::codec::ThriftConcreteProtocol<COMPACT, anch::rest::ThriftTransport>;
  pets::PetStoreClientT<Compact> pets(anch::rest::thriftClientProtocol<COMPACT>(client, "/thrift/pets"));
  //! [thrift templates client]
  pets::Pet pet;
  pets.getPet(pet, 1);
}

int
main() {
  return server() && templatesServer() ? 0 : 1;
}
