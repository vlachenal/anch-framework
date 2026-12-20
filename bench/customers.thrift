// AnCH micro-benchmarks: customers (as webservices-bench) for anch-codec-thrift
namespace cpp anch.bench.thrift

enum PhoneType {
  LANDLINE = 1,
  MOBILE = 2
}

struct Phone {
  1: optional string id,
  2: optional PhoneType type,
  3: optional string number
}

struct Address {
  1: optional list<string> lines,
  2: optional string zipCode,
  3: optional string city,
  4: optional string country
}

struct Customer {
  1: optional string id,
  2: optional string firstName,
  3: optional string lastName,
  4: optional i64 birthDate,
  5: optional string email,
  6: optional Address address,
  7: optional list<Phone> phones
}

// Codecs read and write structures: list of customers
struct Customers {
  1: list<Customer> customers
}
