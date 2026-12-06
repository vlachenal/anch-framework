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
#include "cache/remoteCache.hpp"
#include "cache/storeFactory.hpp"
#include "codec/text.hpp"

#include <iostream>
#include <string>

using namespace std::chrono_literals;

int
main() {
  //! [factory]
  // Stores added by code ; StoreFactory::fromConfiguration() reads the anch::cache section of the application
  // configuration ([anch::cache.<name>] with a driver key)
  anch::cache::StoreFactory factory;
  anch::cache::StoreConfiguration configuration;
  configuration.name = "sessions";
  configuration.driver = "memory";       // memcached in production: servers=cache1:11211,cache2:11211
  configuration.parameters = {{"ttl", "1800000"}};
  factory.add(configuration);
  std::shared_ptr<anch::cache::Store> store = factory.store("sessions");
  //! [factory]

  //! [remote]
  // Values serialized by a codec of anch-codec, keys prefixed by the cache name ("names:42")
  anch::cache::RemoteCache<int, std::string, anch::codec::Text> names(store, "names");
  names.put(42, "alice");
  std::string name = names.getOrLoad(7, []() { return std::string("bob"); });
  std::cout << names.get(42).value_or("<none>") << ' ' << name << std::endl;
  names.remove(42);
  //! [remote]
  return 0;
}
