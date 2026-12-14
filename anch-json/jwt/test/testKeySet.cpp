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
#include "jwt/jwk.hpp"
#include "jwt/keySet.hpp"
#include "jwt/signer.hpp"
#include "jwt/verifier.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "crypto/keys.hpp"
#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::crypto::KeyType;
using anch::crypto::PrivateKey;
using anch::jwt::Algorithm;
using anch::jwt::Claims;
using anch::jwt::JwksDocument;
using anch::jwt::JwtError;
using anch::jwt::Reason;
using anch::jwt::RemoteKeySet;
using anch::jwt::RemoteKeySetOptions;
using anch::jwt::Signer;
using anch::jwt::SigningKey;
using anch::jwt::VerificationKey;
using anch::jwt::Verifier;
using anch::jwt::VerifierOptions;

// Helpers +
namespace {

  /*!
   * Issuer: signing keys, published JWK set and simulated clock
   */
  struct Issuer {
    std::vector<SigningKey> keys;
    std::atomic<int> fetches = 0;
    std::atomic<bool> available = true;
    std::optional<std::chrono::seconds> maxAge;
    std::string document;
    std::atomic<std::int64_t> seconds = 0;

    SigningKey
    addKey(const std::string& id) {
      keys.push_back(SigningKey::asymmetric(Algorithm::EDDSA, PrivateKey<>::generate(KeyType::ED25519), id));
      publish();
      return keys.back();
    }

    void
    publish() {
      std::vector<VerificationKey> published;
      for(const SigningKey& key : keys) {
	published.push_back(key.verificationKey());
      }
      document = anch::jwt::writeJwks(published);
    }

    anch::jwt::JwksFetcher
    fetcher() {
      return [this]() {
	++fetches;
	if(!available) {
	  throw std::runtime_error("issuer unavailable");
	}
	return JwksDocument{.json = document, .maxAge = maxAge};
      };
    }

    RemoteKeySetOptions
    options() {
      return RemoteKeySetOptions{.clock = [this]() { return std::chrono::steady_clock::time_point(std::chrono::seconds(seconds.load())); }};
    }

    void
    wait(std::int64_t delay) {
      seconds += delay;
    }
  };

  std::string
  token(const SigningKey& key) {
    Claims claims;
    claims.subject = "alice";
    claims.expiration = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() + 300;
    return Signer(key).sign(claims);
  }

  void
  expectRefused(const Verifier& verifier, const std::string& jwt, Reason reason, std::string_view what) {
    try {
      verifier.check(jwt);
      anch::ut::assertThat(false, "{}: token has to be refused", what);
    } catch(const JwtError& error) {
      anch::ut::assertThat(error.getReason() == reason, "{}: unexpected reason ({})", what, error.what());
    }
  }

}
// Helpers -

void
testCache() {
  Issuer issuer;
  SigningKey key = issuer.addKey("k1");
  auto keys = std::make_shared<const RemoteKeySet>(issuer.fetcher(), issuer.options());
  Verifier verifier(keys);
  anch::ut::assertTrue(issuer.fetches == 0, "JWK set has to be read at the first verification");
  for(int i = 0 ; i < 3 ; ++i) {
    verifier.check(token(key));
  }
  anch::ut::assertThat(issuer.fetches == 1, "One read expected, found {}", issuer.fetches.load());
  issuer.wait(299);
  verifier.check(token(key));
  anch::ut::assertThat(issuer.fetches == 1, "Keys are cached 5 minutes by default");
  issuer.wait(1);
  verifier.check(token(key));
  anch::ut::assertThat(issuer.fetches == 2, "Expired keys have to be read again, found {} reads", issuer.fetches.load());
  // max-age bounded by minTtl and maxTtl
  issuer.maxAge = std::chrono::seconds(5);
  issuer.wait(300);
  verifier.check(token(key));
  issuer.wait(29);
  verifier.check(token(key));
  anch::ut::assertThat(issuer.fetches == 3, "max-age is bounded by minTtl (30 s)");
  issuer.wait(1);
  issuer.maxAge = std::chrono::hours(1000);
  verifier.check(token(key));
  issuer.wait(24 * 3600 - 1);
  verifier.check(token(key));
  anch::ut::assertThat(issuer.fetches == 4, "max-age is bounded by maxTtl (24 h), found {} reads", issuer.fetches.load());
  // Copies of the verifier share the key set
  Verifier copy = verifier;
  copy.check(token(key));
  anch::ut::assertThat(issuer.fetches == 4, "Copies have to share the cache");
}

