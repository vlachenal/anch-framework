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
#include "sql/connection.hpp"
#include "sql/sqlConnectionFactory.hpp"
#include "sql/builder/clauses.hpp"
#include "sql/builder/sqlFunctions.hpp"
#include "sql/placeholders.hpp"

#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "conf/configuration.hpp"
#include "resourcePool.hpp"
#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::sql::Connection;
using anch::sql::Parameters;
using anch::sql::PreparedStatement;
using anch::sql::ResultSet;
using anch::sql::SqlConnectionFactory;
using anch::sql::SqlException;

// Described type (anch::Mapping) bound by fieldsOf +
namespace {

  struct Pet {
    int64_t id = 0;
    std::string name;
    std::optional<std::string> nickname;
    double weight = 0.;
    std::string code;
    std::chrono::sys_seconds born{};

    std::string upperName() const {
      std::string res(name);
      for(char& c : res) {
	c = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
      }
      return res;
    }
  };

}

template<>
struct anch::Mapping<Pet> {
  static void
  registerObject(anch::ObjectMapper<Pet> auto& mapper) {
    mapper
      .registerField("id", &Pet::id)
      .registerField("name", &Pet::name)
      .registerField("nickname", &Pet::nickname)
      .registerField("weight", &Pet::weight)
      .registerField("born", &Pet::born)
      .registerField("upper", std::function<std::string(const Pet&)>(&Pet::upperName))
      .registerField("legacy", std::function<void(Pet&, const std::string&)>([](Pet& pet, const std::string& code) { pet.code = code; }))
      ;
  }
};
static_assert(anch::ObjectMapper<anch::sql::FieldsMapper<Pet>, Pet>);
// Described type (anch::Mapping) bound by fieldsOf -

/*! Failure to raise by mock operations */
enum class Failure {
  NONE,
  SQL,   // non fatal error (syntax, constraint, ...)
  FATAL  // connection lost
};

/*! Calls recorded by mock connections */
struct Calls {
  int created = 0;
  int begins = 0;
  int commits = 0;
  int rollbacks = 0;
  int prepared = 0;
  int deallocated = 0;
  int deleted = 0;
};
Calls calls;

/*!
 * Raise failure
 */
void
raise(Failure failure) {
  if(failure != Failure::NONE) {
    throw SqlException(failure == Failure::FATAL ? "Connection lost" : "Syntax error", failure != Failure::FATAL);
  }
}

/*! Columns (names and values) of the rows given by mock result sets */
std::vector<std::pair<std::string, anch::sql::Value>> mockRow{{"a", "1"}};

/*! Number of rows given by mock result sets */
int mockRows = 2;

/*! Mock result sets give their number of rows (as PostgreSQL) */
bool mockRowCount = false;

class MockResultSet: public ResultSet {
public:
  Failure _failure;
  int _rows;
  int _total;
  std::vector<anch::sql::Value> _values;
  explicit MockResultSet(Failure failure): _failure(failure), _rows(mockRows), _total(mockRows), _values() {
    for(std::size_t i = 0 ; i < mockRow.size() ; ++i) {
      _values.push_back(mockRow[i].second);
    }
  }
  virtual std::optional<std::size_t> rowCount() const noexcept override {
    return mockRowCount ? std::optional<std::size_t>(static_cast<std::size_t>(_total)) : std::nullopt;
  }
protected:
  virtual bool fetchNext() override {
    raise(_failure);
    // Columns are known once the first row has been fetched (as SQLite and PostgreSQL)
    if(_rows > 0 && _columnNames.empty()) {
      for(const auto& column : mockRow) {
	_columnNames.push_back(column.first);
      }
    }
    return _rows-- > 0;
  }
  virtual anch::sql::Value getValue(std::size_t idx) override {
    return _values[idx];
  }
  virtual const anch::date::DateFormatter& getTimestampFormatter() override {
    return getDefaultTimestampFormatter();
  }
};

class MockStatement: public PreparedStatement {
public:
  Failure& _failure;
  MockStatement(const std::string& query, Failure& failure): PreparedStatement(), _failure(failure) {
    doPrepare(parse(query, anch::sql::SqlSyntax::STANDARD, anch::sql::ParameterStyle::POSITIONAL));
    ++calls.prepared;
  }
  virtual ~MockStatement() noexcept {
    ++calls.deleted;
  }
  void markInvalid() noexcept {
    invalidate();
  }
  /*! Prepared queries (constructor: first one) */
  std::vector<std::string> _prepared;
protected:
  virtual void doPrepare(const std::string& query) override {
    _prepared.push_back(query);
  }
  virtual ResultSet* doExecuteQuery() override {
    raise(_failure);
    return new MockResultSet(Failure::NONE);
  }
  virtual uint64_t doExecuteUpdate() override {
    raise(_failure);
    return 1;
  }
  virtual void deallocate() noexcept override {
    ++calls.deallocated;
  }
};

class MockConnection: public Connection {
public:
  /*! Failure of next operations */
  Failure _failure = Failure::NONE;
  /*! Failure of BEGIN */
  Failure _beginFailure = Failure::NONE;
  /*! Failure of commit */
  Failure _commitFailure = Failure::NONE;
  /*! Failure of rollback */
  Failure _rollbackFailure = Failure::NONE;
  /*! Result set failure */
  Failure _fetchFailure = Failure::NONE;

  explicit MockConnection(std::size_t statementCacheSize = anch::sql::DEFAULT_STATEMENT_CACHE_SIZE): Connection(statementCacheSize) {
    ++calls.created;
  }

  virtual ~MockConnection() noexcept {
    release();
  }

protected:
  virtual ResultSet* executeQuery(const std::string&) override {
    raise(_failure);
    return new MockResultSet(_fetchFailure);
  }
  virtual uint64_t executeUpdate(const std::string&) override {
    raise(_failure);
    return 1;
  }
  virtual void sendStartTransaction() override {
    raise(_beginFailure);
    ++calls.begins;
  }
  virtual void sendCommit() override {
    raise(_commitFailure);
    ++calls.commits;
  }
  virtual void sendRollback() override {
    raise(_rollbackFailure);
    ++calls.rollbacks;
  }
  virtual PreparedStatement* makePrepared(const std::string& query) override {
    raise(_failure);
    return new MockStatement(query, _failure);
  }
};

/*! Pool of mock connections */
std::shared_ptr<Connection>
makeMock(const int&) {
  return std::make_shared<MockConnection>();
}
using MockPool = anch::ResourcePool<Connection, int, makeMock>;

/*!
 * Check that function raises SqlException
 */
template<typename F>
void
expectError(F func, const std::string& msg) {
  try {
    func();
  } catch(const SqlException&) {
    return;
  }
  anch::ut::fail(msg);
}

template<typename F>
void
expectMessage(F func, const std::string& expected) {
  try {
    func();
  } catch(const SqlException& error) {
    anch::ut::assertThat(std::string(error.what()).find(expected) != std::string::npos, "Unexpected error '{}' instead of '{}'", error.what(),
			 expected);
    anch::ut::assertTrue(error.isOK(), "Parameters errors should not be fatal");
    return;
  }
  anch::ut::fail("Error '" + expected + "' expected");
}

void
resetCalls() {
  calls = Calls();
}

namespace {

  /*! Text of a parameter value ( \c std::nullopt for \c NULL ) */
  std::optional<std::string>
  text(const anch::sql::Value& value) {
    return anch::sql::toText(value);
  }

}

void
testFatalInvalidates() {
  MockConnection conn;
  conn._failure = Failure::FATAL;
  expectError([&conn]() { conn.update("UPDATE t SET a = 1"); }, "Update should fail");
  anch::ut::assertFalse(conn.isValid(), "Fatal error should invalidate connection");
}

void
testSqlErrorKeepsValid() {
  MockConnection conn;
  conn.begin();
  conn._failure = Failure::SQL;
  expectError([&conn]() { conn.update("UPDATE t SET a = 1"); }, "Update should fail");
  anch::ut::assertTrue(conn.isValid(), "SQL error should not invalidate connection");
  conn.release();
  anch::ut::assertThat(calls.rollbacks == 1 && calls.commits == 0, "Transaction should be rolled back: {} rollbacks, {} commits", calls.rollbacks, calls.commits);
  anch::ut::assertTrue(conn.isValid(), "Connection should still be valid");
}

