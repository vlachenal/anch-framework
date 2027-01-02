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

#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "date/date.hpp"
#include "date/time.hpp"
#include "date/offsetTime.hpp"
#ifdef ANCH_UUID
#include "uuid.hpp"
#endif
#include "mapping.hpp"
#include "sql/connection.hpp"
#include "sql/builder/clauses.hpp"
#include "sql/builder/sqlFunctions.hpp"
#include "ut/assert.hpp"

/*! Row of T_Test read as described object */
struct TestPerson {
  int64_t id = 0;
  std::string firstName;
  std::string lastName;
  anch::date::Date birthDate;
  std::optional<std::string> email;
};

template<>
struct anch::Mapping<TestPerson> {
  static void
  registerObject(anch::ObjectMapper<TestPerson> auto& mapper) {
    mapper
      .registerField("id", &TestPerson::id)
      .registerField("firstName", &TestPerson::firstName)
      .registerField("lastName", &TestPerson::lastName)
      .registerField("birthDate", &TestPerson::birthDate)
      .registerField("email", &TestPerson::email)
      ;
  }
};

/*!
 * Count rows of a query with parameters
 */
inline int64_t
countRows(anch::sql::Connection& conn, const std::string& query, const anch::sql::Parameters& parameters = {}) {
  int64_t count = -1;
  conn.queryMapRow(query, [&count](anch::sql::ResultSet& res) {
    count = res.get<int64_t>(0).value_or(-1);
  }, parameters);
  return count;
}

/*!
 * Prepared statement with builder operators (placeholders after '>', 'LIKE', 'BETWEEN' were not found)
 */
inline void
testStmtOperators(anch::sql::Connection& conn) {
  int64_t count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE id > :min AND id <= :max AND last_name LIKE :name"
			    " AND id BETWEEN :low AND :max AND id <> :other",
			    {{"min", 0}, {"max", 4}, {"name", "%"}, {"low", 1}, {"other", 5}});
  anch::ut::assertThat(count == 4, "Found {} rows instead of 4", count);
}

/*!
 * NULL parameter
 */
inline void
testStmtNull(anch::sql::Connection& conn) {
  uint64_t nbRows = conn.update("INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES(:first,:last,:birth,:email)",
				{{"first", "NullEmail"}, {"last", "Test"}, {"birth", "2016-03-22"}, {"email", std::optional<std::string>()}});
  anch::ut::assertThat(nbRows == 1, "{} inserted rows", nbRows);
  int64_t count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE first_name = :first AND email IS NULL", {{"first", "NullEmail"}});
  anch::ut::assertThat(count == 1, "Found {} rows with NULL email instead of 1", count);
}

/*!
 * Named parameters: a name used several times is bound once (PostgreSQL infers the type of a parameter from its first
 * use: 'column = :name' before ':name IS NULL') (MySQL: each '?' points to the same value), missing and
 * unknown parameters are reported with their names, positional parameters are refused, values of a statement executed
 * again replace the previous ones
 *
 * \param conn the connection
 * \param positional a query with a positional parameter of the database ('?' is a jsonb operator in PostgreSQL: '$1')
 */
inline void
testStmtNamed(anch::sql::Connection& conn, const std::string& positional = "SELECT COUNT(*) FROM T_Test WHERE id = ?") {
  int64_t count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE (last_name = :name OR :name IS NULL) AND (id >= :id OR :name IS NULL)",
			    {{"id", 1}, {"name", std::optional<std::string>()}});
  anch::ut::assertThat(count >= 4, "Found {} rows with NULL name", count);
  count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE (id = :id OR id = :id + 1) AND (last_name <> :name OR :name IS NULL)",
		    {{"id", 1}, {"name", "Unknown"}});
  anch::ut::assertThat(count == 2, "Found {} rows instead of 2", count);
  auto expectMessage = [](std::function<void()> func, const std::string& expected) {
    try {
      func();
    } catch(const anch::sql::SqlException& e) {
      anch::ut::assertThat(std::string(e.what()).find(expected) != std::string::npos && e.isOK(), "Unexpected error '{}'", e.what());
      return;
    }
    anch::ut::fail("Error '" + expected + "' expected");
  };
  const std::string query = "SELECT COUNT(*) FROM T_Test WHERE id = :id AND last_name = :name AND email = :email";
  expectMessage([&conn, &query]() { countRows(conn, query, {{"id", 1}}); }, "parameters 'name', 'email' have not been bound");
  expectMessage([&conn, &query]() { countRows(conn, query, {{"id", 1}, {"mail", "x"}}); }, "no parameter 'mail' in query (parameters: id, name, email)");
  expectMessage([&conn, &positional]() { countRows(conn, positional); }, "positional parameters (");
  // Statement executed again: strings are assigned to the previous ones (shorter, then longer), the parameters which
  // are not given are unbound
  const std::string insert = "INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES(:first,:last,:birth,:email)";
  const std::vector<std::string> names{"Reused values: a name longer than the small string buffer", "Reused", "Reused again, longer"};
  for(const std::string& name : names) {
    conn.update(insert, {{"first", "Reused"}, {"last", name}, {"birth", "2016-03-22"}, {"email", name + "@example.com"}});
  }
  for(const std::string& name : names) {
    count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE first_name = :first AND last_name = :last AND email = :email",
		      {{"first", "Reused"}, {"last", name}, {"email", name + "@example.com"}});
    anch::ut::assertThat(count == 1, "Found {} rows named '{}' instead of 1", count, name);
  }
  expectMessage([&conn, &insert]() { conn.update(insert, {{"first", "Reused"}, {"birth", "2016-03-22"}}); },
		"parameters 'last', 'email' have not been bound");
  anch::ut::assertTrue(conn.isValid(), "Parameters errors should not invalidate connection");
}

