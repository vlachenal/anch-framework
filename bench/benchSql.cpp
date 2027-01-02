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

#include <cstdint>
#include <cstdlib>
#include <regex>
#include <string>
#include <vector>

#include "mapping.hpp"
#include "sql/connection.hpp"
#include "sql/resultSet.hpp"
#include "sql/sqlConnectionFactory.hpp"
#include "sql/sqlSharedLibraries.hpp"
#include "uuid.hpp"

using anch::bench::Runner;
using anch::sql::Connection;
using anch::sql::Parameters;
using anch::sql::ResultSet;
using anch::sql::SqlConnectionConfiguration;
using anch::sql::SqlConnectionPool;

namespace {

  /*! Number of customers in database */
  constexpr std::size_t CUSTOMERS = 1001;

  /*! Customer row */
  struct Row {
    std::string id;
    std::string firstName;
    std::string lastName;
    std::string email;
  };

}

/*! Customer row read by columns names ( \c queryList ) */
template<>
struct anch::Mapping<Row> {
  static void
  registerObject(anch::ObjectMapper<Row> auto& mapper) {
    mapper
      .registerField("id", &Row::id)
      .registerField("first_name", &Row::firstName)
      .registerField("last_name", &Row::lastName)
      .registerField("email", &Row::email);
  }
};

namespace {

  /*! Phone of a customer */
  struct Phone {
    int16_t type;
    std::string number;
  };

  /*! Phone parameters (identifier generated) */
  void
  phoneParameters(Parameters& params, const std::string& customerId, const Phone& phone) {
    params.add("id", anch::UUID::random().toString()).add("customer_id", customerId).add("phone_type", phone.type).add("number", phone.number);
  }

  /*!
   * \brief Database of the benchmarks
   */
  struct Database {
    /*! Benchmarks prefix */
    std::string prefix;
    /*! Customers table creation */
    std::string create;
    /*! Phones table creation */
    std::string createPhones;
    /*! Tables removal */
    std::vector<std::string> drop;
  };