void
testReleaseRollsBack() {
  MockConnection conn;
  // Unfinished transaction without error (application exception between two queries, ...): rolled back
  conn.begin();
  conn.update("UPDATE t SET a = 1");
  conn.release();
  anch::ut::assertThat(calls.rollbacks == 1 && calls.commits == 0, "Unfinished transaction should be rolled back: {} rollbacks, {} commits", calls.rollbacks, calls.commits);
  anch::ut::assertTrue(conn.isValid(), "Connection should still be valid");
  // Committed transaction: nothing to do
  conn.begin();
  conn.update("UPDATE t SET a = 1");
  conn.commit();
  conn.release();
  anch::ut::assertThat(calls.commits == 1 && calls.rollbacks == 1, "Committed transaction should not be rolled back: {} commits, {} rollbacks", calls.commits, calls.rollbacks);
  // No transaction (auto-commit mode): nothing to do
  conn.update("UPDATE t SET a = 1");
  conn.release();
  anch::ut::assertThat(calls.commits == 1 && calls.rollbacks == 1, "No transaction: {} commits, {} rollbacks", calls.commits, calls.rollbacks);
}

void
testReleaseUnknownState() {
  MockConnection conn;
  conn._rollbackFailure = Failure::SQL;
  // Transaction without statement: nothing to roll back
  conn.begin();
  conn.release();
  anch::ut::assertTrue(conn.isValid() && calls.rollbacks == 0, "Transaction without statement should not be rolled back");
  // Transaction which can not be rolled back
  conn.begin();
  conn.update("UPDATE t SET a = 1");
  conn.release();
  anch::ut::assertFalse(conn.isValid(), "Transaction which can not be rolled back should invalidate connection");
}

void
testDeferredBegin() {
  MockConnection conn;
  // Transaction without statement: nothing is sent
  conn.begin();
  conn.commit();
  conn.begin();
  conn.rollback();
  conn.begin();
  conn.release();
  anch::ut::assertThat(calls.begins == 0 && calls.commits == 0 && calls.rollbacks == 0,
		       "Transaction without statement should send nothing: {} begins, {} commits, {} rollbacks", calls.begins, calls.commits, calls.rollbacks);
  // BEGIN sent once, before the first statement (statement without parameters, prepared statement, query)
  conn.begin();
  anch::ut::assertThat(calls.begins == 0, "BEGIN should be deferred: {} begins", calls.begins);
  conn.update("UPDATE t SET a = 1");
  conn.update("UPDATE t SET a = :a", {{"a", 1}});
  conn.commit();
  conn.begin();
  delete conn.query("SELECT a FROM t WHERE b = :b", {{"b", 1}});
  conn.rollback();
  anch::ut::assertThat(calls.begins == 2 && calls.commits == 1 && calls.rollbacks == 1,
		       "BEGIN should be sent with the first statement: {} begins, {} commits, {} rollbacks", calls.begins, calls.commits, calls.rollbacks);
  // BEGIN in error: raised by the first statement, the transaction still has to be begun
  conn.begin();
  conn._beginFailure = Failure::SQL;
  expectError([&conn]() { conn.update("UPDATE t SET a = 1"); }, "Statement should raise the error of BEGIN");
  conn._beginFailure = Failure::NONE;
  conn.update("UPDATE t SET a = 1");
  conn.commit();
  anch::ut::assertThat(calls.begins == 3 && calls.commits == 2, "BEGIN should be sent again: {} begins, {} commits", calls.begins, calls.commits);
  anch::ut::assertTrue(conn.isValid(), "Connection should still be valid");
}

void
testBatchTransaction() {
  MockConnection conn;
  const std::string query = "UPDATE t SET a = :a WHERE id = :id";
  std::function<void(Parameters&, const int&)> mapper = [](Parameters& params, const int& value) {
    params.add("a", value).add("id", value);
  };
  // Several values without transaction: own transaction
  anch::ut::assertThat(conn.batchUpdate(query, mapper, std::vector<int>{1, 2, 3}) == 3, "Batch should update 3 rows");
  anch::ut::assertThat(calls.begins == 1 && calls.commits == 1 && calls.rollbacks == 0,
		       "Batch should have its own transaction: {} begins, {} commits, {} rollbacks", calls.begins, calls.commits, calls.rollbacks);
  // Error of the second value: none of its rows is kept
  std::function<void(Parameters&, const int&)> failing = [&conn](Parameters& params, const int& value) {
    if(value == 2) {
      conn._failure = Failure::SQL;
    }
    params.add("a", value).add("id", value);
  };
  expectError([&conn, &query, &failing]() { conn.batchUpdate(query, failing, std::vector<int>{1, 2, 3}); }, "Batch should fail");
  conn._failure = Failure::NONE;
  anch::ut::assertThat(calls.begins == 2 && calls.commits == 1 && calls.rollbacks == 1,
		       "Batch in error should be rolled back: {} begins, {} commits, {} rollbacks", calls.begins, calls.commits, calls.rollbacks);
  // Exception of the mapper: rolled back
  std::function<void(Parameters&, const int&)> throwing = [](Parameters& params, const int& value) {
    if(value == 2) {
      throw std::runtime_error("Invalid value");
    }
    params.add("a", value).add("id", value);
  };
  bool thrown = false;
  try {
    conn.batchUpdate(query, throwing, std::vector<int>{1, 2, 3});
  } catch(const std::runtime_error&) {
    thrown = true;
  }
  anch::ut::assertThat(thrown && calls.begins == 3 && calls.commits == 1 && calls.rollbacks == 2,
		       "Batch with mapper error should be rolled back: {} begins, {} commits, {} rollbacks", calls.begins, calls.commits, calls.rollbacks);
  // One value (one statement) and no value: no transaction
  anch::ut::assertThat(conn.batchUpdate(query, mapper, std::vector<int>{1}) == 1, "Batch should update 1 row");
  anch::ut::assertThat(conn.batchUpdate(query, mapper, std::vector<int>{}) == 0, "Empty batch should update nothing");
  anch::ut::assertThat(calls.begins == 3 && calls.commits == 1, "Batch of one value should not have a transaction: {} begins, {} commits",
		       calls.begins, calls.commits);
  // In a transaction: the rows of the batch are part of it
  conn.begin();
  anch::ut::assertThat(conn.batchUpdate(query, mapper, std::vector<int>{1, 2}) == 2, "Batch should update 2 rows");
  anch::ut::assertThat(calls.begins == 4 && calls.commits == 1, "Batch should not commit the transaction: {} begins, {} commits",
		       calls.begins, calls.commits);
  conn.commit();
  anch::ut::assertThat(calls.commits == 2, "Transaction should be committed: {} commits", calls.commits);
  anch::ut::assertTrue(conn.isValid(), "Connection should still be valid");
  // Batch which can not be rolled back: connection state unknown
  conn._rollbackFailure = Failure::SQL;
  expectError([&conn, &query, &failing]() { conn.batchUpdate(query, failing, std::vector<int>{1, 2, 3}); }, "Batch should fail");
  conn._failure = Failure::NONE;
  anch::ut::assertFalse(conn.isValid(), "Batch which can not be rolled back should invalidate connection");
}

/*!
 * Queries executed one after the other (drivers without pipeline)
 */