/*!
 * Query built with named parameters (generated from columns) is executed
 */
inline void
testBuilderQuery(anch::sql::Connection& conn) {
  std::optional<std::string> email;
  anch::sql::SQLQuery query = anch::sql::select()
    .field("COUNT(*)")
    .from("T_Test")
    .where(anch::sql::clauses()
	   .AND("id", anch::sql::greater, 0)
	   .AND("id", anch::sql::between, 1, 4)
	   .AND("email", anch::sql::equals, email) // skipped
	   .AND(anch::sql::clauses().AND("last_name", anch::sql::like, std::string("%")).OR("id", anch::sql::lesser, 1)))
    .build();
  int64_t count = countRows(conn, query.getQuery(), query.getParameters());
  anch::ut::assertThat(count == 4, "Found {} rows instead of 4 with query '{}'", count, query.getQuery());
  // Identifiers of the 4 first rows, which are selected by other queries
  using anch::sql::clauses;
  using anch::sql::select;
  auto expectIds = [&conn](const anch::sql::SQLQuery& selection, const std::vector<int64_t>& expected) {
    const std::vector<int64_t> ids = conn.queryList<int64_t>(selection.getQuery(), selection.getParameters());
    std::string text;
    for(const int64_t id : ids) {
      text += std::to_string(id) + ' ';
    }
    anch::ut::assertThat(ids == expected, "Found rows {}with query '{}'", text, selection.getQuery());
  };
  auto byId = [](anch::sql::SelectBuilder& selection, int64_t id) -> anch::sql::SelectBuilder& {
    return selection.field("id").from("T_Test").where(clauses().AND("id", anch::sql::equals, id));
  };
  auto where = [](anch::sql::SelectBuilder&& selection, const anch::sql::ClausesBuilder& filter)
    -> anch::sql::SelectBuilder& {
    return selection.field("t.id").from("T_Test t").where(filter);
  };
  auto first = [] { return clauses().AND("t.id", anch::sql::between, 1, 4); };
  anch::sql::SelectBuilder secondBuilder = select();
  anch::sql::SelectBuilder& second = byId(secondBuilder, 2);
  anch::sql::SelectBuilder noneBuilder = select();
  anch::sql::SelectBuilder& none = byId(noneBuilder, -1);
  expectIds(where(select(), clauses().exists(none)).build(), {});
  expectIds(where(select(), clauses().notExists(none).AND("t.id", anch::sql::lesser, 3))
	    .orderBy("t.id").build(), {1, 2});
  expectIds(where(select(), clauses().field("t.id").in(second)).build(), {2});
  expectIds(where(select(), first().AND().field("t.id").notIn(second)).orderBy("t.id").desc().build(), {4, 3, 1});
  expectIds(where(select(), clauses().AND("t.id", anch::sql::equals, 2)).unionOnce(second).build(), {2});
  // Lists: when they are empty, IN is false and NOT IN is true
  const std::vector<int64_t> list{1, 3, -1};
  const std::vector<std::string> names{"Nobody", "Quote's \"name\""};
  const std::vector<int64_t> empty;
  expectIds(where(select(), clauses().field("t.id").in(list)).orderBy("t.id").build(), {1, 3});
  expectIds(where(select(), first().AND().field("t.id").notIn(list)).orderBy("t.id").build(), {2, 4});
  expectIds(where(select(), first().AND().field("t.last_name").in(names)).build(), {});
  expectIds(where(select(), first().AND().field("t.last_name").notIn(names)).orderBy("t.id").build(), {1, 2, 3, 4});
  expectIds(where(select(), clauses().field("t.id").in(empty)).build(), {});
  expectIds(where(select(), first().AND().field("t.id").notIn(empty)).orderBy("t.id").build(), {1, 2, 3, 4});
  expectIds(select().field("t.id").from("T_Test t")
	    .leftJoin(second, "s", clauses().field("s.id").equals().field("t.id"))
	    .where(first().AND().field("s.id").isNull())
	    .orderBy("t.id").build(), {1, 3, 4});
  // Rows 2 and 3 in descending order, the last one is excluded
  expectIds(where(select(), first()).windowByRowNumber("w", "rn", "t.id DESC", 2, 4).orderBy("rn").build(), {3, 2});
  expectIds(where(select(), first()).windowByRank("w", "r", "t.id", 4, 0).build(), {4});
  // Groups of one row
  anch::sql::ClausesBuilder having = clauses().AND("COUNT(*)", anch::sql::equals, 1);
  expectIds(where(select(), first()).groupBy("t.id").having(having).orderBy("t.id").build(), {1, 2, 3, 4});
}

namespace sqltest {

  /*! Described type (anch::Mapping) bound with fieldsOf */
  struct Person {
    std::string firstName;
    std::string lastName;
    std::string birthDate;
    std::optional<std::string> email;
  };

}

template<>
struct anch::Mapping<sqltest::Person> {
  static void
  registerObject(anch::ObjectMapper<sqltest::Person> auto& mapper) {
    mapper
      .registerField("first_name", &sqltest::Person::firstName)
      .registerField("last_name", &sqltest::Person::lastName)
      .registerField("birth_date", &sqltest::Person::birthDate)
      .registerField("email", &sqltest::Person::email)
      ;
  }
};

/*!
 * Fields of described objects as parameters (fieldsOf, batchUpdate of objects)
 */
