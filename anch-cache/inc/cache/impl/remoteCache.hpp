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

#include <sstream>
#include <type_traits>

namespace anch::cache {

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  RemoteCache<K, V, C>::RemoteCache(std::shared_ptr<anch::cache::Store> store, std::string name):
    _store(std::move(store)), _name(std::move(name)), _loading(), _mutex() {
    if(!_store) {
      throw anch::cache::CacheException("Cache " + _name + " has no store");
    }
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  std::optional<V>
  RemoteCache<K, V, C>::get(const K& key) {
    const std::string storeKey = keyOf(key);
    std::optional<std::string> bytes = guard("get", [this, &storeKey]() { return _store->get(storeKey); },
					     std::optional<std::string>());
    if(!bytes) {
      return std::nullopt;
    }
    return decode(storeKey, *bytes);
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  std::vector<std::optional<V>>
  RemoteCache<K, V, C>::getAll(const std::vector<K>& keys) {
    std::vector<std::string> storeKeys;
    storeKeys.reserve(keys.size());
    for(const K& key : keys) {
      storeKeys.push_back(keyOf(key));
    }
    std::vector<std::optional<std::string>> values = guard("getAll", [this, &storeKeys]() {
      return _store->getAll(storeKeys);
    }, std::vector<std::optional<std::string>>(keys.size()));
    std::vector<std::optional<V>> res;
    res.reserve(keys.size());
    for(std::size_t i = 0 ; i < storeKeys.size() ; ++i) {
      if(i < values.size() && values[i]) {
	res.push_back(decode(storeKeys[i], *values[i]));
      } else {
	res.emplace_back();
      }
    }
    return res;
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  void
  RemoteCache<K, V, C>::put(const K& key, const V& value) {
    put(key, value, _store->ttl());
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  void
  RemoteCache<K, V, C>::put(const K& key, const V& value, std::chrono::milliseconds ttl) {
    const std::string storeKey = keyOf(key);
    const std::string bytes = encode(value);
    guard("put", [this, &storeKey, &bytes, ttl]() { _store->set(storeKey, bytes, ttl); });
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  bool
  RemoteCache<K, V, C>::putIfAbsent(const K& key, const V& value) {
    const std::string storeKey = keyOf(key);
    const std::string bytes = encode(value);
    return guard("putIfAbsent", [this, &storeKey, &bytes]() { return _store->add(storeKey, bytes, _store->ttl()); },
		 false);
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  void
  RemoteCache<K, V, C>::remove(const K& key) {
    const std::string storeKey = keyOf(key);
    guard("remove", [this, &storeKey]() { _store->remove(storeKey); });
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  std::string
  RemoteCache<K, V, C>::keyOf(const K& key) const {
    if constexpr(std::is_convertible_v<const K&, std::string_view>) {
      return _name + ':' + std::string(std::string_view(key));
    } else {
      return _name + ':' + std::format("{}", key);
    }
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  const std::string&
  RemoteCache<K, V, C>::name() const {
    return _name;
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  const std::shared_ptr<anch::cache::Store>&
  RemoteCache<K, V, C>::store() const {
    return _store;
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  V
  RemoteCache<K, V, C>::load(const K& key, const std::function<V()>& loader) {
    std::optional<V> value = get(key);
    if(value) {
      return std::move(*value);
    }
    const std::string storeKey = keyOf(key);
    std::promise<V> promise;
    std::shared_future<V> pending;
    {
      std::lock_guard<std::mutex> lock(_mutex);
      auto iter = _loading.find(storeKey);
      if(iter != _loading.end()) {
	pending = iter->second;
      } else {
	_loading.emplace(storeKey, promise.get_future().share());
      }
    }
    if(pending.valid()) {
      return pending.get();
    }
    try {
      V loaded = loader();
      put(key, loaded);
      {
	std::lock_guard<std::mutex> lock(_mutex);
	_loading.erase(storeKey);
      }
      promise.set_value(loaded);
      return loaded;
    } catch(...) {
      {
	std::lock_guard<std::mutex> lock(_mutex);
	_loading.erase(storeKey);
      }
      promise.set_exception(std::current_exception());
      throw;
    }
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  std::string
  RemoteCache<K, V, C>::encode(const V& value) {
    std::ostringstream out;
    anch::codec::serialize<C>(value, out, anch::codec::contentTypeOf<C>(value), anch::codec::Side::CLIENT);
    return std::move(out).str();
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  std::optional<V>
  RemoteCache<K, V, C>::decode(const std::string& key, const std::string& bytes) {
    V value{};
    try {
      std::istringstream input(bytes);
      const anch::codec::MediaType contentType = anch::codec::MediaType::parse(C::mediaType())
	.value_or(anch::codec::MediaType("application", "octet-stream"));
      anch::codec::deserialize<C>(value, input, contentType, anch::codec::Side::SERVER);
    } catch(const std::exception& error) {
      anch::cache::detail::invalidValue(_name, key, error);
      guard("remove", [this, &key]() { _store->remove(key); });
      return std::nullopt;
    }
    return value;
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  template<typename R, typename F>
  R
  RemoteCache<K, V, C>::guard(std::string_view operation, F&& call, R fallback) {
    try {
      return call();
    } catch(const anch::cache::CacheException& error) {
      if(_store->failures() == anch::cache::Failures::THROW) {
	throw;
      }
      anch::cache::detail::failure(_name, operation, error);
      return fallback;
    }
  }

  template<typename K, typename V, typename C>
  requires anch::codec::Serializer<C, V> && anch::codec::Deserializer<C, V> && std::default_initializable<V>
  template<typename F>
  void
  RemoteCache<K, V, C>::guard(std::string_view operation, F&& call) {
    try {
      call();
    } catch(const anch::cache::CacheException& error) {
      if(_store->failures() == anch::cache::Failures::THROW) {
	throw;
      }
      anch::cache::detail::failure(_name, operation, error);
    }
  }

}  // anch::cache