void
testPipeline() {
  using anch::sql::execute;
  using anch::sql::list;
  using anch::sql::one;
  MockConnection conn;
  const std::string update = "UPDATE t SET a = :a";
  const auto transactions = [](int begins, int commits, int rollbacks, std::string_view what) {
    anch::ut::assertThat(calls.begins == begins && calls.commits == commits && calls.rollbacks == rollbacks,
			 "{}: {} begins, {} commits, {} rollbacks", what, calls.begins, calls.commits, calls.rollbacks);
  };
  // Reads: no transaction
  const auto [rows, texts] = conn.pipeline(list<int32_t>("SELECT a FROM t"), list<std::string>("SELECT a FROM t WHERE a = :a", {{"a", 1}}));
  anch::ut::assertTrue(rows == std::vector<int32_t>{1, 1} && texts == std::vector<std::string>{"1", "1"}, "2 rows expected");
  transactions(0, 0, 0, "Reads");
  // One change: no transaction ; several queries with a change: own transaction
  const auto [alone] = conn.pipeline(execute(update, {{"a", 1}}));
  transactions(0, 0, 0, "One change");
  const auto [changed, read] = conn.pipeline(execute(update, {{"a", 1}}), list<int32_t>("SELECT a FROM t"));
  anch::ut::assertThat(alone == 1 && changed == 1 && read.size() == 2, "1 changed row and 2 rows expected");
  transactions(1, 1, 0, "Change and read");
  // Error of a row ( \c one reads only one row)
  expectError([&]() { conn.pipeline(execute(update, {{"a", 1}}), one<int32_t>("SELECT a FROM t")); }, "Two rows instead of one");
  transactions(2, 1, 1, "Error");
  // In a transaction: part of it, rolled back by the application
  conn.begin();
  conn.pipeline(execute(update, {{"a", 1}}), execute(update, {{"a", 2}}));
  transactions(3, 1, 1, "In a transaction");
  expectError([&]() { conn.pipeline(execute(update), execute(update, {{"a", 2}})); }, "Missing parameter");
  transactions(3, 1, 1, "Error in a transaction");
  conn.commit();
  transactions(3, 2, 1, "Committed");
  // Commit error, rollback error: unknown state
  conn._commitFailure = Failure::SQL;
  conn._rollbackFailure = Failure::SQL;
  expectError([&]() { conn.pipeline(execute(update, {{"a", 1}}), execute(update, {{"a", 2}})); }, "Commit should fail");
  anch::ut::assertFalse(conn.isValid(), "Transaction which can not be rolled back should invalidate connection");
  // Queries which ignore their result
  class Ignored: public anch::sql::PipelineQuery {
  public:
    using Result = bool;
    bool _update;
    explicit Ignored(bool update): PipelineQuery("SELECT 1", [](PreparedStatement&) {}), _update(update) {}
    virtual bool isUpdate() const noexcept override { return _update; }
    bool take() const noexcept { return true; }
  };
  MockConnection other;
  const auto [updated, ignored] = other.pipeline(Ignored(true), Ignored(false));
  anch::ut::assertTrue(updated && ignored, "Results expected");
}

void
testPreparedStatementErrors() {
  MockConnection conn;
  PreparedStatement& stmt = conn.prepareStatement("UPDATE t SET a = :a, c = :c WHERE b = :b OR d = :b");
  anch::ut::assertThat(stmt.getParameterCount() == 3 && stmt.getParameterNames() == std::vector<std::string>{"a", "c", "b"},
		       "{} parameters", stmt.getParameterCount());
  expectMessage([&stmt]() { stmt.set("other", 1); }, "no parameter 'other' in query (parameters: a, c, b): UPDATE t SET a = :a");
  stmt.set("a", 1);
  expectMessage([&stmt]() { stmt.executeUpdate(); }, "parameters 'c', 'b' have not been bound: UPDATE t SET");
  stmt.set("c", std::optional<int32_t>(2));
  expectMessage([&stmt]() { stmt.executeUpdate(); }, "parameter 'b' has not been bound");
  anch::ut::assertTrue(conn.isValid(), "Binding errors should not invalidate connection");
  stmt.setNull("b");
  // MySQL style: one value for each '?', a name used several times gives the same value (no copy)
  anch::ut::assertThat(stmt.getBindingCount() == 4, "{} bindings", stmt.getBindingCount());
  anch::ut::assertTrue(text(stmt.getBindingValue(0)) == "1" && text(stmt.getBindingValue(1)) == "2" && !text(stmt.getBindingValue(2)).has_value()
		       && &stmt.getBindingValue(2) == &stmt.getBindingValue(3), "Values should be '1', '2', NULL and NULL");
  anch::ut::assertThat(stmt.executeUpdate() == 1, "Update should succeed");
  // Parameters: values of previous executions are not reused, unknown names are refused
  const std::string query = "UPDATE t SET a = :a, c = :c WHERE b = :b OR d = :b";
  anch::ut::assertThat(conn.update(query, {{"a", 1}, {"c", "x"}, {"b", std::nullopt}}) == 1, "Update with parameters should succeed");
  expectMessage([&conn, &query]() { conn.update(query, {{"a", 1}, {"c", "x"}}); }, "parameter 'b' has not been bound");
  expectMessage([&conn, &query]() { conn.update(query, anch::sql::Parameters().add("a", 1).add("c", "x").addNull("b").add("e", 2)); },
		"no parameter 'e' in query");
  // Positional parameters are refused
  expectMessage([&conn]() { conn.prepareStatement("UPDATE t SET a = ? WHERE b = ?"); }, "positional parameters ('?') are not supported");
  anch::ut::assertTrue(conn.isValid(), "Binding errors should not invalidate connection");
  conn._failure = Failure::FATAL;
  expectError([&stmt]() { stmt.executeUpdate(); }, "Execution should fail");
  anch::ut::assertFalse(conn.isValid(), "Fatal error of prepared statement should invalidate connection");
}

void
testFieldsOf() {
  MockConnection conn;
  Pet pet;
  pet.id = 3;
  pet.name = "rex";
  pet.weight = 1.5;
  // Parameters are the fields of the same names (other fields are ignored), getters give values, setters are ignored
  const std::string query = "UPDATE pet SET name = :name, upper = :upper, nickname = :nickname, weight = :weight WHERE id = :id";
  anch::ut::assertThat(conn.update(query, anch::sql::fieldsOf(pet)) == 1, "Update with fields should succeed");
  PreparedStatement& stmt = conn.prepareStatement(query);
  anch::ut::assertTrue(text(stmt.getBindingValue(0)) == "rex" && text(stmt.getBindingValue(1)) == "REX" && !text(stmt.getBindingValue(2)).has_value()
		       && text(stmt.getBindingValue(3)) == "1.5" && text(stmt.getBindingValue(4)) == "3", "Unexpected fields values");
  // A parameter which is not a field (or which is only written) is not bound
  expectMessage([&conn, &pet]() { conn.update("UPDATE pet SET code = :legacy WHERE id = :id AND owner = :owner", anch::sql::fieldsOf(pet)); },
		"parameters 'legacy', 'owner' have not been bound");
  // Batch of described objects
  Pet other = pet;
  other.id = 4;
  other.nickname = "Bob";
  std::vector<Pet> pets{pet, other};
  anch::ut::assertThat(conn.batchUpdate("UPDATE pet SET nickname = :nickname WHERE id = :id", pets) == 2, "Batch should update 2 rows");
  PreparedStatement& batch = conn.prepareStatement("UPDATE pet SET nickname = :nickname WHERE id = :id");
  anch::ut::assertTrue(text(batch.getBindingValue(0)) == "Bob" && text(batch.getBindingValue(1)) == "4", "Last object values expected");
  anch::ut::assertTrue(conn.isValid(), "Binding errors should not invalidate connection");
}

void
testLists() {
  // Lists: PostgreSQL arrays, expanded IN lists for other databases (MySQL style here) ; strings are not lists
  static_assert(anch::sql::BindableList<std::vector<int32_t>> && anch::sql::BindableList<std::set<std::string>>
		&& !anch::sql::BindableList<std::string> && !anch::sql::BindableList<std::vector<std::vector<int32_t>>>
		&& anch::sql::Bindable<std::list<std::optional<int64_t>>>);
  anch::ut::assertThat(anch::sql::arrayLiteral({"1", "a\"b", "c\\d", anch::sql::Value()}) == "{\"1\",\"a\\\"b\",\"c\\\\d\",NULL}" && anch::sql::arrayLiteral({}) == "{}",
		       "Unexpected array literal '{}'", anch::sql::arrayLiteral({"1", "a\"b", "c\\d", anch::sql::Value()}));
  MockConnection conn;
  const std::string query = "SELECT a FROM t WHERE id IN (:ids) AND b = :b AND c NOT IN (:ids)";
  MockStatement& stmt = dynamic_cast<MockStatement&>(conn.prepareStatement(query));
  stmt.set("ids", std::vector<int32_t>{1, 2, 3});
  stmt.set("b", "x");
  delete stmt.executeQuery();
  anch::ut::assertThat(stmt._prepared.back() == "SELECT a FROM t WHERE id IN (?, ?, ?) AND b = ? AND c NOT IN (?, ?, ?)",
		       "Unexpected expanded query '{}'", stmt._prepared.back());
  anch::ut::assertTrue(stmt.getBindingCount() == 7 && text(stmt.getBindingValue(0)) == "1" && text(stmt.getBindingValue(2)) == "3"
		       && text(stmt.getBindingValue(3)) == "x" && text(stmt.getBindingValue(6)) == "3", "Unexpected expanded values");
  // Same size: not prepared again ; other size and empty list: prepared again
  stmt.set("ids", std::list<int32_t>{4, 5, 6});
  delete stmt.executeQuery();
  anch::ut::assertThat(stmt._prepared.size() == 2 && text(stmt.getBindingValue(0)) == "4", "{} prepared queries instead of 2", stmt._prepared.size());
  stmt.set("ids", std::vector<int32_t>());
  delete stmt.executeQuery();
  anch::ut::assertThat(stmt._prepared.back() == "SELECT a FROM t WHERE id IN (SELECT NULL FROM (SELECT 1) AS anch_empty WHERE 1 = 0)"
		       " AND b = ? AND c NOT IN (SELECT NULL FROM (SELECT 1) AS anch_empty WHERE 1 = 0)", "Unexpected query '{}'", stmt._prepared.back());
  // Value which is not a list: first query again
  stmt.set("ids", 7);
  delete stmt.executeQuery();
  anch::ut::assertThat(stmt._prepared.back() == "SELECT a FROM t WHERE id IN (?) AND b = ? AND c NOT IN (?)", "Unexpected query '{}'",
		       stmt._prepared.back());
  // Parameters, described objects and builder with lists
  anch::ut::assertThat(conn.update("UPDATE t SET a = 1 WHERE id IN (:ids)", {{"ids", std::vector<int64_t>{1, 2}}}) == 1, "Update with list");
  anch::sql::SQLQuery built = anch::sql::select().field("a").from("t")
    .where(anch::sql::clauses().AND("id", anch::sql::in, std::vector<int32_t>{1, 2}).AND("b", anch::sql::in, std::vector<int32_t>())).build();
  anch::ut::assertThat(built.getQuery() == "SELECT a FROM t WHERE id IN (:id)" && built.getParameters().values()[0].list->size() == 2,
		       "Unexpected built query '{}' (empty lists skip their clause)", built.getQuery());
  // Expanded list has to be the only item of an IN list
  expectMessage([&conn]() { conn.query("SELECT a FROM t WHERE id = ANY(:ids)", {{"ids", std::vector<int32_t>{1}}}); },
		"list parameter 'ids' has to be the only item of an IN list");
  anch::ut::assertTrue(conn.isValid(), "List errors should not invalidate connection");
}

