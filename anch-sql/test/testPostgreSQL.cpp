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
#include "sql/postgresqlConnection.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <functional>
#include <list>
#include <numeric>
#include <vector>

#include "ut/assert.hpp"
#include "commonTests.hpp"
#include "ut/unit.hpp"

using anch::sql::Connection;
using anch::sql::Parameters;
using anch::sql::PostgreSQLConnection;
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


PostgreSQLConnection* dbCon = NULL;

void
beforeAll() {
  std::cout << "Enter in PostgreSQL unit tests" << std::endl << std::endl;
  dbCon = new PostgreSQLConnection({
      .driver = "",
      .database = "anch_test",
      .hostname = "localhost",
      .port = 5432,
      .user = "anch",
      .password = "anch",
      .application = "postgresql"
    });
}

void
afterAll() {
  std::cout << "Exit PostgreSQL unit tests" << std::endl;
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
  testStmtNamed(*dbCon, "SELECT COUNT(*) FROM T_Test WHERE id = $1");
  // Casts and jsonb '?' operator are not parameters
  int64_t count = countRows(*dbCon, "SELECT COUNT(*) FROM T_Test WHERE id = :id::integer AND '{\"a\": 1}'::jsonb ? 'a'"
			    " AND (ARRAY[1, 2, 3])[1:2] = ARRAY[1, 2]", {{"id", 1}});
  anch::ut::assertThat(count == 1, "Found {} rows instead of 1", count);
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
  testStmtDates(*dbCon);
}

void
testUuids() {
  testStmtUuids(*dbCon, "CAST(:u AS uuid)");
}

void
testTimePoints() {
  testStmtTimePoints(*dbCon, "CAST(:t AS timestamp(6))", true);
}

void
testResultTypes() {
  testStmtResultTypes(*dbCon, "DOUBLE PRECISION", "CAST(:b AS boolean)");
}

