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
#pragma once

namespace anch::cache {

  template<typename K, typename V>
  template<typename F>
  requires std::invocable<F&> && std::convertible_to<std::invoke_result_t<F&>, V>
  V
  Cache<K, V>::getOrLoad(const K& key, F&& loader) {
    return load(key, std::function<V()>([&loader]() -> V { return std::invoke(loader); }));
  }

  template<typename K, typename V>
  V
  Cache<K, V>::load(const K& key, const std::function<V()>& loader) {
    std::optional<V> value = get(key);
    if(value) {
      return std::move(*value);
    }
    V loaded = loader();
    put(key, loaded);
    return loaded;
  }

}  // anch::cache