inline void
testStmtFields(anch::sql::Connection& conn) {
  const std::string insert = "INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES (:first_name,:last_name,:birth_date,:email)";
  sqltest::Person jane{"Jane", "Fields", "1971-01-01", std::nullopt};
  uint64_t nbRows = conn.update(insert, anch::sql::fieldsOf(jane));
  anch::ut::assertThat(nbRows == 1, "{} inserted rows", nbRows);
  std::vector<sqltest::Person> persons{{"Jack", "Fields", "1972-01-01", "jack@anch.org"}, {"Joe", "Fields", "1973-01-01", std::nullopt}};
  nbRows = conn.batchUpdate(insert, persons);
  anch::ut::assertThat(nbRows == 2, "{} batch inserted rows", nbRows);
  // Fields which are not parameters (first name, birth date, email) are ignored
  int64_t count = -1;
  conn.queryMapRow("SELECT COUNT(*) FROM T_Test WHERE last_name = :last_name", [&count](anch::sql::ResultSet& res) {
    count = res.get<int64_t>(0).value_or(-1);
  }, anch::sql::fieldsOf(jane));
  anch::ut::assertThat(count == 3, "Found {} persons instead of 3", count);
  count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE last_name = :last AND email IS NULL", {{"last", "Fields"}});
  anch::ut::assertThat(count == 2, "Found {} persons without email instead of 2", count);
}

/*!
 * Batches: without transaction, a batch of several values is atomic (an error of the database or of the mapper leaves
 * none of its rows) ; in a transaction, its rows are part of it. A transaction without statement sends nothing.
 *
 * \param conn the connection
 */
inline void
testStmtBatches(anch::sql::Connection& conn) {
  const std::string insert = "INSERT INTO T_Test (first_name,last_name,birth_date) VALUES (:first,'Batch',:birth)";
  std::function<void(anch::sql::Parameters&, const std::optional<std::string>&)> mapper =
    [](anch::sql::Parameters& params, const std::optional<std::string>& birth) {
      params.add("first", "Atomic").add("birth", birth); // NULL birth date: NOT NULL constraint violated
    };
  auto expectError = [&conn](std::function<void()> func, const std::string& msg) {
    try {
      func();
    } catch(const anch::sql::SqlException& e) {
      anch::ut::assertThat(e.isOK() && conn.isValid(), "Error should not be fatal: {}", e.what());
      return;
    }
    anch::ut::fail(msg);
  };
  const std::string count = "SELECT COUNT(*) FROM T_Test WHERE last_name = 'Batch'";
  // Without transaction: error of the last value, none of the rows is kept
  std::vector<std::optional<std::string>> invalid{"2016-03-22", "2016-03-23", std::nullopt};
  expectError([&conn, &insert, &mapper, &invalid]() { conn.batchUpdate(insert, mapper, invalid); }, "Batch should fail");
  int64_t rows = countRows(conn, count);
  anch::ut::assertThat(rows == 0, "Batch in error should leave no row: {} rows", rows);
  // Without transaction: error of the mapper, none of the rows is kept
  std::function<void(anch::sql::Parameters&, const std::optional<std::string>&)> throwing =
    [&mapper](anch::sql::Parameters& params, const std::optional<std::string>& birth) {
      if(!birth.has_value()) {
	throw std::invalid_argument("No birth date");
      }
      mapper(params, birth);
    };
  bool thrown = false;
  try {
    conn.batchUpdate(insert, throwing, invalid);
  } catch(const std::invalid_argument&) {
    thrown = true;
  }
  rows = countRows(conn, count);
  anch::ut::assertThat(thrown && rows == 0 && conn.isValid(), "Batch with mapper error should leave no row: {} rows", rows);
  // Without transaction: committed
  std::vector<std::optional<std::string>> valid{"2016-03-22", "2016-03-23", "2016-03-24"};
  uint64_t nbRows = conn.batchUpdate(insert, mapper, valid);
  rows = countRows(conn, count);
  anch::ut::assertThat(nbRows == 3 && rows == 3, "Batch should insert 3 rows: {} inserted, {} rows", nbRows, rows);
  // Batch of one value in error (one statement)
  expectError([&conn, &insert, &mapper]() { conn.batchUpdate(insert, mapper, std::vector<std::optional<std::string>>{std::nullopt}); },
	      "Batch of one value should fail");
  // In a transaction: rows of the batch are part of it
  conn.begin();
  nbRows = conn.batchUpdate(insert, mapper, std::vector<std::optional<std::string>>{"2016-03-25", "2016-03-26"});
  rows = countRows(conn, count);
  anch::ut::assertThat(nbRows == 2 && rows == 5, "Batch should insert 2 rows in the transaction: {} inserted, {} rows", nbRows, rows);
  conn.rollback();
  rows = countRows(conn, count);
  anch::ut::assertThat(rows == 3, "Rolled back batch should leave 3 rows: {} rows", rows);
  // In a transaction: error, the transaction is rolled back by the application
  conn.begin();
  expectError([&conn, &insert, &mapper, &invalid]() { conn.batchUpdate(insert, mapper, invalid); }, "Batch should fail");
  conn.rollback();
  rows = countRows(conn, count);
  anch::ut::assertThat(rows == 3, "Batch in error in a transaction should leave 3 rows: {} rows", rows);
  // Transaction without statement, then auto-commit mode
  conn.begin();
  conn.commit();
  conn.begin();
  conn.rollback();
  nbRows = conn.batchUpdate(insert, mapper, std::vector<std::optional<std::string>>{"2016-03-27"});
  rows = countRows(conn, count);
  anch::ut::assertThat(nbRows == 1 && rows == 4 && conn.isValid(), "Batch after empty transactions should insert 1 row: {} rows", rows);
}

/*!
 * Queries executed together ( \c Connection::pipeline )
 */
