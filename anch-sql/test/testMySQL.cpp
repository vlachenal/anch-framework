/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2016 Vincent Lachenal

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
#include "sql/mysqlConnection.hpp"

#include <iostream>
#include <limits>
#include <functional>
#include <list>

#include "ut/assert.hpp"
#include "commonTests.hpp"
#include "ut/unit.hpp"

using anch::sql::Connection;
using anch::sql::MySQLConnection;
using anch::sql::SqlException;
using anch::sql::ResultSet;
using anch::sql::PreparedStatement;


std::string nullStr("NULL");

class Person {
public:
  uint32_t _id;
  std::string _firstName;
  std::string _lastName;
  std::string _birthDate;
  std::string _email;

public:
  Person(): _id(), _firstName(), _lastName(), _birthDate(), _email() {}
  virtual ~Person() {}

  inline uint32_t getId() const {return _id;}
  inline void setId(uint32_t id) {_id = id;}
  inline const std::string& getFirstName() const {return _firstName;}
  inline void setFirstName(const std::string& firstName) {_firstName = firstName;}
  inline const std::string& getLastName() const {return _lastName;}
  inline void setLastName(const std::string& lastName) {_lastName = lastName;}
  inline const std::string& getBirthDate() const {return _birthDate;}
  inline void setBirthDate(const std::string& birthDate) {_birthDate = birthDate;}
  inline const std::string& getEmail() const {return _email;}
  inline void setEmail(const std::string& email) {_email = email;}
};

MySQLConnection* dbCon;

void
beforeAll() {
  std::cout << "Enter in MySQL unit tests" << std::endl << std::endl;
  dbCon = new MySQLConnection({
      .driver = "",
      .database = "anch_test",
      .hostname = "localhost",
      .port = 3306,
      .user = "anch",
      .password = "anch",
      .application = "mysql"
    });
}

void
afterAll() {
  std::cout << "Exit MySQL unit tests" << std::endl;
  if(dbCon != NULL) {
    delete dbCon;
  }
}

/*!
 * Reset test data before each test: only the 4 rows created by the database initialization script (ids 1 to 4) are
 * kept, so that tests depend neither on each other nor on previous executions
 */
void
resetData() {
  dbCon->update("DELETE FROM T_Test WHERE id > 4");
}

/*!
 * Insert the 'Test' person used as precondition by update and delete tests
 *
 * \param firstName the person first name
 */
void
insertTestPerson(const std::string& firstName) {
  uint64_t nbRow = dbCon->update("INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES('" + firstName + "','Test','2016-03-22','precondition.test@yopmail.com')");
  anch::ut::assertThat(nbRow == 1, "Precondition: number of inserted rows should be 1 instead of {}", nbRow);
}

void
testQueryManualHandling() {
  std::cout << "Execute 'SELECT id,first_name,last_name,birth_date,email FROM T_Test' with manual result handling" << std::endl;
  ResultSet* res = dbCon->query("SELECT id,first_name,last_name,birth_date,email FROM T_Test");
  try {
    int row = 0;
    while(res->next()) {
      std::cout << "Row " << row << std::endl;
      std::optional<uint32_t> id = res->get<uint32_t>(0);
      std::cout << "id=";
      if(!id) {
	std::cout << "NULL";
      } else {
	std::cout << id.value();
      }
      std::cout << std::endl;
      std::optional<std::string> fName = res->get<std::string>(1);
      std::cout << "first name=" << (!fName ? nullStr : fName.value()) << std::endl;
      std::optional<std::string> lName = res->get<std::string>(2);
      std::cout << "last name=" << (!lName ? nullStr : lName.value()) << std::endl;
      std::optional<std::string> bDate = res->get<std::string>("birth_date");
      std::cout << "birth date=" << (!bDate ? nullStr : bDate.value()) << std::endl;
      std::optional<std::string> email = res->get<std::string>(4);
      std::cout << "email=" << (!email ? nullStr : email.value()) << std::endl;
      row++;
    }
    delete res;
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    delete res;
    anch::ut::fail(oss.str());
  } catch(...) {
    delete res;
    throw;
  }
}