void
testUuids() {
#ifdef ANCH_UUID
  // Canonical form (lowercase), optional values and lists
  const anch::UUID uuid("1B4E28BA-2FA1-11D2-883F-0016D3CCA427");
  static_assert(anch::sql::BindableScalar<anch::UUID> && anch::sql::BindableScalar<std::optional<anch::UUID>>
		&& anch::sql::BindableList<std::vector<anch::UUID>>);
  anch::ut::assertThat(text(anch::sql::toParameter(uuid)) == "1b4e28ba-2fa1-11d2-883f-0016d3cca427", "Unexpected UUID parameter '{}'",
		       text(anch::sql::toParameter(uuid)).value_or("NULL"));
  anch::ut::assertFalse(text(anch::sql::toParameter(std::optional<anch::UUID>())).has_value(), "Empty UUID should be NULL");
  anch::sql::BoundValue bound = anch::sql::toBound(std::vector<anch::UUID>{uuid, anch::UUID()});
  anch::ut::assertThat(text(bound.value) == "{\"1b4e28ba-2fa1-11d2-883f-0016d3cca427\",\"00000000-0000-0000-0000-000000000000\"}",
		       "Unexpected UUID array literal '{}'", text(bound.value).value_or("NULL"));
  MockConnection conn;
  MockStatement& stmt = dynamic_cast<MockStatement&>(conn.prepareStatement("SELECT a FROM t WHERE id = :id"));
  stmt.set("id", uuid);
  anch::ut::assertTrue(text(stmt.getBindingValue(0)) == "1b4e28ba-2fa1-11d2-883f-0016d3cca427", "Unexpected bound UUID");
  // Invalid UUID read: non fatal error
  conn.queryMapRow("SELECT a FROM t", [](ResultSet& res) {
    expectMessage([&res]() { res.get<anch::UUID>(0); }, "Invalid SQL UUID: Invalid UUID '1'");
    anch::UUID out;
    expectMessage([&res, &out]() { res.get<anch::UUID>(0, out); }, "Invalid SQL UUID");
  });
  anch::ut::assertTrue(conn.isValid(), "Invalid UUID should not invalidate connection");
#endif
}

void
testTimePoints() {
  using namespace std::chrono;
  // system_clock points in time are bound as anch::date::DateTime (text: ISO 8601 UTC with microseconds), other clocks are refused
  static_assert(anch::sql::BindableScalar<sys_seconds> && anch::sql::BindableScalar<sys_days> && anch::sql::BindableScalar<system_clock::time_point>
		&& anch::sql::BindableScalar<std::optional<sys_time<milliseconds>>> && anch::sql::BindableList<std::vector<sys_seconds>>
		&& !anch::sql::BindableScalar<steady_clock::time_point> && !anch::sql::BindableScalar<utc_seconds>);
  static_assert(anch::sql::SystemTimePoint<sys_days> && !anch::sql::SystemTimePoint<steady_clock::time_point>
		&& !anch::sql::SystemTimePoint<int64_t> && !anch::sql::SystemTimePoint<anch::date::DateTime>);
  const sys_seconds instant = sys_days(year(2026) / November / 30) + hours(12) + minutes(34) + seconds(56);
  const sys_time<microseconds> micro = instant + milliseconds(789) + microseconds(123);
  anch::ut::assertThat(anch::sql::toParameter(instant) == anch::sql::toParameter(anch::date::DateTime(instant)), "Unexpected parameter '{}'",
		       text(anch::sql::toParameter(instant)).value_or("NULL"));
  anch::ut::assertThat(anch::sql::toParameter(micro) == anch::sql::toParameter(anch::date::DateTime(time_point_cast<system_clock::duration>(micro)))
		       && text(anch::sql::toParameter(micro)) == "2026-11-30T12:34:56.789123Z", "Unexpected parameter '{}'", text(anch::sql::toParameter(micro)).value_or("NULL"));
  anch::ut::assertFalse(text(anch::sql::toParameter(std::optional<sys_seconds>())).has_value(), "Empty point in time should be NULL");
  // Fields of described objects
  MockConnection conn;
  Pet pet;
  pet.id = 3;
  pet.born = instant;
  const std::string query = "UPDATE pet SET born = :born WHERE id = :id";
  anch::ut::assertThat(conn.update(query, anch::sql::fieldsOf(pet)) == 1, "Update with fields should succeed");
  anch::ut::assertTrue(conn.prepareStatement(query).getBindingValue(0) == anch::sql::toParameter(instant), "Unexpected field value");
}

void
testResultTypes() {
  // Booleans: '1' / '0', only bool values (pointers are not booleans)
  static_assert(anch::sql::BindableScalar<bool> && anch::sql::BindableScalar<std::optional<bool>> && anch::sql::BindableList<std::vector<bool>>
		&& !anch::sql::BindableScalar<int*>);
  anch::ut::assertTrue(text(anch::sql::toParameter(true)) == "1" && text(anch::sql::toParameter(false)) == "0", "Booleans should be '1' and '0'");
  // Columns, floating point numbers and booleans
  mockRow = {{"id", "3"}, {"weight", "1.5"}, {"ratio", "-Infinity"}, {"pg", "t"}, {"my", "0"}, {"txt", "TRUE"}, {"empty", anch::sql::Value()},
	     {"bad", "1.5x"}};
  MockConnection conn;
  conn.queryMapRow("SELECT * FROM t", [](ResultSet& res) {
    anch::ut::assertTrue(res.columns() == std::vector<std::string>{"id", "weight", "ratio", "pg", "my", "txt", "empty", "bad"}, "Unexpected columns");
    anch::ut::assertTrue(res.columnIndex("weight") == 1 && !res.columnIndex("Weight").has_value() && !res.columnIndex("other").has_value(),
			 "Unexpected column index");
    anch::ut::assertTrue(res.get<double>(1) == 1.5 && res.get<float>("weight") == 1.5f, "Unexpected number");
    std::optional<double> ratio = res.get<double>(2);
    anch::ut::assertTrue(ratio && std::isinf(*ratio) && *ratio < 0, "-Infinity expected");
    anch::ut::assertTrue(res.get<bool>(3) == true && res.get<bool>(4) == false && res.get<bool>(5) == true, "Unexpected booleans");
    anch::ut::assertFalse(res.get<double>(6).has_value() || res.get<bool>(6).has_value(), "NULL expected");
    double number = 0.;
    bool flag = false;
    anch::ut::assertTrue(res.get<double>(6, number) && res.get<bool>(6, flag) && !res.get<bool>(3, flag) && flag, "Unexpected output values");
    expectMessage([&res]() { res.get<double>(7); }, "Can not convert '1.5x' into double");
    expectMessage([&res, &number]() { res.get<double>(7, number); }, "Can not convert '1.5x' into double");
    expectMessage([&res]() { res.get<bool>(7); }, "Can not convert '1.5x' into bool");
    expectMessage([&res]() { res.get<uint16_t>(7); }, "Can not convert '1.5x' into uint16_t");
  });
  mockRow = {{"a", "1"}};
}

