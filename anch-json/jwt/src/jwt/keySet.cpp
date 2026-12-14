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
#include "jwt/keySet.hpp"

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <utility>

#include "jwt/error.hpp"
#include "jwt/jwk.hpp"

using anch::jwt::JwksDocument;
using anch::jwt::JwksFetcher;
using anch::jwt::JwtError;
using anch::jwt::KeySet;
using anch::jwt::Reason;
using anch::jwt::RemoteKeySet;
using anch::jwt::RemoteKeySetOptions;
using anch::jwt::StaticKeySet;
using anch::jwt::VerificationKey;

using Keys = std::shared_ptr<const std::vector<VerificationKey>>;

// Key set +
KeySet::~KeySet() {
  // Nothing to do
}
// Key set -

// Static key set +
StaticKeySet::StaticKeySet(std::vector<VerificationKey> keys):
  _keys(std::make_shared<const std::vector<VerificationKey>>(std::move(keys))) {
  if(_keys->empty()) {
    throw std::invalid_argument("JWT key set without key");
  }
}

Keys
StaticKeySet::keys(const std::optional<std::string>&) const {
  return _keys;
}
// Static key set -

// Remote key set +
RemoteKeySet::RemoteKeySet(JwksFetcher fetcher, RemoteKeySetOptions options):
  _fetcher(std::move(fetcher)),
  _options(std::move(options)),
  _fetchMutex(),
  _mutex(),
  _keys(),
  _expiration(),
  _lastAttempt() {
  if(!_fetcher) {
    throw std::invalid_argument("JWK set without reader");
  }
  const std::chrono::seconds zero(0);
  if(_options.ttl <= zero || _options.minTtl <= zero || _options.refreshInterval < zero || _options.staleTtl < zero
     || _options.minTtl > _options.maxTtl) {
    throw std::invalid_argument("Invalid JWK set cache durations");
  }
}

std::chrono::steady_clock::time_point
RemoteKeySet::now() const {
  return _options.clock ? _options.clock() : std::chrono::steady_clock::now();
}

bool
RemoteKeySet::fetch(bool force) const {
  const auto start = now();
  {
    std::lock_guard lock(_mutex);
    if(!force && _lastAttempt && start - *_lastAttempt < _options.refreshInterval) {
      return false;
    }
    _lastAttempt = start;
  }
  std::shared_ptr<const std::vector<VerificationKey>> keys;
  std::chrono::seconds ttl = _options.ttl;
  try {
    JwksDocument document = _fetcher();
    keys = std::make_shared<const std::vector<VerificationKey>>(anch::jwt::readJwks(document.json));
    if(document.maxAge) {
      ttl = std::clamp(*document.maxAge, _options.minTtl, _options.maxTtl);
    }
  } catch(const std::exception& error) {
    if(force) {
      throw JwtError(Reason::KEY, std::string("JWK set can not be read: ") + error.what());
    }
    return false;
  }
  if(keys->empty()) {
    if(force) {
      throw JwtError(Reason::KEY, "JWK set has no usable key");
    }
    return false;
  }
  std::lock_guard lock(_mutex);
  _keys = std::move(keys);
  _expiration = now() + ttl;
  return true;
}

void
RemoteKeySet::refresh() const {
  std::lock_guard fetchLock(_fetchMutex);
  fetch(true);
}

Keys
RemoteKeySet::keys(const std::optional<std::string>& keyId) const {
  auto current = [this]() {
    std::lock_guard lock(_mutex);
    return std::pair(_keys, _expiration);
  };
  auto known = [&keyId](const Keys& keys) {
    return !keyId || std::ranges::any_of(*keys, [&keyId](const VerificationKey& key) { return key.getId() == keyId; });
  };
  auto [keys, expiration] = current();
  if(keys && now() < expiration && known(keys)) {
    return keys;
  }
  // Expired keys, unknown key or no key: one thread reads the JWK set
  {
    std::unique_lock fetchLock(_fetchMutex, std::defer_lock);
    if(keys) {
      // Current keys are used while another thread reads the JWK set
      if(fetchLock.try_lock()) {
	fetch(false);
      }
    } else {
      fetchLock.lock();
      if(!current().first) {
	fetch(false);
      }
    }
  }
  std::tie(keys, expiration) = current();
  if(!keys) {
    throw JwtError(Reason::KEY, "JWK set is not available");
  }
  if(now() >= expiration + _options.staleTtl) {
    throw JwtError(Reason::KEY, "JWK set has expired and can not be read");
  }
  return keys;
}
// Remote key set -