void
testQueryRowResultHandling() {
  std::cout << "Execute 'SELECT id,first_name,last_name,birth_date,email FROM T_Test' with per row result handling" << std::endl;
  std::list<Person> persons;
  try {
    dbCon->queryMapRow("SELECT id,first_name,last_name,birth_date,email FROM T_Test", [&persons](ResultSet& resSet) {
      Person person;
      resSet.get<uint32_t>(0,person._id);
      resSet.get<std::string>(1,person._firstName);
      resSet.get<std::string>(2,person._lastName);
      resSet.get<std::string>(3,person._birthDate);
      resSet.get<std::string>(4,person._email);
      persons.push_back(person);
    });
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    anch::ut::fail(oss.str());
  }
  std::cout << "Found " << persons.size() << " persons." << std::endl;
  for(const Person& pers : persons) {
    std::cout << "Person " << pers._id << ":" << std::endl;
    std::cout << "first name: " << pers._firstName << std::endl;
    std::cout << "last name: " << pers._lastName << std::endl;
    std::cout << "birth data: " << pers._birthDate << std::endl;
    std::cout << "email: " << pers._email << std::endl;
  }
}

void
testQueryResultSetHandling() {
  std::cout << "Execute 'SELECT id,first_name,last_name,birth_date,email FROM T_Test' with result set extracting" << std::endl;
  try {
    dbCon->queryExtract("SELECT id,first_name,last_name,birth_date,email FROM T_Test", [](ResultSet& resSet) {
      while(resSet.next()) {
	Person pers;
	resSet.get<uint32_t>(0,pers._id);
	resSet.get<std::string>(1,pers._firstName);
	resSet.get<std::string>(2,pers._lastName);
	resSet.get<std::string>(3,pers._birthDate);
	resSet.get<std::string>(4,pers._email);
	std::cout << "Person " << pers._id << ":" << std::endl;
	std::cout << "first name: " << pers._firstName << std::endl;
	std::cout << "last name: " << pers._lastName << std::endl;
	std::cout << "birth data: " << pers._birthDate << std::endl;
	std::cout << "email: " << pers._email << std::endl;
      }
    });
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    anch::ut::fail(oss.str());
  }
}

void
testInsert() {
  std::cout << "Execute 'INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES('Insert','Test','2016-03-22','insert.test@yopmail.com')'" << std::endl;
  try {
    uint64_t nbRow = dbCon->update("INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES('Insert','Test','2016-03-22','insert.test@yopmail.com')");
    if(nbRow != 1) {
      std::ostringstream oss;
      oss << "Number of affected rows should be 1 instead of " << nbRow;
      anch::ut::fail(oss.str());
    }
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    anch::ut::fail(oss.str());
  }
}

void
testUpdate() {
  insertTestPerson("Insert");
  std::cout << "Execute 'UPDATE T_Test SET first_name = 'Update', email = 'update.test@yopmail.com' WHERE first_name = 'Insert' AND last_name = 'Test''" << std::endl;
  try {
    uint64_t nbRow = dbCon->update("UPDATE T_Test SET first_name = 'Update', email = 'update.test@yopmail.com' WHERE first_name = 'Insert' AND last_name = 'Test'");
    if(nbRow != 1) {
      std::ostringstream oss;
      oss << "Number of affected rows should be 1 instead of " << nbRow;
      anch::ut::fail(oss.str());
    }
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    anch::ut::fail(oss.str());
  }
}

void
testDelete() {
  insertTestPerson("Update");
  std::cout << "Execute 'DELETE FROM T_Test WHERE first_name = 'Update' AND last_name = 'Test''" << std::endl;
  try {
    uint64_t nbRow = dbCon->update("DELETE FROM T_Test WHERE first_name = 'Update' AND last_name = 'Test'");
    if(nbRow != 1) {
      std::ostringstream oss;
      oss << "Number of affected rows should be 1 instead of " << nbRow;
      anch::ut::fail(oss.str());
    }
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    anch::ut::fail(oss.str());
  }
}