void
testStrictValues() {
  // Values read by native libraries: converted only when the value is exactly representable, texts are parsed
  // completely (negative text read as unsigned is refused)
  mockRow = {{"big", int64_t(70000)}, {"negative", int64_t(-1)}, {"integral", 2.0}, {"fraction", 2.5}, {"flag", true},
	     {"two", int64_t(2)}, {"text", "-1"}, {"large", uint64_t(18446744073709551615u)}, {"bytes", anch::sql::Bytes{std::byte{0}, std::byte{255}}},
	     {"name", "ab"}};
  MockConnection conn;
  conn.queryMapRow("SELECT * FROM t", [](ResultSet& res) {
    anch::ut::assertTrue(res.get<int32_t>(0) == 70000 && res.get<int64_t>(1) == -1 && res.get<int64_t>(2) == 2 && res.get<int32_t>(4) == 1
			 && res.get<bool>(4) == true && res.get<double>(5) == 2.0 && res.get<std::string>(5) == "2" && res.get<int16_t>(6) == -1
			 && res.get<uint64_t>(7) == 18446744073709551615u && res.get<double>(2) == 2.0, "Unexpected converted values");
    expectMessage([&res]() { res.get<int16_t>(0); }, "Can not convert '70000' (int64_t) into int16_t");
    expectMessage([&res]() { res.get<uint32_t>(1); }, "Can not convert '-1' (int64_t) into uint32_t");
    expectMessage([&res]() { res.get<int64_t>(3); }, "Can not convert '2.5' (double) into int64_t");
    expectMessage([&res]() { res.get<bool>(5); }, "Can not convert '2' (int64_t) into bool");
    expectMessage([&res]() { res.get<uint16_t>(6); }, "Can not convert '-1' into uint16_t");
    expectMessage([&res]() { res.get<int64_t>(7); }, "Can not convert '18446744073709551615' (uint64_t) into int64_t");
    expectMessage([&res]() { res.get<anch::date::Date>(5); }, "Can not convert '2' (int64_t) into date");
    std::optional<anch::sql::Bytes> bytes = res.get<anch::sql::Bytes>(8);
    anch::ut::assertTrue(bytes && bytes->size() == 2 && (*bytes)[1] == std::byte{255}, "Unexpected bytes");
    std::optional<anch::sql::Bytes> text = res.get<anch::sql::Bytes>(9);
    anch::ut::assertTrue(text && text->size() == 2 && (*text)[0] == std::byte{'a'}, "Text read as bytes expected");
    expectMessage([&res]() { res.get<anch::sql::Bytes>(5); }, "Can not convert '2' (int64_t) into bytes");
  });
  anch::ut::assertTrue(conn.isValid(), "Conversion errors should not invalidate connection");
  anch::ut::assertTrue(anch::sql::toParameter(anch::sql::Bytes{std::byte{1}}) == anch::sql::Value(anch::sql::Bytes{std::byte{1}})
		       && std::holds_alternative<int64_t>(anch::sql::toParameter(int16_t(-3)))
		       && std::holds_alternative<uint64_t>(anch::sql::toParameter(uint32_t(3))), "Native parameter values expected");
  mockRow = {{"a", "1"}};
}

namespace {

  /*!
   * Check a value read with the two forms of \c get
   */
  template<typename T>
  void
  expectValue(ResultSet& res, const std::string& column, const T& expected) {
    T out{};
    anch::ut::assertTrue(res.get<T>(column) == expected, "Unexpected value of column " + column);
    anch::ut::assertTrue(!res.get<T>(column, out) && out == expected, "Unexpected output value of column " + column);
  }

  /*!
   * Check a column which can not be read as \c T with the two forms of \c get : the output value does not change
   */
  template<typename T>
  void
  expectRefused(ResultSet& res, const std::string& column, const std::string& message) {
    T out{};
    expectMessage([&res, &column]() { res.get<T>(column); }, message);
    expectMessage([&res, &column, &out]() { res.get<T>(column, out); }, message);
    anch::ut::assertTrue(out == T{}, "Output value of column " + column + " should not change");
  }

  /*!
   * Check \c NULL with the two forms of \c get : the output value does not change
   */
  template<typename... T>
  void
  expectNull(ResultSet& res, const std::string& column) {
    auto check = [&res, &column]<typename U>(U out) {
      const U before = out;
      anch::ut::assertFalse(res.get<U>(column).has_value(), "NULL expected");
      anch::ut::assertTrue(res.get<U>(column, out) && out == before, "NULL should not change the output value");
    };
    (check(T{}), ...);
  }

  /*!
   * Check the bounds of an integer type: native integers, floating point numbers and texts
   */
  template<typename I>
  void
  checkIntegerBounds(Connection& conn, const std::string& type) {
    using Limits = std::numeric_limits<I>;
    const std::string min = std::to_string(Limits::min());
    const std::string max = std::to_string(Limits::max());
    mockRow = {{"min", anch::sql::toParameter(Limits::min())}, {"max", anch::sql::toParameter(Limits::max())}, {"min_text", min},
	       {"max_text", max}, {"over_text", max + "0"}, {"over", 1e20}, {"under", -1e20}, {"nan", std::nan("")},
	       {"infinity", HUGE_VAL}, {"real", 12.0}, {"fraction", 12.5}, {"flag", true}, {"empty", ""}, {"space", " 1"}, {"plus", "+1"}};
    conn.queryMapRow("SELECT * FROM t", [&type](ResultSet& res) {
      expectValue<I>(res, "min", Limits::min());
      expectValue<I>(res, "max", Limits::max());
      expectValue<I>(res, "min_text", Limits::min());
      expectValue<I>(res, "max_text", Limits::max());
      expectValue<I>(res, "real", 12);
      expectValue<I>(res, "flag", 1);
      for(const char* column : {"over_text", "over", "under", "nan", "infinity", "fraction", "empty", "space", "plus"}) {
	expectRefused<I>(res, column, " into " + type);
      }
    });
    if constexpr(sizeof(I) < sizeof(int64_t)) { // native integers just out of range
      mockRow = {{"over", static_cast<int64_t>(Limits::max()) + 1}, {"under", static_cast<int64_t>(Limits::min()) - 1},
		 {"over_unsigned", static_cast<uint64_t>(Limits::max()) + 1}, {"over_real", static_cast<double>(Limits::max()) + 1.}};
      conn.queryMapRow("SELECT * FROM t", [&type](ResultSet& res) {
	for(const char* column : {"over", "under", "over_unsigned", "over_real"}) {
	  expectRefused<I>(res, column, " into " + type);
	}
      });
    }
  }

}

void
testIntegers() {
  MockConnection conn;
  checkIntegerBounds<int64_t>(conn, "int64_t");
  checkIntegerBounds<int32_t>(conn, "int32_t");
  checkIntegerBounds<int16_t>(conn, "int16_t");
  checkIntegerBounds<uint64_t>(conn, "uint64_t");
  checkIntegerBounds<uint32_t>(conn, "uint32_t");
  checkIntegerBounds<uint16_t>(conn, "uint16_t");
  // First floating point numbers out of the range of 64 bits integers: their maximum is not a double
  mockRow = {{"signed", 9223372036854775808.}, {"lowest", -9223372036854775808.}, {"unsigned", 18446744073709551616.}};
  conn.queryMapRow("SELECT * FROM t", [](ResultSet& res) {
    expectRefused<int64_t>(res, "signed", " into int64_t");
    expectValue<int64_t>(res, "lowest", std::numeric_limits<int64_t>::min());
    expectValue<uint64_t>(res, "signed", 9223372036854775808u);
    expectRefused<uint64_t>(res, "unsigned", " into uint64_t");
  });
  anch::ut::assertTrue(conn.isValid(), "Conversion errors should not invalidate connection");
  mockRow = {{"a", "1"}};
}