void
testNativeTypes() {
  using namespace std::chrono;
  const anch::sql::Bytes bytes{std::byte{0}, std::byte{255}, std::byte{0}};
  const sys_time<microseconds> point = sys_days(year(2026) / November / 30) + hours(12) + minutes(34) + seconds(56) + microseconds(789123);
  const anch::date::DateTime instant(point);
  const anch::date::Time time(13, 45, 30, 123456000);
  const anch::date::OffsetTime offsetTime(time, minutes(330));
  // Binary format: parameters encoded for the inferred types (a name used several times is one parameter: its type is
  // inferred from its first use), every column decoded ; timestamp columns are UTC
  dbCon->queryMapRow("SELECT CAST(:i AS int2) AS c0, CAST(:big AS int8) AS c1, CAST(:d AS float8) AS c2, CAST(:f AS float4) AS c3, CAST(:s AS text) AS c4, "
		     "CAST(:x AS bytea) AS c5, CAST(:e AS bytea) AS c6, CAST(:n AS int4) AS c7, CAST(:b AS boolean) AS c8, CAST(:t AS timestamptz) AS c9, "
		     "CAST(:wall AS timestamp) AS c10, CAST(:day AS date) AS c11, CAST(:time AS time) AS c12, CAST(:tz AS timetz) AS c13, "
		     "CAST(EXTRACT(EPOCH FROM CAST(:t AS timestamptz)) * 1000000 AS int8) AS c14", [&](anch::sql::ResultSet& res) {
    anch::ut::assertTrue(res.get<int16_t>(0) == -3 && res.get<int64_t>(1) == std::numeric_limits<int64_t>::min(), "Unexpected integers");
    anch::ut::assertTrue(res.get<double>(2) == 1.5 && res.get<float>(3) == 0.25f && res.get<std::string>(4) == "x", "Unexpected numbers or text");
    anch::ut::assertTrue(res.get<anch::sql::Bytes>(5) == bytes, "Unexpected bytea");
    std::optional<anch::sql::Bytes> empty = res.get<anch::sql::Bytes>(6);
    anch::ut::assertTrue(empty.has_value() && empty->empty() && !res.get<int32_t>(7).has_value(), "Empty bytea and NULL expected");
    anch::ut::assertTrue(res.get<bool>(8) == true, "Unexpected boolean");
    anch::ut::assertThat(res.get<anch::date::DateTime>(9) == instant && res.get<anch::date::DateTime>(10) == instant, "Unexpected points in time {} {}",
			 res.get<std::string>(9).value_or("NULL"), res.get<std::string>(10).value_or("NULL"));
    anch::ut::assertTrue(res.get<anch::date::Date>(11) == anch::date::Date(2026, 11, 30), "Unexpected date");
    anch::ut::assertTrue(res.get<anch::date::Time>(12) == time && res.get<anch::date::OffsetTime>(13) == offsetTime, "Unexpected times");
    anch::ut::assertThat(res.get<int64_t>(14) == point.time_since_epoch().count(), "Points in time should be sent in UTC: {}",
			 res.get<int64_t>(14).value_or(0));
    expectSqlError([&res]() { res.get<int32_t>(4); });
    expectSqlError([&res]() { res.get<int64_t>(2); });
  }, anch::sql::Parameters().add("i", int16_t(-3)).add("big", std::numeric_limits<int64_t>::min()).add("d", 1.5).add("f", 0.25).add("s", "x")
		     .add("x", bytes).add("e", anch::sql::Bytes()).addNull("n").add("b", true).add("t", instant)
		     .add("wall", instant).add("day", anch::date::Date(2026, 11, 30)).add("time", time).add("tz", offsetTime));
  // Integers out of the range of the inferred type are sent as text: the server refuses them
  try {
    dbCon->queryMapRow("SELECT CAST(:i AS int2)", [](anch::sql::ResultSet&) {}, {{"i", 70000}});
    anch::ut::assertTrue(false, "int2 out of range should be refused");
  } catch(const anch::sql::SqlException& e) {
    anch::ut::assertTrue(e.isOK(), "Out of range value should not invalidate connection");
  }
  // Text format (numeric column, query without parameter): same values
  dbCon->queryMapRow("SELECT CAST(:t AS timestamptz) AS c0, CAST(:wall AS timestamp) AS c1, CAST(:x AS bytea) AS c2, CAST(1.5 AS numeric) AS c3",
		     [&](anch::sql::ResultSet& res) {
		       anch::ut::assertTrue(res.get<anch::date::DateTime>(0) == instant && res.get<anch::date::DateTime>(1) == instant,
					    "Unexpected points in time in text format");
		       anch::ut::assertTrue(res.get<anch::sql::Bytes>(2) == bytes && res.get<std::string>(3) == "1.5" && res.get<double>(3) == 1.5,
					    "Unexpected bytea or numeric in text format");
		     }, {{"t", instant}, {"wall", instant}, {"x", bytes}});
  dbCon->queryMapRow("SELECT TIMESTAMPTZ '2026-11-30 12:34:56.789123Z' AS c0, TIMESTAMP '2026-11-30 12:34:56.789123' AS c1, '\\x00ff00'::bytea AS c2",
		     [&](anch::sql::ResultSet& res) {
		       anch::ut::assertTrue(res.get<anch::date::DateTime>(0) == instant && res.get<anch::date::DateTime>(1) == instant,
					    "Unexpected points in time of query without parameter");
		       anch::ut::assertTrue(res.get<anch::sql::Bytes>(2) == bytes, "Unexpected bytea of query without parameter");
		     });
#ifdef ANCH_UUID
  const anch::UUID uuid("1b4e28ba-2fa1-11d2-883f-0016d3cca427");
  std::optional<anch::UUID> read;
  dbCon->queryMapRow("SELECT CAST(:u AS uuid)", [&read](anch::sql::ResultSet& res) { read = res.get<anch::UUID>(0); }, {{"u", uuid}});
  anch::ut::assertTrue(read == uuid, "Unexpected binary UUID");
#endif
}

/*!
 * Values out of the ranges of the C++ types: never read nor written as other values
 */
