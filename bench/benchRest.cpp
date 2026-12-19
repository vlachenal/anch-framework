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
#include "customers.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "codec/json.hpp"
#include "rest/api.hpp"
#include "rest/request.hpp"
#include "rest/response.hpp"
#ifdef ANCH_BENCH_NGINX
#include "rest/nginxApplication.hpp"
#endif

using anch::bench::Runner;
using anch::rest::Api;
using anch::rest::Method;
using anch::rest::Request;
using anch::rest::Response;
using model::Customer;

namespace {

  /*! Customers service of the benchmarks: data are in memory */
  struct Service {
    Customer customer = model::fullCustomer(1);
    std::vector<Customer> customers = model::customerList(1001);
  };

  /*! Service of the API built by the nginx application factory */
  Service* SERVICE = nullptr;

  /*!
   * Customers API (webservices-bench REST endpoints)
   *
   * \param service the service
   *
   * \return the API
   */
  std::unique_ptr<Api>
  makeApi(const Service& service) {
    auto api = std::make_unique<Api>();
    api->get("/rest/customer", [&service](const Request&) {
      return service.customers;
    }).produces<anch::codec::Json>();
    api->get("/rest/customer/{id}", [&service](const Request&, std::string id) -> std::optional<Customer> {
      if(id != service.customer.id) {
	return std::nullopt;
      }
      return service.customer;
    }).produces<anch::codec::Json>();
    api->post("/rest/customer", [](const Request&, anch::rest::Body<Customer> customer) {
      return Response(anch::rest::Status::CREATED).contentType("text/plain").body(customer->firstName);
    }).consumes<anch::codec::Json>();
    api->del("/rest/customer", []() {
    }).status(anch::rest::Status::OK);
    api->validate();
    return api;
  }

  /*! Request headers of webservices-bench client (and body headers) */
  const std::vector<std::pair<std::string, std::string>> HEADERS = {
    {"Host", "localhost:8080"},
    {"User-Agent", "webservices-bench-client/1.0"},
    {"Accept", "application/json"},
    {"Accept-Encoding", "gzip, deflate"},
    {"Connection", "keep-alive"},
    {"request_seq", "42"}
  };

  /*!
   * Handle request and write response body
   *
   * \param api the API
   * \param method the method
   * \param target the target
   * \param body the body (empty for none)
   *
   * \return the response body size
   */
  std::size_t
  call(Api& api, Method method, std::string_view target, const std::string& body) {
    Request request(method, target);
    for(const auto& [name, value] : HEADERS) {
      request.getHeaders().add(name, value);
    }
    if(!body.empty()) {
      request.getHeaders().add("Content-Type", "application/json");
      request.getHeaders().add("Content-Length", std::to_string(body.size()));
      request.setBody(body);
    }
    Response response = api.handle(request);
    std::string content = response.content();
    return content.size();
  }

#ifdef ANCH_BENCH_NGINX
  std::unique_ptr<Api>
  factory(std::string_view) {
    return makeApi(*SERVICE);
  }

  /*! nginx module output buffer: allocated with the request pool by nginx (not cleared) */
  std::array<char, 16 * 1024> MODULE_BUFFER;

  /*!
   * \brief nginx module simulation: request in memory, response body copied in module buffers
   */
  struct Module {
    std::vector<anch_rest_header_t> headers;
    std::string_view body;
    std::size_t offset = 0;
    unsigned int status = 0;
    std::size_t written = 0;

    static std::size_t
    read(void* ctx, char* data, std::size_t size) {
      Module& self = *static_cast<Module*>(ctx);
      const std::size_t count = std::min(size, self.body.size() - self.offset);
      std::memcpy(data, self.body.data() + self.offset, count);
      self.offset += count;
      return count;
    }

    static int
    start(void* ctx, unsigned int status, const anch_rest_header_t*, std::size_t, long long) {
      static_cast<Module*>(ctx)->status = status;
      return 0;
    }