void
testFloatingsAndBooleans() {
  static constexpr float MAX_FLOAT = std::numeric_limits<float>::max();
  mockRow = {{"integer", int64_t(-3)}, {"unsigned", uint64_t(3)}, {"large", 1e300}, {"large_text", "1e300"}, {"negative", -1e300},
	     {"max", static_cast<double>(MAX_FLOAT)}, {"rounded", 3.4028235e38}, {"tenth", 0.1}, {"infinity", -HUGE_VAL}, {"nan", std::nan("")},
	     {"nan_text", "NaN"}, {"flag", true}, {"one", uint64_t(1)}, {"zero", uint64_t(0)}, {"two", uint64_t(2)}, {"real", 1.0}, {"no", "False"},
	     {"bytes", anch::sql::Bytes{std::byte{1}}}, {"null", anch::sql::Value()}};
  MockConnection conn;
  conn.queryMapRow("SELECT * FROM t", [](ResultSet& res) {
    expectValue<double>(res, "integer", -3.);
    expectValue<float>(res, "integer", -3.f);
    expectValue<double>(res, "unsigned", 3.);
    expectValue<float>(res, "unsigned", 3.f);
    expectValue<double>(res, "large", 1e300);
    expectValue<double>(res, "large_text", 1e300);
    // Too large for float: refused as the texts, never read as infinity
    for(const char* column : {"large", "large_text", "negative"}) {
      expectRefused<float>(res, column, " into float");
    }
    expectValue<float>(res, "max", MAX_FLOAT);
    expectValue<float>(res, "rounded", MAX_FLOAT); // shortest text of the maximum, read as double
    expectValue<float>(res, "tenth", 0.1f);
    expectValue<float>(res, "infinity", -HUGE_VALF);
    for(const char* column : {"nan", "nan_text"}) {
      anch::ut::assertTrue(std::isnan(res.get<float>(column).value_or(0.f)) && std::isnan(res.get<double>(column).value_or(0.)), "NaN expected");
    }
    expectRefused<double>(res, "flag", "Can not convert '1' (bool) into double");
    expectRefused<float>(res, "bytes", " (bytes) into float");
    expectValue<bool>(res, "flag", true);
    expectValue<bool>(res, "one", true);
    expectValue<bool>(res, "zero", false);
    expectValue<bool>(res, "no", false);
    expectRefused<bool>(res, "two", "Can not convert '2' (uint64_t) into bool");
    expectRefused<bool>(res, "integer", "Can not convert '-3' (int64_t) into bool");
    expectRefused<bool>(res, "real", " (double) into bool");
    expectNull<int64_t, int32_t, int16_t, uint64_t, uint32_t, uint16_t, double, float, bool, std::string, anch::sql::Bytes, anch::date::Date,
	       anch::date::Time, anch::date::DateTime, std::chrono::sys_seconds>(res, "null");
#ifdef ANCH_UUID
    expectNull<anch::UUID>(res, "null");
#endif
  });
  anch::ut::assertTrue(conn.isValid(), "Conversion errors should not invalidate connection");
  mockRow = {{"a", "1"}};
}

void
testDatesAndBytes() {
  using namespace std::chrono;
  using anch::date::Date;
  using anch::date::DateTime;
  using anch::date::Time;
  const sys_time<milliseconds> point = sys_days(year(2026) / November / 30) + hours(12) + minutes(34) + seconds(56) + milliseconds(789);
  const DateTime instant(time_point_cast<system_clock::duration>(point));
  std::string local;
  anch::date::DateFormatter("%Y-%m-%d %H:%M:%S.%s").format(instant, local);
  const anch::sql::Bytes bytes{std::byte{'a'}, std::byte{0}, std::byte{'b'}};
  const std::string binary("a\0b", 3);
  mockRow = {{"date", Date(2026, 11, 30)}, {"date_text", "2026-11-30"}, {"bad_date", "2026-02-30"}, {"time", Time(13, 45, 30)},
	     {"time_text", "13:45:30"}, {"bad_time", "24:00:00"}, {"instant", instant}, {"utc", "2026-11-30T12:34:56.789Z"},
	     {"offset", "2026-11-30t14:34:56.789+02:00"}, {"local", local},
	     {"bad_utc", "2026-13-30T12:34:56Z"}, {"infinity", "infinity"}, {"bytes", bytes}, {"text", binary}, {"number", int64_t(3)}};
  MockConnection conn;
  conn.queryMapRow("SELECT * FROM t", [&](ResultSet& res) {
    expectValue<Date>(res, "date", Date(2026, 11, 30));
    expectValue<Date>(res, "date_text", Date(2026, 11, 30));
    expectRefused<Date>(res, "bad_date", "Invalid SQL date: ");
    expectValue<Time>(res, "time", Time(13, 45, 30));
    expectValue<Time>(res, "time_text", Time(13, 45, 30));
    expectRefused<Time>(res, "bad_time", "Invalid SQL time: ");
    expectRefused<Time>(res, "number", "Can not convert '3' (int64_t) into time");
    for(const char* column : {"instant", "utc", "offset", "local"}) {
      expectValue<DateTime>(res, column, instant);
      expectValue<sys_time<milliseconds>>(res, column, point);
      expectValue<sys_seconds>(res, column, floor<seconds>(point));
    }
    // Invalid texts raise SqlException, as the other types
    for(const char* column : {"bad_utc", "infinity", "date_text"}) {
      expectRefused<DateTime>(res, column, "Invalid SQL date time: ");
      expectRefused<sys_seconds>(res, column, "Invalid SQL date time: ");
    }
    expectRefused<DateTime>(res, "number", "Can not convert '3' (int64_t) into date time");
    expectValue<anch::sql::Bytes>(res, "bytes", bytes);
    expectValue<anch::sql::Bytes>(res, "text", bytes);
    expectRefused<anch::sql::Bytes>(res, "number", "Can not convert '3' (int64_t) into bytes");
    expectValue<std::string>(res, "text", binary);
    expectValue<std::string>(res, "number", "3");
    expectValue<std::string>(res, "date", "2026-11-30");
    expectMessage([&res]() { res.get<std::string>(15); }, "try to retrieve index 15 but result set contains 15 fields");
    expectMessage([&res]() { res.get<int64_t>("other"); }, "Field other does not exist in result set. Available fields are [date,date_text,");
  });
  anch::ut::assertTrue(conn.isValid(), "Conversion errors should not invalidate connection");
  mockRow = {{"a", "1"}};
}