void
testOutOfRange() {
  using anch::date::Date;
  using anch::date::DateTime;
  // Dates and points in time which can not be anch-date values are texts, as written by the server, in binary format
  // (query with a parameter) and in text format
  const std::vector<std::pair<std::string, std::string>> values{
    {"DATE", "infinity"}, {"DATE", "-infinity"}, {"DATE", "10000-01-01"}, {"DATE", "67562-02-28"}, {"DATE", "5874897-12-31"},
    {"DATE", "0044-03-15 BC"}, {"DATE", "4713-01-01 BC"},
    {"TIMESTAMP", "infinity"}, {"TIMESTAMP", "-infinity"}, {"TIMESTAMP", "1677-01-01 23:59:59.999999"}, {"TIMESTAMP", "2262-04-12 00:00:00"},
    {"TIMESTAMP", "2300-02-28 12:34:56.5"}, {"TIMESTAMP", "67562-11-30 12:34:56"}, {"TIMESTAMP", "294276-12-31 23:59:59.999999"},
    {"TIMESTAMP", "0001-01-01 00:00:00"}, {"TIMESTAMP", "0044-03-15 01:02:03.04 BC"}, {"TIMESTAMP", "4713-01-01 00:00:00 BC"}};
  for(const auto& [type, value] : values) {
    const std::string query = "SELECT " + type + " '" + value + "'";
    auto check = [&type, &value](ResultSet& res) {
      anch::ut::assertThat(res.get<std::string>(0) == value, "Unexpected text '{}' instead of '{}'", res.get<std::string>(0).value_or("NULL"), value);
      if(type == "DATE") {
	expectSqlError([&res]() { res.get<Date>(0); });
      } else {
	expectSqlError([&res]() { res.get<DateTime>(0); });
      }
    };
    dbCon->queryMapRow(query, check);
    dbCon->queryMapRow(query + " WHERE :p = 1", check, {{"p", 1}});
  }
  // Bounds of the ranges
  dbCon->queryMapRow("SELECT DATE '9999-12-31', DATE '0001-01-01', TIMESTAMP '1678-01-01 00:00:00', TIMESTAMP '2261-12-31 23:59:59.999999' WHERE :p = 1",
		     [](ResultSet& res) {
    using namespace std::chrono;
    anch::ut::assertTrue(res.get<Date>(0) == Date(9999, 12, 31) && res.get<Date>(1) == Date(1, 1, 1), "Unexpected dates");
    anch::ut::assertTrue(res.get<sys_time<microseconds>>(2) == sys_days(year(1678) / January / 1), "Unexpected first point in time");
    anch::ut::assertTrue(res.get<sys_time<microseconds>>(3) == sys_days(year(2262) / January / 1) - microseconds(1), "Unexpected last point in time");
  }, {{"p", 1}});
  // Number too large for float4: refused by the server instead of being written as infinity
  for(double value : {1e300, -1e300}) {
    expectSqlError([value]() { dbCon->queryMapRow("SELECT CAST(:d AS float4)", [](ResultSet&) {}, {{"d", value}}); });
  }
  dbCon->queryMapRow("SELECT CAST(:max AS float4), CAST(:infinity AS float4), CAST(:large AS float8)", [](ResultSet& res) {
    anch::ut::assertTrue(res.get<float>(0) == std::numeric_limits<float>::max() && res.get<float>(1) == HUGE_VALF, "Unexpected float4 values");
    expectSqlError([&res]() { res.get<float>(2); });
  }, {{"max", std::numeric_limits<float>::max()}, {"infinity", HUGE_VAL}, {"large", 1e300}});
}

void
testRows() {
  testStmtRows(*dbCon);
  testStmtRowCount(*dbCon, true);
}

/*!
 * Transactions which begin with a statement (START TRANSACTION sent with a prepared statement, in a pipeline)
 */