void
testQueryStmtRowHandling() {
  std::cout << "Prepare and execute statement 'SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE id = :id' with per row result handling" << std::endl;
  ResultSet* res = NULL;
  try {
    PreparedStatement& stmtS = dbCon->prepareStatement("SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE id = :id");
    stmtS.set("id", 1);
    res = stmtS.executeQuery();
    int row = 0;
    while(res->next()) {
      std::cout << "Row " << row << std::endl;
      std::optional<uint32_t> id = res->get<uint32_t>(0);
      std::cout << "id=";
      if(!id) {
	std::cout << "NULL";
      } else {
	std::cout << id.value();
      }
      std::cout << std::endl;
      std::optional<std::string> fName = res->get<std::string>(1);
      std::cout << "first name=" << (!fName ? nullStr : fName.value()) << std::endl;
      std::optional<std::string> lName = res->get<std::string>(2);
      std::cout << "last name=" << (!lName ? nullStr : lName.value()) << std::endl;
      std::optional<std::string> bDate = res->get<std::string>("birth_date");
      std::cout << "birth date=" << (!bDate ? nullStr : bDate.value()) << std::endl;
      std::optional<std::string> email = res->get<std::string>(4);
      std::cout << "email=" << (!email ? nullStr : email.value()) << std::endl;
      row++;
    }
    delete res;
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    if(res != NULL) {
      delete res;
    }
    anch::ut::fail(oss.str());
  }
}

void
testStmtInsert() {
  std::cout << "Execute 'INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES(:first,:last,:birth,:email)'" << std::endl;
  try {
    PreparedStatement& stmtI = dbCon->prepareStatement("INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES(:first,:last,:birth,:email)");
    stmtI.set("first", "Insert");
    stmtI.set("last", "Test");
    stmtI.set("birth", "2016-03-22");
    stmtI.set("email", "insert.test@yopmail.com");
    auto nbRow = stmtI.executeUpdate();
    if(nbRow != 1) {
      std::ostringstream oss;
      oss << "Number of affected rows should be 1 instead of " << nbRow;
      anch::ut::fail(oss.str());
    }
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    anch::ut::fail(oss.str());
  }
}

void
testStmtUpdate() {
  insertTestPerson("Insert");
  std::cout << "Execute 'UPDATE T_Test SET first_name = :newFirst, email = :email WHERE first_name = :first AND last_name = :last'" << std::endl;
  try {
    PreparedStatement& stmtU = dbCon->prepareStatement("UPDATE T_Test SET first_name = :newFirst, email = :email WHERE first_name = :first AND last_name = :last");
    stmtU.set("newFirst", "Update");
    stmtU.set("email", "update.test@yopmail.com");
    stmtU.set("first", "Insert");
    stmtU.set("last", "Test");
    auto nbRow = stmtU.executeUpdate();
    if(nbRow != 1) {
      std::ostringstream oss;
      oss << "Number of affected rows should be 1 instead of " << nbRow;
      anch::ut::fail(oss.str());
    }
  } catch(const anch::sql::SqlException& e) {
    std::ostringstream oss;
    oss <<  "Error on SQL query: " << e.what();
    std::cerr << oss.str() << std::endl;
    anch::ut::fail(oss.str());
  }
}