void
testRows() {
  static_assert(anch::sql::Row<Pet> && anch::sql::Row<int64_t> && anch::sql::Row<std::optional<std::string>> && anch::sql::Row<std::chrono::sys_seconds>
		&& !anch::sql::Row<std::vector<int32_t>> && !anch::sql::Row<char> && !anch::sql::Row<std::optional<std::optional<int32_t>>>);
  // Columns associated with fields by name (case ignored), other columns ignored, fields without column unchanged,
  // setters written, getters ignored
  mockRow = {{"ID", "3"}, {"name", "rex"}, {"nickname", anch::sql::Value()}, {"weight", "1.5"}, {"upper", "X"}, {"legacy", "L"}, {"extra", "?"}};
  MockConnection conn;
  std::vector<Pet> pets = conn.queryList<Pet>("SELECT * FROM pet");
  anch::ut::assertThat(pets.size() == 2, "{} pets instead of 2", pets.size());
  const Pet pet = pets[0]; // copy: pets is assigned again below
  anch::ut::assertTrue(pet.id == 3 && pet.name == "rex" && !pet.nickname.has_value() && pet.weight == 1.5 && pet.code == "L"
		       && pet.born == std::chrono::sys_seconds(), "Unexpected pet");
  pets = conn.queryList<Pet>("SELECT * FROM pet WHERE id = :id", {{"id", 3}});
  pets = conn.queryList<Pet>("SELECT * FROM pet WHERE id = :id", anch::sql::fieldsOf(pet));
  anch::ut::assertThat(pets.size() == 2, "{} pets instead of 2", pets.size());
  int count = 0;
  conn.queryEach<Pet>("SELECT * FROM pet WHERE id = :id", [&count](Pet&& read) { count += read.id == 3 ? 1 : 0; }, {{"id", 3}});
  anch::ut::assertThat(count == 2, "{} pets read one at a time instead of 2", count);
  // Current row of a result set
  conn.queryMapRow("SELECT * FROM pet", [](ResultSet& res) {
    Pet read;
    anch::sql::readRow(res, read);
    anch::ut::assertTrue(read.name == "rex" && anch::sql::rowAs<std::string>(res) == "3", "Unexpected row");
  });
  // Only row
  expectMessage([&conn]() { conn.queryOne<Pet>("SELECT * FROM pet"); }, "query returned more than one row");
  mockRows = 1;
  std::optional<Pet> one = conn.queryOne<Pet>("SELECT * FROM pet WHERE id = :id", {{"id", 3}});
  anch::ut::assertTrue(one && one->id == 3, "One pet expected");
  mockRows = 0;
  anch::ut::assertFalse(conn.queryOne<Pet>("SELECT * FROM pet").has_value(), "No pet expected");
  anch::ut::assertTrue(conn.queryList<Pet>("SELECT * FROM pet").empty(), "No pet expected");
  mockRows = 2;
  // Values: first column
  anch::ut::assertTrue(conn.queryList<int64_t>("SELECT id FROM pet") == std::vector<int64_t>{3, 3}, "Unexpected identifiers");
  // Vector reserved with the number of rows given by the driver
  mockRows = 5;
  mockRowCount = true;
  std::vector<int64_t> reserved = conn.queryList<int64_t>("SELECT id FROM pet");
  anch::ut::assertThat(reserved.size() == 5 && reserved.capacity() == 5, "{} rows in a vector of capacity {} instead of 5",
		       reserved.size(), reserved.capacity());
  mockRowCount = false;
  mockRows = 2;
  mockRow = {{"nickname", anch::sql::Value()}};
  anch::ut::assertTrue(conn.queryList<std::optional<std::string>>("SELECT nickname FROM pet") == std::vector<std::optional<std::string>>(2),
		       "NULL values expected");
  expectMessage([&conn]() { conn.queryList<std::string>("SELECT nickname FROM pet"); }, "column 'nickname' is NULL: the row is not optional");
  // NULL in a field which is not optional, invalid value
  mockRow = {{"id", "3"}, {"name", anch::sql::Value()}};
  expectMessage([&conn]() { conn.queryList<Pet>("SELECT * FROM pet"); }, "column 'name' is NULL: field 'name' is not optional");
  mockRow = {{"id", "3"}, {"weight", "heavy"}};
  expectMessage([&conn]() { conn.queryList<Pet>("SELECT * FROM pet"); }, "Can not convert 'heavy' into double");
  mockRow = {{"id", "3"}, {"legacy", anch::sql::Value()}};
  expectMessage([&conn]() { conn.queryList<Pet>("SELECT * FROM pet"); }, "column 'legacy' is NULL: field 'legacy' is not optional");
  anch::ut::assertTrue(conn.isValid(), "Rows errors should not invalidate connection");
  mockRow = {{"a", "1"}};
}

void
testOffsetTimes() {
  using namespace std::chrono_literals;
  using anch::date::OffsetTime;
  using anch::date::Time;
  static_assert(anch::sql::BindableScalar<OffsetTime> && anch::sql::Readable<std::optional<OffsetTime>>);
  anch::ut::assertThat(text(anch::sql::toParameter(OffsetTime(Time(13, 45, 30), 330min))) == "13:45:30+05:30", "Unexpected parameter");
  // PostgreSQL offsets: without minutes, with seconds (truncated)
  mockRow = {{"utc", "13:45:30Z"}, {"hour", "13:45:30.5+01"}, {"minutes", "13:45:30-05:30"}, {"seconds", "00:09:21+00:09:21"},
	     {"empty", anch::sql::Value()}, {"bad", "13:45:30"}};
  MockConnection conn;
  conn.queryMapRow("SELECT * FROM t", [](ResultSet& res) {
    anch::ut::assertTrue(res.get<OffsetTime>(0) == OffsetTime(Time(13, 45, 30), 0min)
			 && res.get<OffsetTime>(1) == OffsetTime(Time(13, 45, 30, 500'000'000), 60min)
			 && res.get<OffsetTime>(2) == OffsetTime(Time(13, 45, 30), -330min)
			 && res.get<OffsetTime>(3) == OffsetTime(Time(0, 9, 21), 9min), "Unexpected times");
    OffsetTime out;
    anch::ut::assertTrue(!res.get<OffsetTime>(4).has_value() && res.get<OffsetTime>(4, out) && !res.get<OffsetTime>(1, out)
			 && out.offset() == 60min, "Unexpected NULL handling");
    expectMessage([&res]() { res.get<OffsetTime>(5); }, "Invalid SQL time with offset");
  });
  mockRow = {{"a", "1"}};
}

void
testResultSetErrors() {
  MockConnection conn;
  int rows = 0;
  conn.queryMapRow("SELECT a FROM t", [&rows](ResultSet&) { ++rows; });
  anch::ut::assertThat(rows == 2, "{} rows", rows);
  conn._fetchFailure = Failure::FATAL;
  ResultSet* res = conn.query("SELECT a FROM t");
  expectError([res]() { res->next(); }, "Fetch should fail");
  delete res;
  anch::ut::assertFalse(conn.isValid(), "Fatal error while fetching rows should invalidate connection");
}

void
testPoolDiscardsInvalid() {
  MockPool pool(0, 1);
  {
    auto res = pool.borrowResource();
    MockConnection& conn = static_cast<MockConnection&>(res.get());
    conn._failure = Failure::FATAL;
    expectError([&conn]() { conn.update("UPDATE t SET a = 1"); }, "Update should fail");
  }
  {
    auto res = pool.borrowResource();
    anch::ut::assertTrue(res.get().isValid(), "A new valid connection should be borrowed");
  }
  anch::ut::assertThat(calls.created == 2, "Invalid connection should be replaced: {} created", calls.created);
}

void
testPoolReleasesTransaction() {
  MockPool pool(0, 1);
  {
    auto res = pool.borrowResource();
    res.get().begin();
    res.get().update("UPDATE t SET a = 1");
  } // released: rolled back, even without error
  anch::ut::assertThat(calls.rollbacks == 1 && calls.commits == 0, "Unfinished transaction should be rolled back on return: {} rollbacks, {} commits", calls.rollbacks, calls.commits);
  {
    auto res = pool.borrowResource();
    res.get().begin();
    res.get().update("UPDATE t SET a = 1");
    res.get().commit();
  } // released: nothing to do
  anch::ut::assertThat(calls.commits == 1 && calls.rollbacks == 1, "Committed transaction should be kept: {} commits, {} rollbacks", calls.commits, calls.rollbacks);
  {
    auto res = pool.borrowResource();
    MockConnection& conn = static_cast<MockConnection&>(res.get());
    conn.begin();
    conn._failure = Failure::SQL;
    expectError([&conn]() { conn.update("UPDATE t SET a = 1"); }, "Update should fail");
    conn._failure = Failure::NONE;
  } // released: rolled back, connection kept
  anch::ut::assertThat(calls.rollbacks == 2, "Transaction with error should be rolled back on return: {} rollbacks", calls.rollbacks);
  {
    auto res = pool.borrowResource();
    anch::ut::assertTrue(res.get().isValid(), "Connection should be reused");
  }
  anch::ut::assertThat(calls.created == 1, "Valid connection should be reused: {} created", calls.created);
}

void
testStatementCacheLru() {
  MockConnection conn(2);
  PreparedStatement* a = &conn.prepareStatement("SELECT a FROM t WHERE id = :id");
  PreparedStatement* b = &conn.prepareStatement("SELECT b FROM t WHERE id = :id");
  anch::ut::assertTrue(&conn.prepareStatement("SELECT a FROM t WHERE id = :id") == a, "Cached statement should be reused");
  anch::ut::assertThat(calls.prepared == 2, "Cached statement should not be prepared again: {} prepared", calls.prepared);
  conn.prepareStatement("SELECT c FROM t WHERE id = :id"); // 'b' is the least recently used statement
  anch::ut::assertThat(conn.getCachedStatementCount() == 2, "Cache should be bounded: {} statements", conn.getCachedStatementCount());
  anch::ut::assertThat(calls.deallocated == 1 && calls.deleted == 1, "Evicted statement should be deallocated and deleted: {} deallocated, {} deleted", calls.deallocated, calls.deleted);
  anch::ut::assertTrue(&conn.prepareStatement("SELECT a FROM t WHERE id = :id") == a, "Recently used statement should be kept");
  anch::ut::assertThat(conn.update("UPDATE t SET b = :b WHERE id = :id", {{"b", 1}, {"id", 2}}) == 1, "Update should succeed");
  anch::ut::assertThat(calls.prepared == 4, "Evicted statement should be prepared again: {} prepared", calls.prepared);
  (void)b;
}