    static std::size_t
    write(void* ctx, const char* data, std::size_t len) {
      Module& self = *static_cast<Module*>(ctx);
      const std::size_t count = std::min(len, MODULE_BUFFER.size());
      std::memcpy(MODULE_BUFFER.data(), data, count); // copy in nginx buffer
      self.written += count;
      return count;
    }
  };

  /*!
   * Handle request with nginx application bridge
   *
   * \param app the application
   * \param method the method
   * \param target the target
   * \param body the body (empty for none)
   *
   * \return the response status
   */
  unsigned int
  callNginx(void* app, std::string_view method, std::string_view target, const std::string& body) {
    Module module;
    module.body = body;
    const std::string length = std::to_string(body.size());
    module.headers.reserve(HEADERS.size() + 2);
    for(const auto& [name, value] : HEADERS) {
      module.headers.push_back(anch_rest_header_t{{name.data(), name.size()}, {value.data(), value.size()}});
    }
    if(!body.empty()) {
      module.headers.push_back(anch_rest_header_t{{"Content-Type", 12}, {"application/json", 16}});
      module.headers.push_back(anch_rest_header_t{{"Content-Length", 14}, {length.data(), length.size()}});
    }
    anch_rest_request_t request{
      .method = {method.data(), method.size()},
      .target = {target.data(), target.size()},
      .headers = module.headers.data(),
      .headers_count = module.headers.size(),
      .has_body = body.empty() ? 0 : 1,
      .body = {&module, &Module::read}
    };
    anch_rest_response_writer_t writer{
      .ctx = &module,
      .buffer_size = 16 * 1024,
      .start = &Module::start,
      .write = &Module::write
    };
    anch::rest::nginx::handle(app, &request, &writer);
    return module.status;
  }
#endif

}

int
main(int argc, char** argv) {
  Runner runner("anch-rest", argc, argv);
  Service service;
  SERVICE = &service;
  std::unique_ptr<Api> api = makeApi(service);
  const std::string customerTarget = "/rest/customer/" + *service.customer.id;
  Customer created = model::fullCustomer(2);
  created.id.reset();
  const std::string createBody = anch::json::serialize(created);

  // API (request and response in memory) +
  runner.run("api/get-customer", [&api, &customerTarget]() {
    anch::bench::keep(call(*api, Method::GET, customerTarget, ""));
  });
  runner.run("api/get-unknown-customer", [&api]() {
    anch::bench::keep(call(*api, Method::GET, "/rest/customer/unknown", ""));
  });
  runner.run("api/create-customer", [&api, &createBody]() {
    anch::bench::keep(call(*api, Method::POST, "/rest/customer", createBody));
  });
  runner.run("api/list-1001", [&api]() {
    anch::bench::keep(call(*api, Method::GET, "/rest/customer", ""));
  });
  runner.run("api/not-found", [&api]() {
    anch::bench::keep(call(*api, Method::GET, "/rest/unknown/path", ""));
  });
  // API -

#ifdef ANCH_BENCH_NGINX
  // nginx application bridge (nginx module simulated) +
  char error[256];
  void* app = anch::rest::nginx::create(&factory, nullptr, error, sizeof(error));
  if(app == nullptr) {
    std::cerr << "Unable to create nginx application: " << error << std::endl;
    return 1;
  }
  runner.run("nginx/get-customer", [app, &customerTarget]() {
    anch::bench::keep(callNginx(app, "GET", customerTarget, ""));
  });
  runner.run("nginx/create-customer", [app, &createBody]() {
    anch::bench::keep(callNginx(app, "POST", "/rest/customer", createBody));
  });
  runner.run("nginx/list-1001", [app]() {
    anch::bench::keep(callNginx(app, "GET", "/rest/customer", ""));
  });
  anch::rest::nginx::destroy(app);
  // nginx application bridge -
#endif

  return runner.finish();
}
