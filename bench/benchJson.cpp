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

#include <sstream>
#include <string>
#include <vector>

#include "json/json.hpp"

using model::Customer;

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-json", argc, argv);

  // Server options: constraints are checked on reading
  anch::json::MappingOptions options;
  options.deserialize_check_constraints = true;
  options.max_payload = 2 * 1024 * 1024;

  // One customer +
  const Customer customer = model::fullCustomer(1);
  const std::string customerJson = anch::json::serialize(customer, options);
  runner.run("serialize/customer-string", [&customer, &options]() {
    std::string json = anch::json::serialize(customer, options);
    anch::bench::keep(json);
  });
  std::ostringstream out;
  runner.run("serialize/customer-stream", [&customer, &options, &out]() {
    out.str("");
    anch::json::serialize(customer, out, options);
    anch::bench::keep(out);
  });
  runner.run("deserialize/customer", [&customerJson, &options]() {
    std::istringstream input(customerJson);
    Customer res;
    anch::json::deserialize(res, input, options);
    anch::bench::keep(res);
  });
  anch::json::MappingOptions unchecked = options;
  unchecked.deserialize_check_constraints = false;
  runner.run("deserialize/customer-unchecked", [&customerJson, &unchecked]() {
    std::istringstream input(customerJson);
    Customer res;
    anch::json::deserialize(res, input, unchecked);
    anch::bench::keep(res);
  });
  // One customer -

  // Customers list (1001 customers: identifier and names) +
  const std::vector<Customer> customers = model::customerList(1001);
  const std::string listJson = anch::json::serialize(customers, options);
  runner.run("serialize/list-1001-stream", [&customers, &options, &out]() {
    out.str("");
    anch::json::serialize(customers, out, options);
    anch::bench::keep(out);
  });
  runner.run("deserialize/list-1001", [&listJson, &options]() {
    std::istringstream input(listJson);
    std::vector<Customer> res;
    anch::json::deserialize(res, input, options);
    anch::bench::keep(res);
  });
  // Customers list -

  // Full customers list (100 customers with every field) +
  std::vector<Customer> full;
  for(std::size_t i = 0 ; i < 100 ; ++i) {
    full.push_back(model::fullCustomer(i));
  }
  const std::string fullJson = anch::json::serialize(full, options);
  runner.run("serialize/full-100-stream", [&full, &options, &out]() {
    out.str("");
    anch::json::serialize(full, out, options);
    anch::bench::keep(out);
  });
  runner.run("deserialize/full-100", [&fullJson, &options]() {
    std::istringstream input(fullJson);
    std::vector<Customer> res;
    anch::json::deserialize(res, input, options);
    anch::bench::keep(res);
  });
  // Full customers list -

  runner.note(std::format("customer: {} bytes, list: {} bytes, full list: {} bytes", customerJson.size(), listJson.size(), fullJson.size()));
  return runner.finish();
}
