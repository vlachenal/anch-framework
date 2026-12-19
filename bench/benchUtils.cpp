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
#include "bench.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <string>

#include "convert.hpp"
#include "resourcePool.hpp"
#include "stringUtils.hpp"
#include "threadPool.hpp"

namespace {

  /*! Pooled resource */
  struct Resource {
    std::uint64_t uses = 0;

    bool
    isValid() const noexcept {
      return true;
    }
  };

  /*! Pooled resources configuration */
  struct ResourceConfig {
  };

  std::shared_ptr<Resource>
  makeResource(const ResourceConfig&) {
    return std::make_shared<Resource>();
  }

  using Pool = anch::ResourcePool<Resource, ResourceConfig, makeResource>;

}

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-utils", argc, argv);

  // Resource pool +
  {
    Pool pool(ResourceConfig{}, 4, 4, std::chrono::seconds(30));
    runner.run("pool/borrow-release", [&pool]() {
      anch::PoolableResource<Resource> res = pool.borrowResource();
      ++res.get().uses;
    });
    runner.runThreads("pool/borrow-release-8-threads-4-resources", 8, 50'000, [&pool]() {
      anch::PoolableResource<Resource> res = pool.borrowResource();
      ++res.get().uses;
    });
  }
  // Resource pool -

  // Thread pool +
  {
    anch::ThreadPool pool(4);
    std::atomic<std::uint64_t> done(0);
    runner.run("thread-pool/1000-tasks", [&pool, &done]() {
      pool.start();
      for(int i = 0 ; i < 1000 ; ++i) {
	pool.add([&done]() { done.fetch_add(1, std::memory_order_relaxed); });
      }
      pool.awaitTermination(std::chrono::milliseconds(0));
    });
  }
  // Thread pool -

  // Strings +
  const std::string encoded = "/rest/customer/2f1d3a6e-%C3%A9t%C3%A9%20caf%C3%A9/phones";
  runner.run("string/percent-decode", [&encoded]() {
    std::optional<std::string> decoded = anch::percentDecode(encoded);
    anch::bench::keep(decoded);
  });
  const std::string plain = "l'\xC3\xA9t\xC3\xA9 \xC3\xA0 Paris: 25 euros & co";
  runner.run("string/percent-encode", [&plain]() {
    std::string res = anch::percentEncode(plain);
    anch::bench::keep(res);
  });
  const std::string number = "-1234567890123";
  runner.run("convert/try-convert-int64", [&number]() {
    std::expected<int64_t, std::errc> value = anch::tryConvert<int64_t>(number);
    anch::bench::keep(value);
  });
  // Strings -

  return runner.finish();
}