void
testRotation() {
  Issuer issuer;
  SigningKey first = issuer.addKey("k1");
  Verifier verifier(std::make_shared<const RemoteKeySet>(issuer.fetcher(), issuer.options()));
  verifier.check(token(first));
  // New key published by the issuer: read on its first token (at most one read by refresh interval)
  SigningKey second = issuer.addKey("k2");
  expectRefused(verifier, token(second), Reason::KEY, "new key just after a read");
  issuer.wait(30);
  verifier.check(token(second));
  anch::ut::assertThat(issuer.fetches == 2, "Unknown kid has to read the JWK set, found {} reads", issuer.fetches.load());
  // Unknown key of a forged token: one read by refresh interval
  SigningKey forged = SigningKey::asymmetric(Algorithm::EDDSA, PrivateKey<>::generate(KeyType::ED25519), "forged");
  expectRefused(verifier, token(forged), Reason::KEY, "forged kid");
  expectRefused(verifier, token(forged), Reason::KEY, "forged kid again");
  anch::ut::assertThat(issuer.fetches == 2, "Reads have to be limited, found {} reads", issuer.fetches.load());
  issuer.wait(30);
  expectRefused(verifier, token(forged), Reason::KEY, "forged kid after interval");
  anch::ut::assertThat(issuer.fetches == 3, "One read by interval expected, found {} reads", issuer.fetches.load());
  // Removed key
  issuer.keys.erase(issuer.keys.begin());
  issuer.publish();
  issuer.wait(300);
  verifier.check(token(second));
  expectRefused(verifier, token(first), Reason::KEY, "removed key");
}

void
testFailures() {
  Issuer issuer;
  SigningKey key = issuer.addKey("k1");
  // Unavailable at startup: one attempt by interval
  issuer.available = false;
  auto keys = std::make_shared<const RemoteKeySet>(issuer.fetcher(), issuer.options());
  Verifier verifier(keys);
  expectRefused(verifier, token(key), Reason::KEY, "unavailable issuer");
  expectRefused(verifier, token(key), Reason::KEY, "unavailable issuer again");
  anch::ut::assertThat(issuer.fetches == 1, "Attempts have to be limited, found {}", issuer.fetches.load());
  try {
    keys->refresh();
    anch::ut::assertTrue(false, "refresh has to fail");
  } catch(const JwtError& error) {
    anch::ut::assertTrue(error.getReason() == Reason::KEY, "KEY reason expected");
  }
  issuer.available = true;
  issuer.wait(30);
  verifier.check(token(key));
  // Unavailable after expiration: stale keys for staleTtl
  issuer.available = false;
  issuer.wait(300 + 3599);
  verifier.check(token(key));
  issuer.wait(1);
  expectRefused(verifier, token(key), Reason::KEY, "expired stale keys");
  // Invalid document and document without usable key keep previous keys
  issuer.available = true;
  issuer.wait(30);
  verifier.check(token(key));
  for(const char* document : {"not json", R"({"keys":[{"kty":"oct","k":"AAAA","use":"enc"}]})"}) {
    issuer.document = document;
    issuer.wait(300);
    verifier.check(token(key));
    try {
      keys->refresh();
      anch::ut::assertThat(false, "refresh of '{}' has to fail", document);
    } catch(const JwtError&) {
      // Expected
    }
  }
  // Invalid options
  for(RemoteKeySetOptions options : {RemoteKeySetOptions{.ttl = std::chrono::seconds(0)},
				     RemoteKeySetOptions{.minTtl = std::chrono::hours(2), .maxTtl = std::chrono::hours(1)}}) {
    try {
      RemoteKeySet invalid(issuer.fetcher(), options);
      anch::ut::assertTrue(false, "Invalid options have to be refused");
    } catch(const std::invalid_argument&) {
      // Expected
    }
  }
  try {
    RemoteKeySet invalid(nullptr);
    anch::ut::assertTrue(false, "Empty fetcher has to be refused");
  } catch(const std::invalid_argument&) {
    // Expected
  }
}

void
testConcurrency() {
  Issuer issuer;
  SigningKey key = issuer.addKey("k1");
  std::atomic<int> fetches = 0;
  auto keys = std::make_shared<const RemoteKeySet>([&issuer, &fetches]() {
    ++fetches;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    return JwksDocument{.json = issuer.document};
  });
  Verifier verifier(keys);
  const std::string jwt = token(key);
  std::atomic<int> verified = 0;
  std::vector<std::thread> threads;
  for(int i = 0 ; i < 8 ; ++i) {
    threads.emplace_back([&verifier, &jwt, &verified]() {
      for(int j = 0 ; j < 20 ; ++j) {
	try {
	  verifier.check(jwt);
	  ++verified;
	} catch(...) {
	  // Counted below
	}
      }
    });
  }
  for(std::thread& thread : threads) {
    thread.join();
  }
  anch::ut::assertThat(verified == 160, "Every token has to be verified, found {}", verified.load());
  anch::ut::assertThat(fetches == 1, "One read expected, found {}", fetches.load());
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH JWT key sets unit tests")
    .description("Test remote JWK sets cache and rotation")
    .add("cache", testCache)
    .add("rotation", testRotation)
    .add("failures", testFailures)
    .add("concurrency", testConcurrency)
    ;
}