inline void
testStmtPipeline(anch::sql::Connection& conn) {
  using anch::sql::execute;
  using anch::sql::list;
  using anch::sql::one;
  const std::string insert = "INSERT INTO T_Test (first_name,last_name,birth_date) VALUES (:first,'Chained',:birth)";
  const std::string count = "SELECT COUNT(*) FROM T_Test WHERE last_name = 'Chained'";
  const std::string byId = "SELECT first_name FROM T_Test WHERE id = :id";
  const auto check = [&conn, &count](int64_t expected, std::string_view what) {
    const int64_t rows = countRows(conn, count);
    anch::ut::assertThat(rows == expected && conn.isValid(), "{}: {} rows instead of {}", what, rows, expected);
  };
  const auto expectError = [&conn](std::function<void()> func, const std::string& msg) {
    try {
      func();
    } catch(const anch::sql::SqlException& e) {
      anch::ut::assertThat(e.isOK() && conn.isValid(), "{}: error should not be fatal: {}", msg, e.what());
      return;
    }
    anch::ut::fail(msg);
  };
  // Reads: row, rows, no row, same query with other parameters, without parameter
  for(int i = 0 ; i < 2 ; ++i) { // prepared, then cached statements
    const auto [george, names, nobody, john, ids, nb] = conn.pipeline(
      one<TestPerson>("SELECT id,first_name AS firstName,last_name AS lastName,birth_date AS birthDate,email FROM T_Test WHERE id = :id",
		      {{"id", 2}}),
      list<std::string>("SELECT first_name FROM T_Test WHERE id IN (:ids) ORDER BY id", {{"ids", std::vector<int64_t>{1, 2, 3}}}),
      one<std::string>(byId, {{"id", -1}}),
      one<std::string>(byId, {{"id", 1}}),
      list<int64_t>("SELECT id FROM T_Test WHERE id < 5 ORDER BY id"),
      one<int64_t>("SELECT COUNT(*) FROM T_Test WHERE id < 5"));
    anch::ut::assertThat(george && george->firstName == "George", "George expected: '{}'", george ? george->firstName : "none");
    anch::ut::assertTrue(names == std::vector<std::string>{"John", "George", "Jesus"}, "3 names expected");
    anch::ut::assertThat(!nobody && john == "John", "John expected: '{}'", john.value_or("none"));
    anch::ut::assertTrue(ids == std::vector<int64_t>{1, 2, 3, 4} && nb == 4, "4 identifiers expected");
  }
  // List then value for the same parameter: the query changes
  const std::string byNames = "SELECT id FROM T_Test WHERE first_name IN (:names) AND id < 5 ORDER BY id";
  const auto [two, single, three] = conn.pipeline(list<int64_t>(byNames, {{"names", std::vector<std::string>{"John", "George"}}}),
						  list<int64_t>(byNames, {{"names", "George"}}),
						  list<int64_t>(byNames, {{"names", std::vector<std::string>{"John", "George", "Jesus"}}}));
  anch::ut::assertTrue(two == std::vector<int64_t>{1, 2} && single == std::vector<int64_t>{2} && three == std::vector<int64_t>{1, 2, 3},
		       "Lists of different sizes");
  // Changes without transaction: committed together, seen by the next queries
  const TestPerson person{.firstName = "Fields", .lastName = "Chained", .birthDate = anch::date::Date(2016, 3, 22),
			  .email = std::nullopt};
  const auto [first, second, rows] = conn.pipeline(
    execute(insert, {{"first", "One"}, {"birth", "2016-03-22"}}),
    execute("INSERT INTO T_Test (first_name,last_name,birth_date) VALUES (:firstName,:lastName,:birthDate)", anch::sql::fieldsOf(person)),
    one<int64_t>(count));
  anch::ut::assertThat(first == 1 && second == 1 && rows == 2, "2 rows expected: {} {} {}", first, second, rows.value_or(-1));
  check(2, "Committed");
  const auto [third, fourth] = conn.pipeline(execute(insert, {{"first", "Two"}, {"birth", "2016-03-22"}}),
					     execute("DELETE FROM T_Test WHERE first_name IN ('One','Fields')"));
  anch::ut::assertThat(third == 1 && fourth == 2, "1 and 2 rows expected: {} {}", third, fourth);
  check(1, "Changes only");
  // Error of a change, without transaction: nothing is kept
  expectError([&conn, &insert]() {
    conn.pipeline(execute(insert, {{"first", "Three"}, {"birth", "2016-03-22"}}),
		  execute(insert, {{"first", "Four"}, {"birth", std::optional<std::string>()}}), // NOT NULL
		  execute(insert, {{"first", "Five"}, {"birth", "2016-03-22"}}));
  }, "Invalid change");
  check(1, "Nothing kept after the error of a change");
  // Error while reading rows, without transaction: nothing is kept
  expectError([&conn, &insert]() {
    conn.pipeline(execute(insert, {{"first", "Three"}, {"birth", "2016-03-22"}}), one<int64_t>("SELECT id FROM T_Test"),
		  list<int64_t>("SELECT id FROM T_Test"));
  }, "Several rows instead of one");
  check(1, "Nothing kept after the error of a row");
  expectError([&conn]() {
    conn.pipeline(list<int64_t>("SELECT first_name FROM T_Test"), list<int64_t>("SELECT id FROM T_Test"));
  }, "Name read as a number");
  // Missing parameter
  expectError([&conn, &byId]() {
    conn.pipeline(one<std::string>(byId, {{"id", 1}}), one<std::string>(byId));
  }, "Missing parameter");
  // In a transaction, begun by the pipeline: the changes are part of it
  conn.begin();
  const auto [fifth, inside] = conn.pipeline(execute(insert, {{"first", "Three"}, {"birth", "2016-03-22"}}), one<int64_t>(count));
  anch::ut::assertThat(fifth == 1 && inside == 2, "2 rows expected in the transaction: {}", inside.value_or(-1));
  conn.pipeline(execute(insert, {{"first", "Four"}, {"birth", "2016-03-22"}}));
  conn.rollback();
  check(1, "Rolled back");
  conn.begin();
  conn.pipeline(one<int64_t>(count), execute(insert, {{"first", "Three"}, {"birth", "2016-03-22"}}));
  conn.commit();
  check(2, "Committed by the application");
  // In a transaction: rolled back by the application after an error
  conn.begin();
  conn.pipeline(execute(insert, {{"first", "Four"}, {"birth", "2016-03-22"}}));
  expectError([&conn, &insert]() {
    conn.pipeline(execute(insert, {{"first", "Five"}, {"birth", std::optional<std::string>()}}), one<int64_t>("SELECT 1"));
  }, "Invalid change in a transaction");
  conn.rollback();
  check(2, "Rolled back after an error");
  // Cache smaller than the pipeline
  const std::size_t size = conn.getStatementCacheSize();
  conn.setStatementCacheSize(1);
  const auto [a, b, c, d] = conn.pipeline(one<int64_t>("SELECT 1"), one<int64_t>("SELECT 2"), one<int64_t>("SELECT 3"), one<int64_t>("SELECT 1"));
  anch::ut::assertThat(a == 1 && b == 2 && c == 3 && d == 1, "Small cache");
  conn.setStatementCacheSize(size);
  check(2, "End");
}

