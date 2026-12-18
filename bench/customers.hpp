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
#pragma once

// Customers model of the benchmarks (namespace model): the one of webservices-bench (customer with address and phones), with
// constraints checked when requests are read

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "date/date.hpp"
#include "mapping.hpp"
#include "uuid.hpp"
#include "val/constraints.hpp"

namespace model {

  enum class PhoneType: int16_t {
    LANDLINE = 1,
    MOBILE = 2
  };

  struct Phone {
    std::optional<std::string> id;
    PhoneType type = PhoneType::LANDLINE;
    std::string number;
  };

  struct Address {
    std::vector<std::string> lines;
    std::string zipCode;
    std::string city;
    std::string country;
  };

  struct Customer {
    std::optional<std::string> id;
    std::string firstName;
    std::string lastName;
    std::optional<anch::date::Date> birthDate;
    std::optional<std::string> email;
    std::optional<model::Address> address;
    std::vector<model::Phone> phones;
  };

  /*!
   * Customer with every field
   *
   * \param index the customer index
   *
   * \return the customer
   */
  inline model::Customer
  fullCustomer(std::size_t index) {
    model::Customer customer;
    customer.id = anch::UUID::random().toString();
    customer.firstName = "Firstname" + std::to_string(index);
    customer.lastName = "Lastname" + std::to_string(index);
    customer.birthDate = anch::date::Date(1970 + static_cast<int32_t>(index % 50), 1 + static_cast<unsigned>(index % 12), 1 + static_cast<unsigned>(index % 28));
    customer.email = "firstname" + std::to_string(index) + ".lastname@example.com";
    customer.address = model::Address{
      .lines = {"12 rue de la Paix", "Batiment B"},
      .zipCode = "75002",
      .city = "Paris",
      .country = "France"
    };
    customer.phones.push_back(model::Phone{.id = anch::UUID::random().toString(), .type = model::PhoneType::LANDLINE, .number = "+33123456789"});
    customer.phones.push_back(model::Phone{.id = anch::UUID::random().toString(), .type = model::PhoneType::MOBILE, .number = "+33612345678"});
    return customer;
  }

  /*!
   * Customers of a list (identifier and names, as webservices-bench list)
   *
   * \param count the number of customers
   *
   * \return the customers
   */
  inline std::vector<model::Customer>
  customerList(std::size_t count) {
    std::vector<model::Customer> customers;
    customers.reserve(count);
    for(std::size_t i = 0 ; i < count ; ++i) {
      model::Customer& customer = customers.emplace_back();
      customer.id = anch::UUID::random().toString();
      customer.firstName = "Firstname" + std::to_string(i);
      customer.lastName = "Lastname" + std::to_string(i);
    }
    return customers;
  }

}

template<>
struct anch::ScalarMapping<model::PhoneType> {
  static constexpr std::array values{
    anch::ScalarValue<model::PhoneType>{model::PhoneType::LANDLINE, "LANDLINE"},
    anch::ScalarValue<model::PhoneType>{model::PhoneType::MOBILE, "MOBILE"}
  };
};

template<>
struct anch::Mapping<model::Phone> {
  static void
  registerObject(anch::ObjectMapper<model::Phone> auto& mapper) {
    mapper
      .registerField("id", &model::Phone::id)
      .registerField("type", &model::Phone::type, anch::val::required)
      .registerField("number", &model::Phone::number, anch::val::required, anch::val::minLength(4), anch::val::maxLength(20));
  }
};

template<>
struct anch::Mapping<model::Address> {
  static void
  registerObject(anch::ObjectMapper<model::Address> auto& mapper) {
    mapper
      .registerField("lines", &model::Address::lines, anch::val::maxItems(6))
      .registerField("zip_code", &model::Address::zipCode, anch::val::required, anch::val::pattern("^[0-9]{5}$"))
      .registerField("city", &model::Address::city, anch::val::required, anch::val::maxLength(64))
      .registerField("country", &model::Address::country, anch::val::required, anch::val::maxLength(64));
  }
};

template<>
struct anch::Mapping<model::Customer> {
  static void
  registerObject(anch::ObjectMapper<model::Customer> auto& mapper) {
    mapper
      .registerField("id", &model::Customer::id)
      .registerField("first_name", &model::Customer::firstName, anch::val::required, anch::val::minLength(1), anch::val::maxLength(64))
      .registerField("last_name", &model::Customer::lastName, anch::val::required, anch::val::minLength(1), anch::val::maxLength(64))
      .registerField("birth_date", &model::Customer::birthDate)
      .registerField("email", &model::Customer::email, anch::val::maxLength(128))
      .registerField("address", &model::Customer::address)
      .registerField("phones", &model::Customer::phones, anch::val::maxItems(10));
  }
};