void
testTransaction() {
  std::cout << "Begin transaction tests" << std::endl;

  std::cout << "Begin transaction" << std::endl;
  dbCon->startTransaction();
  std::cout << "Execute 'INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES('Roll','Back','2016-03-22','roll.back@yopmail.com')'" << std::endl;
  auto nbRow = dbCon->update("INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES('Roll','Back','2016-03-22','roll.back@yopmail.com')");
  if(nbRow != 1) {
    std::ostringstream oss;
    oss << "Number of affected rows should be 1 instead of " << nbRow;
    anch::ut::fail(oss.str());
  }
  std::cout << "Execute 'SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE first_name = 'Roll''" << std::endl;
  std::list<Person> persons;
  dbCon->queryMapRow("SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE first_name = 'Roll'", [&persons](ResultSet& resSet) {
    Person person;
    resSet.get<uint32_t>(0,person._id);
    resSet.get<std::string>(1,person._firstName);
    resSet.get<std::string>(2,person._lastName);
    resSet.get<std::string>(3,person._birthDate);
    resSet.get<std::string>(4,person._email);
    persons.push_back(person);
  });
  if(persons.size() != 1) {
    std::ostringstream oss;
    oss << "Found " << persons.size() << " persons instead of 1";
    anch::ut::fail(oss.str());
  }
  std::cout << "Found " << persons.size() << " persons" << std::endl;
  std::cout << "Rollback transaction" << std::endl;
  dbCon->rollback();
  std::cout << "Execute 'SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE first_name = 'Roll''" << std::endl;
  persons.clear();
  dbCon->queryMapRow("SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE first_name = 'Roll'", [&persons](ResultSet& resSet) {
    Person person;
    resSet.get<uint32_t>(0,person._id);
    resSet.get<std::string>(1,person._firstName);
    resSet.get<std::string>(2,person._lastName);
    resSet.get<std::string>(3,person._birthDate);
    resSet.get<std::string>(4,person._email);
    persons.push_back(person);
  });
  if(persons.size() != 0) {
    std::ostringstream oss;
    oss << "Found " << persons.size() << " persons instead of 0";
    anch::ut::fail(oss.str());
  }

  std::cout << "Found " << persons.size() << " persons" << std::endl;
  dbCon->startTransaction();
  std::cout << "Execute 'INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES('Com','Mit','2016-03-22','com.mit@yopmail.com')'" << std::endl;
  nbRow = dbCon->update("INSERT INTO T_Test (first_name,last_name,birth_date,email) VALUES('Com','Mit','2016-03-22','com.mit@yopmail.com')");
  if(nbRow != 1) {
    std::ostringstream oss;
    oss << "Number of affected rows should be 1 instead of " << nbRow;
    anch::ut::fail(oss.str());
  }
  std::cout << "Execute 'SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE first_name = 'Com''" << std::endl;
  persons.clear();
  dbCon->queryMapRow("SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE first_name = 'Com'", [&persons](ResultSet& resSet) {
    Person person;
    resSet.get<uint32_t>(0,person._id);
    resSet.get<std::string>(1,person._firstName);
    resSet.get<std::string>(2,person._lastName);
    resSet.get<std::string>(3,person._birthDate);
    resSet.get<std::string>(4,person._email);
    persons.push_back(person);
  });
  if(persons.size() != 1) {
    std::ostringstream oss;
    oss << "Found " << persons.size() << " persons instead of 1";
    anch::ut::fail(oss.str());
  }
  std::cout << "Found " << persons.size() << " persons" << std::endl;
  std::cout << "Commit transaction" << std::endl;
  dbCon->commit();
  std::cout << "Execute 'SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE first_name = 'Com''" << std::endl;
  persons.clear();
  dbCon->queryMapRow("SELECT id,first_name,last_name,birth_date,email FROM T_Test WHERE first_name = 'Com'", [&persons](ResultSet& resSet) {
    Person person;
    resSet.get<uint32_t>(0,person._id);
    resSet.get<std::string>(1,person._firstName);
    resSet.get<std::string>(2,person._lastName);
    resSet.get<std::string>(3,person._birthDate);
    resSet.get<std::string>(4,person._email);
    persons.push_back(person);
  });
  if(persons.size() != 1) {
    std::ostringstream oss;
    oss << "Found " << persons.size() << " persons instead of 1";
    anch::ut::fail(oss.str());
  }
  std::cout << "Found " << persons.size() << " persons" << std::endl;

  std::cout << "Execute 'DELETE FROM T_Test WHERE first_name = 'Com' AND last_name = 'Mit''" << std::endl;
  nbRow = dbCon->update("DELETE FROM T_Test WHERE first_name = 'Com' AND last_name = 'Mit'");
  if(nbRow != 1) {
    std::ostringstream oss;
    oss << "Number of affected rows should be 1 instead of " << nbRow;
    anch::ut::fail(oss.str());
  }

  std::cout << "End transaction tests" << std::endl;
}