  /*!
   * Run the benchmarks of a database: customers and phones tables are created and filled before, and dropped after
   *
   * \param runner the runner
   * \param pool the connections pool
   * \param db the database
   */
  [[maybe_unused]] void
  benchDatabase(Runner& runner, SqlConnectionPool& pool, const Database& db) {
    std::vector<std::string> ids;
    {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      Connection& conn = res.get();
      for(const std::string& query : db.drop) {
	conn.update(query);
      }
      conn.update(db.create);
      conn.update(db.createPhones);
      conn.begin();
      for(std::size_t i = 0 ; i < CUSTOMERS ; ++i) {
	const std::string& id = ids.emplace_back(anch::UUID::random().toString());
	conn.update("INSERT INTO bench_customer (id,first_name,last_name,email) VALUES (:id,:first_name,:last_name,:email)",
		    {{"id", id}, {"first_name", "Firstname" + std::to_string(i)}, {"last_name", "Lastname" + std::to_string(i)},
		     {"email", "firstname" + std::to_string(i) + "@example.com"}});
      }
      conn.commit();
    }

    runner.run(db.prefix + "/pool-borrow-release", [&pool]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      anch::bench::keep(res.get());
    });
    std::size_t index = 0;
    runner.run(db.prefix + "/query-one", [&pool, &ids, &index]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      Row row;
      res.get().queryMapRow("SELECT first_name,last_name,email FROM bench_customer WHERE id = :id", [&row](ResultSet& rs) {
	rs.get(0, row.firstName);
	rs.get(1, row.lastName);
	rs.get(2, row.email);
      }, {{"id", ids[index++ % ids.size()]}});
      anch::bench::keep(row);
    });
    runner.run(db.prefix + "/query-list-1001", [&pool]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      std::vector<Row> rows;
      rows.reserve(CUSTOMERS);
      res.get().queryMapRow("SELECT id,first_name,last_name FROM bench_customer", [&rows](ResultSet& rs) {
	Row& row = rows.emplace_back();
	rs.get(0, row.id);
	rs.get(1, row.firstName);
	rs.get(2, row.lastName);
      });
      anch::bench::keep(rows);
    });
    // 3 reads by key, one after the other, then in a pipeline (PostgreSQL: one round trip)
    runner.run(db.prefix + "/read-3", [&pool, &ids, &index]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      Connection& conn = res.get();
      const std::string& id = ids[index++ % ids.size()];
      const auto customer = conn.queryOne<Row>("SELECT id,first_name,last_name,email FROM bench_customer WHERE id = :id", {{"id", id}});
      const auto email = conn.queryOne<std::string>("SELECT email FROM bench_customer WHERE id = :id", {{"id", id}});
      const auto names = conn.queryList<std::string>("SELECT last_name FROM bench_customer WHERE id = :id", {{"id", id}});
      anch::bench::keep(customer);
      anch::bench::keep(email);
      anch::bench::keep(names);
    });
    runner.run(db.prefix + "/read-3-pipeline", [&pool, &ids, &index]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      const std::string& id = ids[index++ % ids.size()];
      const auto result = res.get().pipeline(
	anch::sql::one<Row>("SELECT id,first_name,last_name,email FROM bench_customer WHERE id = :id", {{"id", id}}),
	anch::sql::one<std::string>("SELECT email FROM bench_customer WHERE id = :id", {{"id", id}}),
	anch::sql::list<std::string>("SELECT last_name FROM bench_customer WHERE id = :id", {{"id", id}}));
      anch::bench::keep(result);
    });
    // Same rows read as described objects (columns names), in a vector reserved when the driver gives the number of
    // rows (PostgreSQL)
    runner.run(db.prefix + "/query-list-1001-described", [&pool]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      std::vector<Row> rows = res.get().queryList<Row>("SELECT id,first_name,last_name,email FROM bench_customer");
      anch::bench::keep(rows);
    });
    runner.run(db.prefix + "/update-one", [&pool, &ids, &index]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      uint64_t count = res.get().update("UPDATE bench_customer SET email = :email WHERE id = :id",
					{{"email", "updated@example.com"}, {"id", ids[index++ % ids.size()]}});
      anch::bench::keep(count);
    });
    // Customer creation: customer and 2 phones in a transaction (webservices-bench creation without address)
    runner.run(db.prefix + "/transaction-3-inserts", [&pool]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      Connection& conn = res.get();
      const std::string id = anch::UUID::random().toString();
      conn.begin();
      conn.update("INSERT INTO bench_customer (id,first_name,last_name,email) VALUES (:id,:first_name,:last_name,:email)",
		  {{"id", id}, {"first_name", "John"}, {"last_name", "Doe"}, {"email", "john.doe@example.com"}});
      conn.update("INSERT INTO bench_phone (id,customer_id,phone_type,number) VALUES (:id,:customer_id,:phone_type,:number)",
		  {{"id", anch::UUID::random().toString()}, {"customer_id", id}, {"phone_type", int16_t{1}}, {"number", "+33123456789"}});
      conn.update("INSERT INTO bench_phone (id,customer_id,phone_type,number) VALUES (:id,:customer_id,:phone_type,:number)",
		  {{"id", anch::UUID::random().toString()}, {"customer_id", id}, {"phone_type", int16_t{2}}, {"number", "+33612345678"}});
      conn.commit();
    });
    // Customer creation: customer, then its 2 phones in a batch, in a transaction (webservices-bench creation without
    // address)
    const std::vector<Phone> phones{{1, "+33123456789"}, {2, "+33612345678"}};
    runner.run(db.prefix + "/transaction-batch", [&pool, &phones]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      Connection& conn = res.get();
      const std::string id = anch::UUID::random().toString();
      conn.begin();
      conn.update("INSERT INTO bench_customer (id,first_name,last_name,email) VALUES (:id,:first_name,:last_name,:email)",
		  {{"id", id}, {"first_name", "John"}, {"last_name", "Doe"}, {"email", "john.doe@example.com"}});
      conn.batchUpdate<Phone>("INSERT INTO bench_phone (id,customer_id,phone_type,number) VALUES (:id,:customer_id,:phone_type,:number)",
			      [&id](Parameters& params, const Phone& phone) { phoneParameters(params, id, phone); }, phones);
      conn.commit();
    });
    // Batch of 100 rows without transaction
    const std::vector<Phone> manyPhones(100, Phone{3, "+33987654321"});
    runner.run(db.prefix + "/batch-100", [&pool, &manyPhones]() {
      anch::PoolableResource<Connection> res = pool.borrowResource();
      const std::string id = anch::UUID::random().toString();
      uint64_t count = res.get().batchUpdate<Phone>("INSERT INTO bench_phone (id,customer_id,phone_type,number) VALUES (:id,:customer_id,:phone_type,:number)",
						    [&id](Parameters& params, const Phone& phone) { phoneParameters(params, id, phone); }, manyPhones);
      anch::bench::keep(count);
    });

    anch::PoolableResource<Connection> res = pool.borrowResource();
    for(const std::string& query : db.drop) {
      res.get().update(query);
    }
  }

}

