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
#include "cache/localCache.hpp"

#include <iostream>
#include <memory>
#include <string>

using namespace std::chrono_literals;

namespace {

  /*!
   * User profile, loaded from a slow source
   */
  struct Profile {
    /*! Identifier */
    int id;
    /*! Name */
    std::string name;
  };

  /*!
   * Load a profile from its source (database, remote service, ...)
   *
   * \param id the identifier
   *
   * \return the profile
   */
  std::shared_ptr<const Profile>
  loadProfile(int id) {
    return std::make_shared<const Profile>(Profile{id, "user-" + std::to_string(id)});
  }

}

int
main() {
  //! [local]
  // Immutable values shared by the cache and its readers: no copy of the profile
  anch::cache::LocalCacheOptions<int, std::shared_ptr<const Profile>> options;
  options.maximumSize = 10000;
  options.expireAfterWrite = 5min;
  anch::cache::LocalCache<int, std::shared_ptr<const Profile>> profiles(options);

  // Loaded once, even when several threads request it at the same time
  std::shared_ptr<const Profile> profile = profiles.getOrLoad(42, []() { return loadProfile(42); });
  std::cout << profile->name << std::endl;

  // Invalidated when the source changes
  profiles.remove(42);
  //! [local]

  //! [interface]
  // Code which only needs a cache uses the common API: local and distributed caches are interchangeable
  anch::cache::Cache<int, std::shared_ptr<const Profile>>& cache = profiles;
  if(!cache.get(7)) {
    cache.put(7, loadProfile(7), 30s);
  }
  //! [interface]

  //! [stats]
  anch::cache::CacheStats stats = profiles.stats();
  std::cout << "hits: " << stats.hits << ", misses: " << stats.misses << ", loads: " << stats.loads << std::endl;
  //! [stats]
  return 0;
}