void
testPipeline() {
  const std::string insert = "INSERT INTO T_Test (first_name,last_name,birth_date) VALUES (:first,'Pipeline','2016-03-22')";
  const std::string count = "SELECT COUNT(*) FROM T_Test WHERE last_name = 'Pipeline'";
  const std::string select = "SELECT id FROM T_Test WHERE id <= :id ORDER BY id";
  // Query not read until its end: its result set ends the pipeline
  dbCon->begin();
  ResultSet* res = dbCon->query(select, {{"id", 4}});
  anch::ut::assertTrue(res->next(), "First row expected");
  delete res;
  dbCon->update(insert, {{"first", "Partial"}});
  dbCon->rollback();
  int64_t rows = countRows(*dbCon, count);
  anch::ut::assertThat(rows == 0, "Rolled back transaction should leave no row: {} rows", rows);
  // Query read until its end: the connection can be used while its result set is alive, which does not read the
  // results of the next query
  dbCon->begin();
  ResultSet* first = dbCon->query(select, {{"id", 4}});
  int firstRows = 0;
  while(first->next()) {
    ++firstRows;
  }
  ResultSet* second = dbCon->query("SELECT id FROM T_Test WHERE id <= :id", {{"id", 2}});
  delete first;
  int secondRows = 0;
  while(second->next()) {
    ++secondRows;
  }
  delete second;
  dbCon->commit();
  anch::ut::assertThat(firstRows == 4 && secondRows == 2, "Unexpected rows: {} and {}", firstRows, secondRows);
  // Statement while a result set is not read until its end: refused (it would be queued in the pipeline)
  dbCon->update(insert, {{"first", "Cached"}}); // prepared before
  dbCon->begin();
  res = dbCon->query(select, {{"id", 4}});
  anch::ut::assertTrue(res->next(), "First row expected");
  bool refused = false;
  try {
    dbCon->update(insert, {{"first", "Nested"}});
  } catch(const SqlException& e) {
    refused = e.isOK();
  }
  delete res;
  dbCon->rollback();
  rows = countRows(*dbCon, count);
  anch::ut::assertThat(refused && rows == 1 && dbCon->isValid(), "Statement during a pipeline should be refused: {} rows", rows);
  // Transaction which begins with a statement in error (no birth date): rolled back, connection still valid
  dbCon->begin();
  bool failed = false;
  try {
    dbCon->update("INSERT INTO T_Test (first_name,last_name) VALUES (:first,'Pipeline')", {{"first", "Error"}});
  } catch(const SqlException& e) {
    failed = e.isOK();
  }
  dbCon->rollback();
  dbCon->update(insert, {{"first", "After"}});
  rows = countRows(*dbCon, count);
  anch::ut::assertThat(failed && rows == 2 && dbCon->isValid(), "Statement in error should be rolled back: {} rows", rows);
  // Transaction which begins with a statement without parameters: START TRANSACTION sent alone
  dbCon->begin();
  dbCon->update("INSERT INTO T_Test (first_name,last_name,birth_date) VALUES ('Plain','Pipeline','2016-03-22')");
  dbCon->rollback();
  rows = countRows(*dbCon, count);
  anch::ut::assertThat(rows == 2, "Rolled back transaction should leave 2 rows: {} rows", rows);
}

/*!
 * Queries executed in one pipeline: large results, result set which is not read, invalidated statement, error when
 * the transaction is committed, lost connection
 */