void
testStatementCacheBusy() {
  MockConnection conn(1);
  ResultSet* res = conn.query("SELECT a FROM t WHERE id = :id", {{"id", 1}});
  conn.prepareStatement("SELECT b FROM t WHERE id = :id");
  anch::ut::assertThat(conn.getCachedStatementCount() == 2, "Statement with an alive result set should not be evicted: {} statements", conn.getCachedStatementCount());
  anch::ut::assertThat(calls.deleted == 0, "No statement should be deleted: {} deleted", calls.deleted);
  int rows = 0;
  while(res->next()) {
    ++rows;
  }
  anch::ut::assertThat(rows == 2, "Result set should still be readable: {} rows", rows);
  delete res;
  conn.prepareStatement("SELECT c FROM t WHERE id = :id");
  anch::ut::assertThat(conn.getCachedStatementCount() == 1, "Cache should come back to its size: {} statements", conn.getCachedStatementCount());
  anch::ut::assertThat(calls.deallocated == 2, "Both statements should be evicted: {} deallocated", calls.deallocated);
  // Nested queries: the outer statement is kept while its rows are read +
  rows = 0;
  conn.queryMapRow("SELECT a FROM t WHERE id = :id", [&conn, &rows](ResultSet&) {
    conn.queryMapRow("SELECT d FROM t WHERE id = :id", [&rows](ResultSet&) { ++rows; }, {{"id", 2}});
  }, {{"id", 1}});
  anch::ut::assertThat(rows == 4, "Nested queries should read every row: {} rows", rows);
  // Nested queries: the outer statement is kept while its rows are read -
}

void
testStatementCacheNestedSameQuery() {
  // A statement is not executed again while its result set is read: an other one is prepared
  MockConnection conn(4);
  int rows = 0;
  PreparedStatement* outer = &conn.prepareStatement("SELECT a FROM t WHERE id = :id"); // used by queryMapRow
  conn.queryMapRow("SELECT a FROM t WHERE id = :id", [&conn, &rows, &outer](ResultSet&) {
    PreparedStatement& inner = conn.prepareStatement("SELECT a FROM t WHERE id = :id");
    anch::ut::assertTrue(&inner != outer, "Busy statement should not be returned");
    conn.queryMapRow("SELECT a FROM t WHERE id = :id", [&rows](ResultSet&) { ++rows; }, {{"id", 2}});
  }, {{"id", 1}});
  anch::ut::assertThat(rows == 4, "Nested queries should read every row: {} rows", rows);
  anch::ut::assertThat(calls.prepared == 2, "Inner statement should be reused for each outer row: {} prepared", calls.prepared);
  anch::ut::assertThat(conn.getCachedStatementCount() == 2, "Both statements should be cached: {} statements", conn.getCachedStatementCount());
  PreparedStatement& again = conn.prepareStatement("SELECT a FROM t WHERE id = :id");
  anch::ut::assertThat(calls.prepared == 2, "Free statement should be reused: {} prepared", calls.prepared);
  // Busy statement replaced by an other one is evicted as any statement
  conn.setStatementCacheSize(1);
  anch::ut::assertThat(conn.getCachedStatementCount() == 1 && calls.deleted == 1, "{} statements, {} deleted", conn.getCachedStatementCount(), calls.deleted);
  anch::ut::assertTrue(&conn.prepareStatement("SELECT a FROM t WHERE id = :id") == &again, "Indexed statement should be kept");
}

void
testStatementCacheInvalidated() {
  MockConnection conn(4);
  dynamic_cast<MockStatement&>(conn.prepareStatement("SELECT a FROM t WHERE id = :id")).markInvalid();
  conn.prepareStatement("SELECT a FROM t WHERE id = :id");
  anch::ut::assertThat(calls.prepared == 2 && calls.deallocated == 1 && calls.deleted == 1,
		       "Invalidated statement should be replaced: {} prepared, {} deallocated, {} deleted", calls.prepared, calls.deallocated, calls.deleted);
  anch::ut::assertThat(conn.getCachedStatementCount() == 1, "{} statements", conn.getCachedStatementCount());
  // Invalidated statement used by a result set: replaced, kept until the result set is destroyed
  PreparedStatement& busy = conn.prepareStatement("SELECT a FROM t WHERE id = :id");
  busy.set("id", 1);
  ResultSet* res = busy.executeQuery();
  dynamic_cast<MockStatement&>(busy).markInvalid();
  calls = Calls();
  PreparedStatement& other = conn.prepareStatement("SELECT a FROM t WHERE id = :id");
  anch::ut::assertTrue(&other != &busy && calls.prepared == 1 && calls.deleted == 0,
		       "Busy invalidated statement should be replaced and kept");
  // Replacement invalidated too (free): prepared again
  dynamic_cast<MockStatement&>(other).markInvalid();
  conn.prepareStatement("SELECT a FROM t WHERE id = :id");
  anch::ut::assertThat(calls.prepared == 2 && calls.deleted == 1, "{} prepared, {} deleted", calls.prepared, calls.deleted);
  int rows = 0;
  while(res->next()) {
    ++rows;
  }
  anch::ut::assertThat(rows == 2, "Result set should still be readable: {} rows", rows);
  delete res;
}

void
testStatementCacheSize() {
  {
    MockConnection conn;
    anch::ut::assertThat(conn.getStatementCacheSize() == anch::sql::DEFAULT_STATEMENT_CACHE_SIZE, "Default size: {}", conn.getStatementCacheSize());
    expectError([&conn]() { conn.setStatementCacheSize(0); }, "Size 0 should be refused");
    for(int i = 0 ; i < 5 ; ++i) {
      conn.prepareStatement("SELECT a FROM t WHERE id = " + std::to_string(i));
    }
    conn.setStatementCacheSize(2);
    anch::ut::assertThat(conn.getCachedStatementCount() == 2, "Reducing size should evict statements: {} statements", conn.getCachedStatementCount());
    anch::ut::assertThat(calls.deallocated == 3, "{} deallocated", calls.deallocated);
  }
  anch::ut::assertThat(calls.deallocated == 3 && calls.deleted == 5, "Connection destruction should delete statements without deallocating them: {} deallocated, {} deleted", calls.deallocated, calls.deleted);
  expectError([]() { MockConnection conn(0); }, "Connection with size 0 should be refused");
}

void
testFactoryWithoutDatabase() {
  anch::conf::Configuration::loader().name("db_none").load();
  SqlConnectionFactory& factory = SqlConnectionFactory::getInstance();
  for(const bool pool : {false, true}) {
    try {
      if(pool) {
	factory.getPool("missing");
      } else {
	std::unique_ptr<Connection>(factory.createConnection("missing"));
      }
      anch::ut::fail("A missing configuration should raise an exception");
    } catch(const SqlException& e) {
      anch::ut::assertThat(std::string(e.what()).find("missing does not exist") != std::string::npos,
			   "Unexpected error '{}'", e.what());
    }
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH SQL connection errors unit tests")
    .description("Test error reporting, connection validity and pool release without database")
    .beforeTest(resetCalls)
    .add("fatal-invalidates", testFatalInvalidates)
    .add("sql-error-keeps-valid", testSqlErrorKeepsValid)
    .add("release-rolls-back", testReleaseRollsBack)
    .add("release-unknown-state", testReleaseUnknownState)
    .add("deferred-begin", testDeferredBegin)
    .add("batch-transaction", testBatchTransaction)
    .add("prepared-statement-errors", testPreparedStatementErrors)
    .add("fields-of", testFieldsOf)
    .add("lists", testLists)
    .add("uuids", testUuids)
    .add("time-points", testTimePoints)
    .add("result-types", testResultTypes)
    .add("strict-values", testStrictValues)
    .add("integers", testIntegers)
    .add("floatings-and-booleans", testFloatingsAndBooleans)
    .add("dates-and-bytes", testDatesAndBytes)
    .add("pipeline", testPipeline)
    .add("rows", testRows)
    .add("offset-times", testOffsetTimes)
    .add("result-set-errors", testResultSetErrors)
    .add("pool-discards-invalid", testPoolDiscardsInvalid)
    .add("pool-releases-transaction", testPoolReleasesTransaction)
    .add("statement-cache-lru", testStatementCacheLru)
    .add("statement-cache-busy", testStatementCacheBusy)
    .add("statement-cache-nested-same-query", testStatementCacheNestedSameQuery)
    .add("statement-cache-invalidated", testStatementCacheInvalidated)
    .add("statement-cache-size", testStatementCacheSize)
    .add("factory-without-database", testFactoryWithoutDatabase)
    ;
}