void
testOperators() {
  testStmtOperators(*dbCon);
}

void
testNull() {
  testStmtNull(*dbCon);
}

void
testNamed() {
  testStmtNamed(*dbCon);
}

void
testBuilder() {
  testBuilderQuery(*dbCon);
}

void
testFields() {
  testStmtFields(*dbCon);
}

void
testQueriesPipeline() {
  testStmtPipeline(*dbCon);
}

void
testBatches() {
  testStmtBatches(*dbCon);
}

void
testLists() {
  testStmtLists(*dbCon);
}

void
testDates() {
  testStmtDates(*dbCon, 0);
}

void
testUuids() {
  testStmtUuids(*dbCon);
}

void
testTimePoints() {
  testStmtTimePoints(*dbCon, "CAST(:t AS DATETIME(6))", true);
}

void
testResultTypes() {
  testStmtResultTypes(*dbCon, "DOUBLE", "CAST(:b AS SIGNED) <> 0");
}

void
testNativeTypes() {
  using namespace std::chrono;
  const anch::sql::Bytes bytes{std::byte{0}, std::byte{255}, std::byte{0}};
  const anch::date::DateTime instant(sys_days(year(2026) / November / 30) + hours(12) + minutes(34) + seconds(56) + microseconds(789123));
  const anch::date::Time time(13, 45, 30, 123456000);
  // Parameters and columns of prepared statements in binary protocol
  dbCon->queryMapRow("SELECT :i AS c0, :big AS c1, :d AS c2, :s AS c3, :x AS c4, :e AS c5, :n AS c6, :b AS c7, CAST(:t AS DATETIME(6)) AS c8, "
		     "CAST(:day AS DATE) AS c9, CAST(:time AS TIME(6)) AS c10, CAST(:i AS DECIMAL(10, 2)) AS c11, "
		     "TIMESTAMPDIFF(MICROSECOND, '2026-11-30 12:34:56', :t) AS c12", [&](anch::sql::ResultSet& res) {
    anch::ut::assertTrue(res.get<int64_t>(0) == -3 && res.get<std::string>(0) == "-3", "Unexpected integer");
    anch::ut::assertThat(res.get<uint64_t>(1) == std::numeric_limits<uint64_t>::max(), "Unexpected unsigned integer {}", res.get<std::string>(1).value_or("NULL"));
    anch::ut::assertTrue(res.get<double>(2) == 1.5 && res.get<std::string>(3) == "x", "Unexpected double or text");
    anch::ut::assertTrue(res.get<anch::sql::Bytes>(4) == bytes, "Unexpected binary value");
    std::optional<anch::sql::Bytes> empty = res.get<anch::sql::Bytes>(5);
    anch::ut::assertTrue(empty.has_value() && empty->empty() && !res.get<anch::sql::Bytes>(6).has_value(), "Empty binary value and NULL expected");
    anch::ut::assertTrue(res.get<bool>(7) == true, "Unexpected boolean");
    anch::ut::assertThat(res.get<anch::date::DateTime>(8) == instant, "Unexpected point in time {}", res.get<std::string>(8).value_or("NULL"));
    anch::ut::assertTrue(res.get<anch::date::Date>(9) == anch::date::Date(2026, 11, 30), "Unexpected date");
    anch::ut::assertThat(res.get<anch::date::Time>(10) == time, "Unexpected time {}", res.get<std::string>(10).value_or("NULL"));
    anch::ut::assertThat(res.get<std::string>(11) == "-3.00" && res.get<double>(11) == -3., "Unexpected decimal {}", res.get<std::string>(11).value_or("NULL"));
    anch::ut::assertThat(res.get<int64_t>(12) == 789123, "Points in time should be sent in UTC: {} µs", res.get<std::string>(12).value_or("NULL"));
    expectSqlError([&res]() { res.get<int32_t>(3); });
    expectSqlError([&res]() { res.get<int64_t>(2); });
  }, anch::sql::Parameters().add("i", int16_t(-3)).add("big", std::numeric_limits<uint64_t>::max()).add("d", 1.5).add("s", "x")
		     .add("x", bytes).add("e", anch::sql::Bytes()).addNull("n").add("b", true).add("t", instant)
		     .add("day", anch::date::Date(2026, 11, 30)).add("time", time));
  // Binary columns and points in time: same values with prepared statements and text protocol
  dbCon->update("CREATE TEMPORARY TABLE T_Native (id INTEGER PRIMARY KEY, data BLOB, moment DATETIME(6), born DATE)");
  dbCon->update("INSERT INTO T_Native (id, data, moment, born) VALUES (:id, :data, :moment, :born)",
		{{"id", 1}, {"data", bytes}, {"moment", instant}, {"born", anch::date::Date(1993, 1, 1)}});
  for(const std::string& query : {std::string("SELECT data, moment, born FROM T_Native WHERE id = :id"), std::string("SELECT data, moment, born FROM T_Native WHERE id = 1")}) {
    std::optional<anch::sql::Bytes> data;
    std::optional<anch::date::DateTime> moment;
    std::optional<anch::date::Date> born;
    auto read = [&data, &moment, &born](anch::sql::ResultSet& res) {
      data = res.get<anch::sql::Bytes>(0);
      moment = res.get<anch::date::DateTime>(1);
      born = res.get<anch::date::Date>(2);
    };
    if(query.ends_with(":id")) {
      dbCon->queryMapRow(query, read, {{"id", 1}});
    } else {
      dbCon->queryMapRow(query, read);
    }
    anch::ut::assertThat(data == bytes && moment == instant && born == anch::date::Date(1993, 1, 1), "Unexpected values of '{}'", query);
  }
  dbCon->update("DROP TEMPORARY TABLE T_Native");
}