void
testPipelineQueries() {
  using anch::sql::execute;
  using anch::sql::list;
  using anch::sql::one;
  // Large parameters and results: the server sends them while the queries are being sent
  const std::string text(4000000, 'x');
  const auto [first, numbers, second] = dbCon->pipeline(one<std::string>("SELECT :t::text", {{"t", text}}),
							list<int32_t>("SELECT generate_series(1,200000)"),
							one<std::string>("SELECT :t::text || 'y'", {{"t", text}}));
  anch::ut::assertThat(first == text && numbers.size() == 200000 && numbers.back() == 200000 && second == text + 'y',
		       "Large results: {} rows", numbers.size());
  // Result set which has not been read until its end
  ResultSet* res = dbCon->query("SELECT id FROM T_Test WHERE id > :id", {{"id", 0}});
  res->next();
  dbCon->begin();
  ResultSet* begun = NULL;
  try {
    delete res;
    begun = dbCon->query("SELECT id FROM T_Test WHERE id > :id", {{"id", 0}}); // pipeline with START TRANSACTION
    begun->next();
    dbCon->pipeline(one<int32_t>("SELECT 1"));
    delete begun;
    anch::ut::fail("Connection should be busy");
  } catch(const SqlException& e) {
    delete begun;
    anch::ut::assertThat(std::string(e.what()).find("already in progress") != std::string::npos && dbCon->isValid(), "Error: {}", e.what());
  }
  dbCon->rollback();
  // Error of the COMMIT (deferred constraint): nothing is kept
  PostgreSQLConnection conn({
      .driver = "",
      .database = "anch_test",
      .hostname = "localhost",
      .port = 5432,
      .user = "anch",
      .password = "anch",
      .application = "postgresql-pipeline"
    });
  conn.update("CREATE TEMPORARY TABLE T_Deferred (a INTEGER UNIQUE DEFERRABLE INITIALLY DEFERRED)");
  const std::string insert = "INSERT INTO T_Deferred (a) VALUES (:a)";
  const auto fails = [](std::function<void()> func, bool fatal, const std::string& msg) {
    try {
      func();
    } catch(const SqlException& e) {
      anch::ut::assertThat(e.isOK() != fatal, "{}: {}", msg, e.what());
      return;
    }
    anch::ut::fail(msg);
  };
  fails([&conn, &insert]() { conn.pipeline(execute(insert, {{"a", 1}}), execute(insert, {{"a", 1}})); }, false, "Duplicate value");
  fails([&conn, &insert]() {
    conn.pipeline(execute(insert, {{"a", 1}}), execute(insert, {{"a", 1}}), one<int32_t>("SELECT 1"));
  }, false, "Duplicate value, then a row");
  anch::ut::assertThat(countRows(conn, "SELECT COUNT(*) FROM T_Deferred") == 0, "Nothing should be kept");
  const auto [one1, one2] = conn.pipeline(execute(insert, {{"a", 1}}), execute(insert, {{"a", 2}}));
  anch::ut::assertThat(one1 == 1 && one2 == 1 && countRows(conn, "SELECT COUNT(*) FROM T_Deferred") == 2, "2 rows expected");
  // Statement invalidated by a schema change: prepared again after one error
  const std::string select = "SELECT * FROM T_Deferred WHERE a = :a";
  const auto read = [&conn, &select]() {
    return conn.pipeline(one<int32_t>("SELECT 1"), one<int32_t>(select, {{"a", 1}}), one<int32_t>("SELECT 2"));
  };
  anch::ut::assertThat(std::get<1>(read()) == 1, "Row expected");
  conn.update("ALTER TABLE T_Deferred ALTER COLUMN a TYPE BIGINT");
  fails([&read]() { read(); }, false, "Invalidated statement");
  anch::ut::assertThat(std::get<1>(read()) == 1 && conn.isValid(), "Statement should be prepared again");
  // Lost connection
  fails([&conn, &insert]() {
    conn.pipeline(execute(insert, {{"a", 3}}), execute("SELECT pg_terminate_backend(pg_backend_pid())"), one<int32_t>("SELECT 1"));
  }, true, "Lost connection");
  anch::ut::assertFalse(conn.isValid(), "Connection should be invalid");
}

/*!
 * Batches sent in pipelines: large batch, value which changes the query
 */