/*!
 * Lists: PostgreSQL arrays (IN rewritten in = ANY / <> ALL), expanded IN lists for other databases ; the statement is
 * prepared again when the bound lists change the query
 */
inline void
testStmtLists(anch::sql::Connection& conn) {
  const int64_t total = countRows(conn, "SELECT COUNT(*) FROM T_Test");
  const std::string in = "SELECT COUNT(*) FROM T_Test WHERE id IN (:ids)";
  const std::string notIn = "SELECT COUNT(*) FROM T_Test WHERE id NOT IN (:ids)";
  int64_t count = countRows(conn, in, {{"ids", std::vector<int64_t>{1, 2, 3}}});
  anch::ut::assertThat(count == 3, "IN: found {} rows instead of 3", count);
  count = countRows(conn, in, {{"ids", std::vector<int64_t>{1, 2}}});
  anch::ut::assertThat(count == 2, "IN (other size): found {} rows instead of 2", count);
  count = countRows(conn, in, {{"ids", std::vector<int64_t>()}});
  anch::ut::assertThat(count == 0, "IN (empty list): found {} rows instead of 0", count);
  count = countRows(conn, in, {{"ids", 1}});
  anch::ut::assertThat(count == 1, "IN (value): found {} rows instead of 1", count);
  count = countRows(conn, notIn, {{"ids", std::vector<int64_t>{1, 2}}});
  anch::ut::assertThat(count == total - 2, "NOT IN: found {} rows instead of {}", count, total - 2);
  count = countRows(conn, notIn, {{"ids", std::vector<int64_t>()}});
  anch::ut::assertThat(count == total, "NOT IN (empty list): found {} rows instead of {}", count, total);
  // Strings (quoted in PostgreSQL arrays) and builder
  conn.update("INSERT INTO T_Test (first_name,last_name,birth_date) VALUES (:first,:last,'2016-03-22')",
	      {{"first", "List\"Quote"}, {"last", "Back\\slash"}});
  count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE first_name IN (:names) AND last_name IN (:last)",
		    {{"names", std::set<std::string>{"List\"Quote", "Nobody"}}, {"last", std::vector<std::string>{"Back\\slash"}}});
  anch::ut::assertThat(count == 1, "IN (strings): found {} rows instead of 1", count);
  anch::sql::SQLQuery query = anch::sql::select().field("COUNT(*)").from("T_Test")
    .where(anch::sql::clauses().AND("id", anch::sql::in, std::vector<int32_t>{1, 2, 3, 4})).build();
  count = countRows(conn, query.getQuery(), query.getParameters());
  anch::ut::assertThat(count == 4, "Builder IN: found {} rows instead of 4", count);
}

/*!
 * Check that a function raises a non fatal SQL exception
 *
 * \param func the function
 */
template<typename F>
inline void
expectSqlError(F func) {
  try {
    func();
  } catch(const anch::sql::SqlException& e) {
    anch::ut::assertTrue(e.isOK(), "Conversion error should not be fatal");
    return;
  }
  anch::ut::assertTrue(false, "SqlException expected");
}

/*!
 * Dates: DATE columns read as anch::date::Date (calendar days, years 0 and 1 included), bound as parameters and lists
 *
 * \param conn the connection
 * \param christ the birth year of 'Christ' in the database fixture (0 with MySQL, 1 otherwise)
 * \param timeQuery query which gives back its time parameter ':t' as a TIME (SQLite has no TIME type)
 */
inline void
testStmtDates(anch::sql::Connection& conn, int32_t christ = 1, const std::string& timeQuery = "SELECT CAST(:t AS TIME)") {
  std::optional<anch::date::Date> birth;
  conn.queryMapRow("SELECT birth_date FROM T_Test WHERE last_name = :last", [&birth](anch::sql::ResultSet& res) {
    birth = res.get<anch::date::Date>(0);
  }, {{"last", "Christ"}});
  anch::ut::assertThat(birth == anch::date::Date(christ, 12, 24), "Unexpected birth date {}", birth ? birth->format() : std::string("NULL"));
  int64_t count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE birth_date = :birth", {{"birth", anch::date::Date(1993, 1, 1)}});
  anch::ut::assertThat(count == 1, "Found {} rows born on 1993-01-01 instead of 1", count);
  count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE birth_date IN (:days)",
		    {{"days", std::vector<anch::date::Date>{anch::date::Date(1970, 1, 1), anch::date::Date(1993, 1, 1)}}});
  anch::ut::assertThat(count == 2, "Found {} rows born on 1970-01-01 or 1993-01-01 instead of 2", count);
  // Times of day
  std::optional<anch::date::Time> time;
  conn.queryMapRow(timeQuery, [&time](anch::sql::ResultSet& res) { time = res.get<anch::date::Time>(0); }, {{"t", anch::date::Time(13, 45, 30)}});
  anch::ut::assertThat(time == anch::date::Time(13, 45, 30), "Unexpected time {}", time ? time->format() : std::string("NULL"));
}