int
main(int argc, char** argv) {
  Runner runner("anch-sql", argc, argv);

  // SQLite3 (in memory: one connection) +
#ifdef ANCH_SQL_SQLITE3
  {
    SqlConnectionConfiguration config;
    config.driver = "SQLite3";
    config.database = ":memory:";
    config.port = 0;
    anch::sql::SQLSharedLibraries::registerSQLite();
    SqlConnectionPool pool(config, 1, 1, std::chrono::seconds(30));
    benchDatabase(runner, pool, Database{
	.prefix = "sqlite",
	.create = "CREATE TABLE bench_customer (id TEXT PRIMARY KEY, first_name TEXT, last_name TEXT, email TEXT)",
	.createPhones = "CREATE TABLE bench_phone (id TEXT PRIMARY KEY, customer_id TEXT, phone_type INTEGER, number TEXT)",
	.drop = {"DROP TABLE IF EXISTS bench_phone", "DROP TABLE IF EXISTS bench_customer"}
      });
  }
#else
  runner.note("SQLite3: skipped (driver not built)");
#endif
  // SQLite3 -

  // PostgreSQL (ANCH_BENCH_POSTGRESQL=user:password@host:port/database) +
#ifdef ANCH_SQL_POSTGRESQL
  const char* url = std::getenv("ANCH_BENCH_POSTGRESQL");
  if(url == nullptr) {
    runner.note("PostgreSQL: skipped (ANCH_BENCH_POSTGRESQL=user:password@host:port/database)");
  } else {
    std::cmatch match;
    if(!std::regex_match(url, match, std::regex("([^:]+):([^@]*)@([^:/]+):([0-9]+)/(.+)"))) {
      std::cerr << "Invalid ANCH_BENCH_POSTGRESQL: user:password@host:port/database expected" << std::endl;
      return 1;
    }
    SqlConnectionConfiguration config;
    config.driver = "PostgreSQL";
    config.user = match[1];
    config.password = match[2];
    config.hostname = match[3];
    config.port = std::stoi(match[4]);
    config.database = match[5];
    anch::sql::SQLSharedLibraries::registerPostgreSQL();
    SqlConnectionPool pool(config, 1, 1, std::chrono::seconds(30));
    benchDatabase(runner, pool, Database{
	.prefix = "postgresql",
	.create = "CREATE TABLE bench_customer (id UUID PRIMARY KEY, first_name VARCHAR(64), last_name VARCHAR(64), email VARCHAR(128))",
	.createPhones = "CREATE TABLE bench_phone (id UUID PRIMARY KEY, customer_id UUID, phone_type SMALLINT, number VARCHAR(20))",
	.drop = {"DROP TABLE IF EXISTS bench_phone", "DROP TABLE IF EXISTS bench_customer"}
      });
  }
#else
  runner.note("PostgreSQL: skipped (driver not built)");
#endif
  // PostgreSQL -

  return runner.finish();
}