void
testPipelineBatch() {
  // Large batch: results are not read while the values are sent (libpq reads them when sending would block)
  std::vector<int> values(20000);
  std::iota(values.begin(), values.end(), 0);
  const std::string prefix(200, 'n');
  uint64_t nbRows = dbCon->batchUpdate<int>("INSERT INTO T_Test (first_name,last_name,birth_date) VALUES (:first,'Large','2016-03-22') RETURNING first_name",
					    [&prefix](Parameters& params, const int& value) {
					      params.add("first", prefix + std::to_string(value));
					    }, values);
  int64_t rows = countRows(*dbCon, "SELECT COUNT(*) FROM T_Test WHERE last_name = 'Large'");
  anch::ut::assertThat(nbRows == 20000 && rows == 20000, "Large batch should insert 20000 rows: {} inserted, {} rows", nbRows, rows);
  // A value which changes the query (list, then single value): an other pipeline, in the transaction of the batch
  nbRows = dbCon->batchUpdate<int>("UPDATE T_Test SET email = :email WHERE first_name IN (:names)", [&prefix](Parameters& params, const int& value) {
    params.add("email", "pipeline@anch.org");
    if(value == 0) {
      params.add("names", std::vector<std::string>{prefix + "0", prefix + "1"});
    } else {
      params.add("names", prefix + std::to_string(value));
    }
  }, std::vector<int>{0, 2, 3});
  rows = countRows(*dbCon, "SELECT COUNT(*) FROM T_Test WHERE email = 'pipeline@anch.org'");
  anch::ut::assertThat(nbRows == 4 && rows == 4, "Batch should update 4 rows: {} updated, {} rows", nbRows, rows);
  anch::ut::assertTrue(dbCon->isValid(), "Connection should still be valid");
}

void
testStrings() {
  // Binary format: texts copied, UUID written from its 16 bytes, other types converted
  dbCon->queryMapRow("SELECT CAST(:s AS text) AS c0, CAST(:s AS varchar(16)) AS c1, CAST(:s AS char(8)) AS c2, CAST(:s AS name) AS c3, "
		     "CAST(:j AS json) AS c4, CAST(:u AS uuid) AS c5, CAST(:n AS text) AS c6, CAST(:i AS int4) AS c7, CAST(:d AS date) AS c8",
		     [](anch::sql::ResultSet& res) {
    anch::ut::assertTrue(res.get<std::string>(0) == "é\"x" && res.get<std::string>(1) == "é\"x" && res.get<std::string>(3) == "é\"x",
			 "Unexpected texts");
    anch::ut::assertThat(res.get<std::string>(2) == "é\"x     ", "Unexpected bpchar '{}'", res.get<std::string>(2).value_or("NULL"));
    anch::ut::assertTrue(res.get<std::string>(4) == "{\"a\": [1]}", "Unexpected json");
    anch::ut::assertThat(res.get<std::string>(5) == "1b4e28ba-2fa1-11d2-883f-0016d3cca427", "Unexpected binary UUID text {}",
			 res.get<std::string>(5).value_or("NULL"));
    std::string out = "previous value, longer than the next ones";
    anch::ut::assertTrue(res.get<std::string>(6, out) && out == "previous value, longer than the next ones" && !res.get<std::string>(6).has_value(),
			 "NULL text should not change output");
    anch::ut::assertTrue(!res.get<std::string>(1, out) && out == "é\"x", "Output should be replaced by the text");
    anch::ut::assertTrue(!res.get<std::string>(5, out) && out == "1b4e28ba-2fa1-11d2-883f-0016d3cca427", "Output should be replaced by the UUID");
    anch::ut::assertThat(res.get<std::string>(7) == "42" && res.get<std::string>(8) == "2026-11-30", "Unexpected converted values {} {}",
			 res.get<std::string>(7).value_or("NULL"), res.get<std::string>(8).value_or("NULL"));
  }, anch::sql::Parameters().add("s", "é\"x").add("j", "{\"a\": [1]}").add("u", "1B4E28BA-2FA1-11D2-883F-0016D3CCA427").addNull("n")
     .add("i", 42).add("d", anch::date::Date(2026, 11, 30)));
  // Text format (query without parameter): same texts
  dbCon->queryMapRow("SELECT CAST('é\"x' AS varchar(16)) AS c0, CAST('é\"x' AS char(8)) AS c1, "
		     "CAST('1B4E28BA-2FA1-11D2-883F-0016D3CCA427' AS uuid) AS c2, CAST(NULL AS text) AS c3, CAST(42 AS int4) AS c4",
		     [](anch::sql::ResultSet& res) {
    anch::ut::assertTrue(res.get<std::string>(0) == "é\"x" && res.get<std::string>(1) == "é\"x     ", "Unexpected texts in text format");
    anch::ut::assertThat(res.get<std::string>(2) == "1b4e28ba-2fa1-11d2-883f-0016d3cca427", "Unexpected UUID text in text format {}",
			 res.get<std::string>(2).value_or("NULL"));
    anch::ut::assertTrue(!res.get<std::string>(3).has_value() && res.get<std::string>(4) == "42", "Unexpected NULL or integer in text format");
  });
}