/*!
 * Values which are not read in the buffers of the columns, or which can not be anch-date values: same values with
 * prepared statements and text protocol
 */
void
testLongAndOutOfRange() {
  const std::string query = "SELECT REPEAT('x', 10000) AS c0, CAST(REPEAT('y', 10000) AS BINARY) AS c1, CAST('-30:00:00' AS TIME) AS c2, "
    "CAST('100:00:00.5' AS TIME(6)) AS c3, CAST('2300-01-02 03:04:05' AS DATETIME) AS c4, CAST('2300-01-02 03:04:05.25' AS DATETIME(6)) AS c5, "
    "CAST('9999-12-31' AS DATE) AS c6";
  auto check = [](anch::sql::ResultSet& res) {
    anch::ut::assertTrue(res.get<std::string>(0) == std::string(10000, 'x'), "Unexpected long text");
    anch::ut::assertTrue(res.get<anch::sql::Bytes>(1) == anch::sql::Bytes(10000, std::byte{'y'}), "Unexpected long binary value");
    const std::vector<std::string> texts{"-30:00:00", "100:00:00.500000", "2300-01-02 03:04:05", "2300-01-02 03:04:05.250000"};
    for(std::size_t i = 0 ; i < texts.size() ; ++i) {
      anch::ut::assertThat(res.get<std::string>(i + 2) == texts[i], "Unexpected text '{}' instead of '{}'",
			   res.get<std::string>(i + 2).value_or("NULL"), texts[i]);
    }
    for(std::size_t i : {2u, 3u}) { // durations which are not times of day
      expectSqlError([&res, i]() { res.get<anch::date::Time>(i); });
    }
    for(std::size_t i : {4u, 5u}) { // out of DateTime range
      expectSqlError([&res, i]() { res.get<anch::date::DateTime>(i); });
    }
    anch::ut::assertTrue(res.get<anch::date::Date>(6) == anch::date::Date(9999, 12, 31), "Unexpected date");
  };
  dbCon->queryMapRow(query, check);
  dbCon->queryMapRow(query + " FROM DUAL WHERE :p = 1", check, {{"p", 1}});
  // Single precision column
  dbCon->update("CREATE TEMPORARY TABLE T_Float (id INTEGER PRIMARY KEY, number FLOAT, large DOUBLE)");
  dbCon->update("INSERT INTO T_Float (id, number, large) VALUES (:id, :number, :large)", {{"id", 1}, {"number", 0.1f}, {"large", 1e300}});
  auto checkFloat = [](anch::sql::ResultSet& res) {
    anch::ut::assertThat(res.get<float>(0) == 0.1f, "Unexpected float {}", res.get<std::string>(0).value_or("NULL"));
    expectSqlError([&res]() { res.get<float>(1); });
  };
  dbCon->queryMapRow("SELECT number, large FROM T_Float", checkFloat);
  dbCon->queryMapRow("SELECT number, large FROM T_Float WHERE id = :id", checkFloat, {{"id", 1}});
  dbCon->update("DROP TEMPORARY TABLE T_Float");
}