/*!
 * UUIDs: bound as parameters (canonical form) and lists, read as anch::UUID
 *
 * \param conn the connection
 * \param uuidExpr SQL expression of the parameter ':u' (PostgreSQL: CAST(:u AS uuid))
 */
inline void
testStmtUuids([[maybe_unused]] anch::sql::Connection& conn, [[maybe_unused]] const std::string& uuidExpr = ":u") {
#ifdef ANCH_UUID
  const anch::UUID uuid("1B4E28BA-2FA1-11D2-883F-0016D3CCA427");
  std::optional<anch::UUID> read;
  const std::string select = "SELECT " + uuidExpr;
  conn.queryMapRow(select, [&read](anch::sql::ResultSet& res) { read = res.get<anch::UUID>(0); }, {{"u", uuid}});
  anch::ut::assertThat(read == uuid, "Unexpected UUID {}", read ? read->toString() : std::string("NULL"));
  conn.queryMapRow(select, [&read](anch::sql::ResultSet& res) {
    anch::UUID out;
    anch::ut::assertTrue(res.get<anch::UUID>(0, out), "NULL UUID expected");
    read = res.get<anch::UUID>(0);
  }, {{"u", std::optional<anch::UUID>()}});
  anch::ut::assertFalse(read.has_value(), "NULL UUID expected");
  const std::string in = "SELECT COUNT(*) FROM T_Test WHERE id = 1 AND " + uuidExpr + " IN (:ids)";
  int64_t count = countRows(conn, in, {{"u", uuid}, {"ids", std::vector<anch::UUID>{anch::UUID(), uuid}}});
  anch::ut::assertThat(count == 1, "IN (UUIDs): found {} rows instead of 1", count);
  count = countRows(conn, in, {{"u", uuid}, {"ids", std::vector<anch::UUID>{anch::UUID()}}});
  anch::ut::assertThat(count == 0, "IN (other UUIDs): found {} rows instead of 0", count);
#endif
}

/*!
 * system_clock points in time: bound and read as anch::date::DateTime (milliseconds), rounded down to the read type
 *
 * \param conn the connection
 * \param timeExpr SQL expression of the parameter ':t' as a timestamp with milliseconds
 */
inline void
testStmtTimePoints(anch::sql::Connection& conn, const std::string& timeExpr = ":t", bool micros = false) {
  using namespace std::chrono;
  const sys_seconds instant = sys_days(year(2026) / November / 30) + hours(12) + minutes(34) + seconds(56);
  const sys_time<milliseconds> millis = instant + milliseconds(789);
  const std::string select = "SELECT " + timeExpr;
  std::optional<sys_time<microseconds>> micro;
  std::optional<sys_seconds> rounded;
  conn.queryMapRow(select, [&micro, &rounded](anch::sql::ResultSet& res) {
    micro = res.get<sys_time<microseconds>>(0);
    sys_seconds out;
    anch::ut::assertFalse(res.get<sys_seconds>(0, out), "Point in time should not be NULL");
    rounded = out;
  }, {{"t", millis + microseconds(123)}});
  if(micros) {
    anch::ut::assertTrue(micro == millis + std::chrono::microseconds(123), "Point in time should be read with microseconds");
  } else {
    anch::ut::assertTrue(micro == millis, "Point in time should be read with milliseconds");
  }
  anch::ut::assertTrue(rounded == instant, "Point in time should be rounded down to seconds");
  conn.queryMapRow(select, [&rounded](anch::sql::ResultSet& res) { rounded = res.get<sys_seconds>(0); }, {{"t", std::optional<sys_seconds>()}});
  anch::ut::assertFalse(rounded.has_value(), "NULL point in time expected");
  const std::string in = "SELECT COUNT(*) FROM T_Test WHERE id = 1 AND " + timeExpr + " IN (:times)";
  int64_t count = countRows(conn, in, {{"t", millis}, {"times", std::vector<sys_time<milliseconds>>{millis - hours(1), millis}}});
  anch::ut::assertThat(count == 1, "IN (points in time): found {} rows instead of 1", count);
}

/*!
 * Columns names, floating point numbers and booleans: bound and read back
 *
 * \param conn the connection
 * \param doubleType the SQL type of double precision numbers
 * \param boolExpr SQL expression of the parameter ':b' as a boolean
 */
inline void
testStmtResultTypes(anch::sql::Connection& conn, const std::string& doubleType, const std::string& boolExpr) {
  conn.queryMapRow("SELECT 1 AS one, 2 AS two", [](anch::sql::ResultSet& res) {
    anch::ut::assertTrue(res.columns() == std::vector<std::string>{"one", "two"} && res.columnIndex("two") == 1, "Unexpected columns");
  });
  conn.queryMapRow("SELECT 1 AS a, 2 AS a, 3 AS b", [](anch::sql::ResultSet& res) { // columns of the same name (joins)
    anch::ut::assertTrue(res.columns() == std::vector<std::string>{"a", "a", "b"} && res.columnIndex("a") == 1 && res.columnIndex("b") == 2,
			 "Unexpected columns of the same name");
    std::optional<int64_t> last = res.get<int64_t>(2);
    std::optional<int64_t> named = res.get<int64_t>("a");
    anch::ut::assertThat(last == 3 && named == 2, "Unexpected values {} and {} of columns of the same name", last.value_or(0), named.value_or(0));
  });
  std::optional<double> number;
  std::optional<float> single;
  conn.queryMapRow("SELECT CAST(:d AS " + doubleType + ") AS d", [&number, &single](anch::sql::ResultSet& res) {
    number = res.get<double>(0);
    single = res.get<float>("d");
  }, {{"d", -1.5}});
  anch::ut::assertThat(number == -1.5 && single == -1.5f, "Unexpected number {}", number.value_or(0.));
  conn.queryMapRow("SELECT CAST(:d AS " + doubleType + ")", [&number](anch::sql::ResultSet& res) { number = res.get<double>(0); },
		   {{"d", std::optional<double>()}});
  anch::ut::assertFalse(number.has_value(), "NULL number expected");
  std::optional<bool> flag;
  for(bool value : {true, false}) {
    conn.queryMapRow("SELECT " + boolExpr, [&flag](anch::sql::ResultSet& res) { flag = res.get<bool>(0); }, {{"b", value}});
    anch::ut::assertThat(flag == value, "Boolean {} expected", value);
  }
  conn.queryMapRow("SELECT " + boolExpr, [&flag](anch::sql::ResultSet& res) { flag = res.get<bool>(0); }, {{"b", std::optional<bool>()}});
  anch::ut::assertFalse(flag.has_value(), "NULL boolean expected");
}