void
testOffsetTimes() {
  testStmtOffsetTimes(*dbCon, "CAST(:t AS time with time zone)");
}

void
testSqlError() {
  testSqlErrorKeepsConnection(*dbCon);
}

void
testFatal() {
  PostgreSQLConnection conn({
      .driver = "",
      .database = "anch_test",
      .hostname = "localhost",
      .port = 5432,
      .user = "anch",
      .password = "anch",
      .application = "postgresql-fatal"
    });
  testFatalError(conn, [](Connection& c) {
    c.queryMapRow("SELECT pg_terminate_backend(pg_backend_pid())", [](ResultSet&) {});
  });
}

void
testCache() {
  testStatementCache(*dbCon, false);
}

/*!
 * Number of statements prepared by the session on the server side
 */
int64_t
serverStatements(Connection& conn) {
  int64_t count = -1;
  conn.queryMapRow("SELECT COUNT(*) FROM pg_prepared_statements", [&count](ResultSet& res) {
    count = res.get<int64_t>(0).value_or(-1);
  });
  return count;
}

void
testCacheDeallocate() {
  PostgreSQLConnection conn({
      .driver = "",
      .database = "anch_test",
      .hostname = "localhost",
      .port = 5432,
      .user = "anch",
      .password = "anch",
      .application = "postgresql-cache",
      .statementCacheSize = 2
    });
  for(int i = 1 ; i <= 5 ; ++i) {
    countRows(conn, "SELECT COUNT(*) FROM T_Test WHERE id <= :id AND " + std::to_string(i) + " = " + std::to_string(i), {{"id", i}});
  }
  int64_t count = serverStatements(conn);
  anch::ut::assertThat(count == 2, "Evicted statements should be deallocated on the server: {} prepared statements instead of 2", count);
  // Eviction in an aborted transaction +
  conn.begin();
  try {
    conn.update("INSERT INTO T_Unknown (a) VALUES (1)");
  } catch(const anch::sql::SqlException&) {
    // Expected: transaction is aborted
  }
  conn.setStatementCacheSize(1);
  conn.rollback();
  count = serverStatements(conn);
  anch::ut::assertThat(count == 1, "Statement evicted in an aborted transaction should be deallocated: {} prepared statements instead of 1", count);
  anch::ut::assertTrue(conn.isValid(), "Connection should still be valid");
  // Eviction in an aborted transaction -
}