void
testRows() {
  testStmtRows(*dbCon);
  testStmtRowCount(*dbCon, false);
}

void
testOffsetTimes() {
  testStmtOffsetTimes(*dbCon);
}

void
testSqlError() {
  testSqlErrorKeepsConnection(*dbCon);
}

void
testFatal() {
  MySQLConnection conn({
      .driver = "",
      .database = "anch_test",
      .hostname = "localhost",
      .port = 3306,
      .user = "anch",
      .password = "anch",
      .application = "mysql"
    });
  testFatalError(conn, [](Connection& c) {
    std::string id;
    c.queryMapRow("SELECT CONNECTION_ID()", [&id](ResultSet& res) { id = res.get<std::string>(0).value_or(""); });
    c.update("KILL " + id);
  });
}

void
testCache() {
  testStatementCache(*dbCon, false);
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH MySQL unit tests")
    .description("Test AnCH MySQL library")
    .initialize(beforeAll)
    .uninitialize(afterAll)
    .beforeTest(resetData)
    .add("01-query-manual-handling", testQueryManualHandling)
    .add("02-query-row-result-handling", testQueryRowResultHandling)
    .add("03-query-result-set-handling", testQueryResultSetHandling)
    .add("04-insert", testInsert)
    .add("05-update", testUpdate)
    .add("06-delete", testDelete)
    .add("07-query-stmt-row-result-handling", testQueryStmtRowHandling)
    .add("08-insert-stmt", testStmtInsert)
    .add("09-update-stmt", testStmtUpdate)
    .add("10-transactions", testTransaction)
    .add("11-stmt-operators", testOperators)
    .add("12-stmt-null", testNull)
    .add("13-sql-error", testSqlError)
    .add("14-fatal-error", testFatal)
    .add("15-statement-cache", testCache)
    .add("16-stmt-named", testNamed)
    .add("17-builder-query", testBuilder)
    .add("18-stmt-fields", testFields)
    .add("18-stmt-batches", testBatches)
    .add("18-stmt-pipeline", testQueriesPipeline)
    .add("19-stmt-lists", testLists)
    .add("20-stmt-dates", testDates)
    .add("21-stmt-uuids", testUuids)
    .add("22-stmt-time-points", testTimePoints)
    .add("23-stmt-result-types", testResultTypes)
    .add("23-stmt-native-types", testNativeTypes)
    .add("24-stmt-rows", testRows)
    .add("25-stmt-offset-times", testOffsetTimes)
    .add("26-stmt-long-and-out-of-range", testLongAndOutOfRange)
    ;
}