/*!
 * Rows read as described objects (aliases: PostgreSQL gives them in lowercase) and values
 *
 * \param conn the connection
 */
inline void
testStmtRows(anch::sql::Connection& conn) {
  const std::string select = "SELECT id, first_name AS firstName, last_name AS lastName, birth_date AS birthDate, email FROM T_Test";
  std::vector<TestPerson> persons = conn.queryList<TestPerson>(select + " WHERE id <= :max ORDER BY id", {{"max", 2}});
  anch::ut::assertThat(persons.size() == 2, "{} persons instead of 2", persons.size());
  anch::ut::assertThat(persons[0].id == 1 && persons[0].firstName == "John" && persons[0].lastName == "Doe"
		       && persons[0].birthDate == anch::date::Date(1970, 1, 1) && !persons[0].email.has_value(), "Unexpected first person {} {} {} {} {}",
		       persons[0].id, persons[0].firstName, persons[0].lastName, persons[0].birthDate.format(), persons[0].email.value_or("NULL"));
  anch::ut::assertTrue(persons[1].firstName == "George" && persons[1].email == "george.abitbol@classe.us", "Unexpected second person");
  std::optional<TestPerson> george = conn.queryOne<TestPerson>(select + " WHERE id = :id", anch::sql::fieldsOf(persons[1]));
  anch::ut::assertTrue(george && george->lastName == "Abitbol", "George expected");
  anch::ut::assertFalse(conn.queryOne<TestPerson>(select + " WHERE id = :id", {{"id", 0}}).has_value(), "Nobody expected");
  int64_t count = 0;
  conn.queryEach<TestPerson>(select + " ORDER BY id", [&count](TestPerson&& person) { count += person.id > 0 ? 1 : 0; });
  anch::ut::assertThat(count == countRows(conn, "SELECT COUNT(*) FROM T_Test"), "{} persons read one at a time", count);
  // Values: first column
  std::vector<int64_t> ids = conn.queryList<int64_t>("SELECT id FROM T_Test WHERE id <= :max ORDER BY id", {{"max", 3}});
  anch::ut::assertTrue(ids == std::vector<int64_t>{1, 2, 3}, "Unexpected identifiers");
  std::optional<std::optional<std::string>> email = conn.queryOne<std::optional<std::string>>("SELECT email FROM T_Test WHERE id = 1");
  anch::ut::assertTrue(email && !email->has_value(), "NULL email expected");
  bool raised = false;
  try {
    conn.queryOne<TestPerson>(select);
  } catch(const anch::sql::SqlException& error) {
    raised = true;
    anch::ut::assertThat(error.isOK(), "More than one row should not be fatal: {}", error.what());
  }
  anch::ut::assertTrue(raised && conn.isValid(), "More than one row should raise a non fatal error");
}

/*!
 * Number of rows of a result: known by drivers which read a whole result at once, once \c next has been called ;
 * vector of \c queryList reserved with it
 *
 * \param conn the connection
 * \param known \c true when the driver knows the number of rows (PostgreSQL)
 */
inline void
testStmtRowCount(anch::sql::Connection& conn, bool known) {
  const std::string select = "SELECT id FROM T_Test WHERE id <= :max ORDER BY id";
  const auto format = [](const std::optional<std::size_t>& count) {
    return count ? std::to_string(*count) : std::string("unknown");
  };
  std::unique_ptr<anch::sql::ResultSet> res(conn.query(select, {{"max", 3}}));
  anch::ut::assertThat(!res->rowCount(), "Number of rows {} before the first row", format(res->rowCount()));
  anch::ut::assertTrue(res->next(), "First row expected");
  std::optional<std::size_t> count = res->rowCount();
  anch::ut::assertThat(known ? count == std::size_t{3} : !count, "Number of rows {} instead of {}", format(count), known ? "3" : "unknown");
  int rows = 1;
  while(res->next()) {
    ++rows;
  }
  count = res->rowCount();
  anch::ut::assertThat(rows == 3 && (known ? count == std::size_t{3} : !count), "{} rows read, number of rows {} after the last one", rows, format(count));
  res.reset(); // statement released before the next query
  res.reset(conn.query(select, {{"max", 0}}));
  anch::ut::assertFalse(res->next(), "No row expected");
  count = res->rowCount();
  anch::ut::assertThat(known ? count == std::size_t{0} : !count, "Number of rows {} for an empty result", format(count));
  res.reset();
  std::vector<int64_t> ids = conn.queryList<int64_t>(select, {{"max", 3}});
  anch::ut::assertThat(ids.size() == 3 && (!known || ids.capacity() == 3), "{} identifiers in a vector of capacity {}", ids.size(), ids.capacity());
}