void
testStatementInvalidated() {
  PostgreSQLConnection conn({
      .driver = "",
      .database = "anch_test",
      .hostname = "localhost",
      .port = 5432,
      .user = "anch",
      .password = "anch",
      .application = "postgresql-invalidated"
    });
  conn.update("DROP TABLE IF EXISTS T_Invalidated");
  conn.update("CREATE TABLE T_Invalidated (a INTEGER)");
  conn.update("INSERT INTO T_Invalidated (a) VALUES (1)");
  // Number of columns of the first row of 'SELECT *' (prepared statement)
  auto columns = [&conn]() {
    std::size_t nb = 0;
    conn.queryMapRow("SELECT * FROM T_Invalidated WHERE a = :a", [&nb](ResultSet& row) {
      nb = row.get<int32_t>(1).has_value() ? 2 : 1;
    }, {{"a", 1}});
    return nb;
  };
  auto failsOnce = [&conn, &columns](const std::string& sqlstate) {
    try {
      columns();
      anch::ut::fail("Invalidated statement should fail once (SQLSTATE " + sqlstate + ")");
    } catch(const SqlException& e) {
      std::cout << "Expected error: " << e.what() << std::endl;
      anch::ut::assertThat(conn.isValid(), "Connection should still be valid");
    }
  };
  try {
    std::size_t nb = 0;
    conn.queryMapRow("SELECT * FROM T_Invalidated WHERE a = :a", [&nb](ResultSet&) { ++nb; }, {{"a", 1}});
    anch::ut::assertThat(nb == 1, "{} rows instead of 1", nb);
    // Result type changed by a schema change: 'cached plan must not change result type' (0A000) +
    conn.update("ALTER TABLE T_Invalidated ADD COLUMN b INTEGER DEFAULT 2");
    failsOnce("0A000");
    nb = columns();
    anch::ut::assertThat(nb == 2, "Statement should be prepared again with the new column: {} columns", nb);
    // Result type changed by a schema change: 'cached plan must not change result type' (0A000) -
    // Statements deallocated by the server (26000) +
    conn.update("DISCARD ALL");
    failsOnce("26000");
    nb = columns();
    anch::ut::assertThat(nb == 2, "Statement should be prepared again after DISCARD ALL: {} columns", nb);
    // Statements deallocated by the server (26000) -
  } catch(...) {
    conn.update("DROP TABLE IF EXISTS T_Invalidated");
    throw;
  }
  conn.update("DROP TABLE IF EXISTS T_Invalidated");
}

void
testConnectionParameters() {
  // Application name with URI reserved characters is given as it is
  const std::string application = "my app & co=1 %41 @/#?";
  PostgreSQLConnection conn({
      .driver = "",
      .database = "anch_test",
      .hostname = "localhost",
      .port = 5432,
      .user = "anch",
      .password = "anch",
      .application = application
    });
  std::string found;
  conn.queryMapRow("SELECT current_setting('application_name')", [&found](ResultSet& res) {
    found = res.get<std::string>(0).value_or("");
  });
  anch::ut::assertThat(found == application, "Application name is '{}' instead of '{}'", found, application);
  // Password with URI reserved characters: it reaches the server (accepted without password check, refused as a
  // wrong password otherwise) instead of changing host, port or database
  try {
    PostgreSQLConnection wrong({
	.driver = "",
	.database = "anch_test",
	.hostname = "localhost",
	.port = 5432,
	.user = "anch",
	.password = "p@ss/w%rd#?&host=nowhere",
	.application = "postgresql-password"
      });
    std::string database;
    wrong.queryMapRow("SELECT current_database()", [&database](ResultSet& res) {
      database = res.get<std::string>(0).value_or("");
    });
    anch::ut::assertThat(database == "anch_test", "Connected to database '{}' instead of 'anch_test'", database);
  } catch(const SqlException& e) {
    const std::string message = e.what();
    anch::ut::assertThat(message.find("password authentication failed") != std::string::npos,
			 "Password should be refused by the server, found: {}", message);
  }
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH PostgreSQL unit tests")
    .description("Test AnCH PostgreSQL library")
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
    .add("16-statement-cache-deallocate", testCacheDeallocate)
    .add("17-connection-parameters", testConnectionParameters)
    .add("18-statement-invalidated", testStatementInvalidated)
    .add("19-stmt-named", testNamed)
    .add("20-builder-query", testBuilder)
    .add("21-stmt-fields", testFields)
    .add("21-stmt-batches", testBatches)
    .add("21-stmt-pipeline", testQueriesPipeline)
    .add("22-stmt-lists", testLists)
    .add("23-stmt-dates", testDates)
    .add("24-stmt-uuids", testUuids)
    .add("25-stmt-time-points", testTimePoints)
    .add("26-stmt-result-types", testResultTypes)
    .add("26-stmt-native-types", testNativeTypes)
    .add("27-stmt-rows", testRows)
    .add("28-stmt-offset-times", testOffsetTimes)
    .add("29-stmt-strings", testStrings)
    .add("30-pipeline", testPipeline)
    .add("31-pipeline-batch", testPipelineBatch)
    .add("31-pipeline-queries", testPipelineQueries)
    .add("32-stmt-out-of-range", testOutOfRange)
    ;
}
