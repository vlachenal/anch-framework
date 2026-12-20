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

#include <cstddef>
#include <cstdint>
#include <format>
#include <sstream>
#include <string>
#include <string_view>

#include "codec/thrift.hpp"

#include "customers_types.h"

namespace th = anch::bench::thrift;

namespace {

  /*!
   * Customer identifier (UUID format)
   *
   * \param index the customer index
   *
   * \return the identifier
   */
  std::string
  identifier(std::size_t index) {
    return std::format("{:08x}-0000-4000-8000-{:012x}", index, index);
  }

  /*!
   * Customers of a list (identifier and names, as webservices-bench list)
   *
   * \param count the number of customers
   *
   * \return the customers
   */
  th::Customers
  customerList(std::size_t count) {
    th::Customers list;
    list.customers.reserve(count);
    for(std::size_t i = 0 ; i < count ; ++i) {
      th::Customer& customer = list.customers.emplace_back();
      customer.__set_id(identifier(i));
      customer.__set_firstName("Firstname" + std::to_string(i));
      customer.__set_lastName("Lastname" + std::to_string(i));
    }
    return list;
  }

  /*!
   * Customers with every field
   *
   * \param count the number of customers
   *
   * \return the customers
   */
  th::Customers
  fullCustomers(std::size_t count) {
    th::Customers list = customerList(count);
    for(std::size_t i = 0 ; i < count ; ++i) {
      th::Customer& customer = list.customers[i];
      customer.__set_birthDate(static_cast<int64_t>(i) * 86'400'000);
      customer.__set_email("firstname" + std::to_string(i) + ".lastname@example.com");
      th::Address address;
      address.__set_lines({"12 rue de la Paix", "Batiment B"});
      address.__set_zipCode("75002");
      address.__set_city("Paris");
      address.__set_country("France");
      customer.__set_address(address);
      th::Phone landline;
      landline.__set_id(identifier(2 * i));
      landline.__set_type(th::PhoneType::LANDLINE);
      landline.__set_number("+33123456789");
      th::Phone mobile;
      mobile.__set_id(identifier(2 * i + 1));
      mobile.__set_type(th::PhoneType::MOBILE);
      mobile.__set_number("+33612345678");
      customer.__set_phones({landline, mobile});
    }
    return list;
  }

  /*!
   * Write and read customers with a codec
   *
   * \tparam Codec the Thrift codec
   *
   * \param runner the benchmarks runner
   * \param name the benchmark name suffix
   * \param customers the customers
   */
  template<typename Codec>
  void
  benchCodec(anch::bench::Runner& runner, std::string_view name, const th::Customers& customers) {
    std::ostringstream out;
    Codec::serialize(customers, out);
    const std::string encoded = out.str();
    runner.run(std::format("serialize/{}", name), [&customers, &out]() {
      out.str("");
      Codec::serialize(customers, out);
      anch::bench::keep(out);
    });
    runner.run(std::format("deserialize/{}", name), [&encoded]() {
      std::istringstream input(encoded);
      th::Customers res;
      Codec::deserialize(res, input, anch::codec::Side::CLIENT);
      anch::bench::keep(res);
    });
  }

}

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-codec-thrift", argc, argv);
  // Structures generated with the templates option: written and read with the concrete protocol of each codec
  const th::Customers list = customerList(1001);
  benchCodec<anch::codec::ThriftCompact>(runner, "list-1001-compact", list);
  benchCodec<anch::codec::ThriftBinary>(runner, "list-1001-binary", list);
  benchCodec<anch::codec::ThriftCompact>(runner, "full-100-compact", fullCustomers(100));
  return runner.finish();
}