/*!
 * Times of day with offset: bound (RFC 3339 full-time) and read back
 *
 * \param conn the connection
 * \param timeExpr SQL expression of the parameter ':t' (PostgreSQL: time with time zone)
 */
inline void
testStmtOffsetTimes(anch::sql::Connection& conn, const std::string& timeExpr = ":t") {
  using namespace std::chrono_literals;
  for(const anch::date::OffsetTime& time : {anch::date::OffsetTime(anch::date::Time(13, 45, 30), 60min),
					    anch::date::OffsetTime(anch::date::Time(23, 59, 59, 500'000'000), -330min),
					    anch::date::OffsetTime(anch::date::Time(0, 0), 0min)}) {
    std::optional<anch::date::OffsetTime> read = conn.queryOne<std::optional<anch::date::OffsetTime>>("SELECT " + timeExpr, {{"t", time}}).value_or(std::nullopt);
    anch::ut::assertThat(read == time, "Expected {} ; found {}", time.format(), read ? read->format() : std::string("NULL"));
  }
  std::optional<std::optional<anch::date::OffsetTime>> empty = conn.queryOne<std::optional<anch::date::OffsetTime>>("SELECT " + timeExpr,
														{{"t", std::optional<anch::date::OffsetTime>()}});
  anch::ut::assertTrue(empty && !empty->has_value(), "NULL time expected");
}

/*!
 * SQL error (not fatal) keeps the connection valid
 */
inline void
testSqlErrorKeepsConnection(anch::sql::Connection& conn) {
  bool raised = false;
  try {
    conn.update("INSERT INTO T_Unknown (a) VALUES (1)");
  } catch(const anch::sql::SqlException& e) {
    raised = true;
    anch::ut::assertThat(e.isOK(), "Unknown table should not be a fatal error: {}", e.what());
  }
  anch::ut::assertTrue(raised, "Unknown table should raise SqlException");
  raised = false;
  try {
    conn.prepareStatement("SELECT * FROM T_Unknown WHERE a = :a");
  } catch(const anch::sql::SqlException& e) {
    raised = true;
    anch::ut::assertThat(e.isOK(), "Invalid prepared statement should not be a fatal error: {}", e.what());
  }
  anch::ut::assertTrue(raised, "Invalid prepared statement should raise SqlException");
  anch::ut::assertTrue(conn.isValid(), "SQL errors should not invalidate connection");
  anch::ut::assertThat(countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE id <= :id", {{"id", 4}}) == 4, "Connection should still work");
}

/*!
 * Kill the connection on the server side: it has to be invalidated
 *
 * \param conn a connection which is not used by other tests
 * \param kill the function which kills the connection
 */
inline void
testFatalError(anch::sql::Connection& conn, std::function<void(anch::sql::Connection&)> kill) {
  anch::ut::assertTrue(conn.isValid(), "Connection should be valid");
  try {
    kill(conn);
  } catch(const anch::sql::SqlException& e) {
    std::cout << "Kill: " << e.what() << std::endl;
  }
  try {
    countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE id = :id", {{"id", 1}});
  } catch(const anch::sql::SqlException& e) {
    std::cout << "Query after kill: " << e.what() << std::endl;
  }
  anch::ut::assertFalse(conn.isValid(), "Killed connection should be invalid");
}

/*!
 * Bounded prepared statement cache: evicted statements are prepared again
 *
 * \param conn the connection (its cache size is restored)
 * \param nested check that the outer statement of nested queries is not evicted while its rows are read (only for
 *        drivers which can run a query while reading another one's rows)
 */
inline void
testStatementCache(anch::sql::Connection& conn, bool nested) {
  std::size_t size = conn.getStatementCacheSize();
  conn.setStatementCacheSize(2);
  try {
    for(int i = 1 ; i <= 4 ; ++i) { // distinct queries: each one evicts the least recently used statement
      int64_t count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE id <= :id AND " + std::to_string(i) + " = " + std::to_string(i), {{"id", i}});
      anch::ut::assertThat(count == i, "Found {} rows instead of {}", count, i);
    }
    anch::ut::assertThat(conn.getCachedStatementCount() == 2, "{} cached statements instead of 2", conn.getCachedStatementCount());
    int64_t count = countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE id <= :id AND 1 = 1", {{"id", 3}}); // evicted: prepared again
    anch::ut::assertThat(count == 3, "Found {} rows instead of 3", count);
    if(nested) {
      int64_t rows = 0;
      int64_t sum = 0;
      conn.queryMapRow("SELECT id FROM T_Test WHERE id <= :id ORDER BY id", [&conn, &rows, &sum](anch::sql::ResultSet& row) {
	int64_t id = row.get<int64_t>(0).value_or(0);
	++rows;
	sum += countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE id = :id AND " + std::to_string(id) + " = " + std::to_string(id), {{"id", id}});
      }, {{"id", 4}});
      anch::ut::assertThat(rows == 4 && sum == 4, "Nested queries: {} rows and {} sub-query rows instead of 4 and 4", rows, sum);
      // Same SQL text in nested query: the outer statement is not executed again (its cursor would be reset)
      rows = 0;
      sum = 0;
      conn.queryMapRow("SELECT id FROM T_Test WHERE id <= :id ORDER BY id", [&conn, &rows, &sum](anch::sql::ResultSet& row) {
	++rows;
	int64_t id = row.get<int64_t>(0).value_or(0);
	conn.queryMapRow("SELECT id FROM T_Test WHERE id <= :id ORDER BY id", [&sum](anch::sql::ResultSet&) { ++sum; }, {{"id", id}});
      }, {{"id", 4}});
      anch::ut::assertThat(rows == 4 && sum == 10, "Nested same query: {} rows and {} sub-query rows instead of 4 and 10", rows, sum);
    }
  } catch(...) {
    conn.setStatementCacheSize(size);
    throw;
  }
  conn.setStatementCacheSize(size);
}
