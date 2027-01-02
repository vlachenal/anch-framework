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
#include "sql/sqlite3Connection.hpp"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <functional>
#include <limits>
#include <list>
#include <thread>

#include "ut/assert.hpp"
#include "commonTests.hpp"
#include "ut/unit.hpp"

using anch::sql::Connection;
using anch::sql::SQLite3Connection;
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


SQLite3Connection* dbCon;

void
beforeAll() {
  std::cout << "Enter in SQLite3 unit tests" << std::endl << std::endl;
  dbCon = new SQLite3Connection("anch.db");
}

void
afterAll() {
  std::cout << "Exit SQLite3 unit tests" << std::endl;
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
  testStmtDates(*dbCon, 1, "SELECT :t");
}

void
testUuids() {
  testStmtUuids(*dbCon);
}

void
testTimePoints() {
  testStmtTimePoints(*dbCon, ":t", true);
}

/*!
 * Points in time written by SQLite, or by other programs: UTC without offset, whatever the local time zone is
 */
void
testTimestamps() {
  using namespace std::chrono;
  using anch::date::DateTime;
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1); // local time which is not UTC (this test has its own process with CTest)
  tzset();
  const sys_seconds instant = sys_days(year(2026) / July / 14) + hours(12) + minutes(34) + seconds(56);
  const std::vector<std::pair<std::string, sys_time<microseconds>>> values{
    {"2026-07-14 12:34:56", instant},
    {"2026-07-14 12:34:56.789", instant + milliseconds(789)},
    {"2026-07-14 12:34:56.789123", instant + microseconds(789123)},
    {"2026-07-14T12:34:56", instant},
    {"2026-07-14T12:34:56.789123Z", instant + microseconds(789123)},
    {"2026-07-14 12:34:56Z", instant},
    {"2026-07-14 14:34:56+02:00", instant},
    {"2026-07-14 07:04:56.5-05:30", instant + milliseconds(500)}};
  for(const auto& [text, expected] : values) {
    dbCon->queryMapRow("SELECT :text, strftime('%s', :text)", [&text, &expected](anch::sql::ResultSet& res) {
      anch::ut::assertThat(res.get<sys_time<microseconds>>(0) == expected, "Unexpected point in time '{}' for '{}'",
			   anch::sql::toText(anch::sql::toParameter(res.get<DateTime>(0))).value_or("NULL"), text);
      anch::ut::assertThat(res.get<int64_t>(1) == floor<seconds>(expected).time_since_epoch().count(), "SQLite reads '{}' as another point in time",
			   text);
    }, {{"text", text}});
  }
  for(const char* text : {"2026-07-14", "2026-07-14 12:34", "2026-07-14 12:34:56 ", "2026-07-14 12:34:56.", "2026-07-14 12:34:56.1.2",
			  "2026-02-30 12:34:56", "2026-07-14 25:00:00", "2026-07-14-12:34:56", "12:34:56", "now", ""}) {
    dbCon->queryMapRow("SELECT :text", [](anch::sql::ResultSet& res) { expectSqlError([&res]() { res.get<DateTime>(0); }); }, {{"text", text}});
  }
  // Column filled by SQLite, query without and with parameter
  dbCon->update("CREATE TEMP TABLE T_Created (id INTEGER PRIMARY KEY, created TEXT DEFAULT CURRENT_TIMESTAMP)");
  const sys_seconds before = floor<seconds>(system_clock::now());
  dbCon->update("INSERT INTO T_Created (id) VALUES (1)");
  const sys_seconds after = floor<seconds>(system_clock::now());
  auto check = [&before, &after](anch::sql::ResultSet& res) {
    const std::optional<sys_seconds> created = res.get<sys_seconds>(0);
    anch::ut::assertThat(created >= before && created <= after, "Unexpected CURRENT_TIMESTAMP '{}'", res.get<std::string>(0).value_or("NULL"));
  };
  dbCon->queryMapRow("SELECT created FROM T_Created", check);
  dbCon->queryMapRow("SELECT created FROM T_Created WHERE id = :id", check, {{"id", 1}});
  dbCon->update("DROP TABLE T_Created");
}

void
testResultTypes() {
  testStmtResultTypes(*dbCon, "REAL", "CAST(:b AS INTEGER) <> 0");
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
testNativeTypes() {
  using namespace std::chrono;
  // Parameters are bound with their SQLite storage class
  const anch::sql::Bytes bytes{std::byte{0}, std::byte{255}, std::byte{0}};
  const anch::date::DateTime instant(sys_days(year(2026) / November / 30) + hours(12) + minutes(34) + seconds(56) + microseconds(789123));
  dbCon->queryMapRow("SELECT typeof(:i), typeof(:u), typeof(:big), typeof(:d), typeof(:s), typeof(:x), typeof(:e), typeof(:n), typeof(:b), typeof(:t)",
		     [](anch::sql::ResultSet& res) {
		       std::vector<std::string> types;
		       for(std::size_t i = 0 ; i < 10 ; ++i) {
			 types.push_back(res.get<std::string>(i).value_or("?"));
		       }
		       anch::ut::assertTrue(types == std::vector<std::string>{"integer", "integer", "text", "real", "text", "blob", "blob", "null",
									     "integer", "text"}, "Unexpected SQLite types");
		     }, anch::sql::Parameters().add("i", int16_t(-3)).add("u", uint64_t(3)).add("big", std::numeric_limits<uint64_t>::max())
		     .add("d", 1.5).add("s", "x").add("x", bytes).add("e", anch::sql::Bytes()).addNull("n").add("b", true).add("t", instant));
  // Columns are read with their storage class
  dbCon->queryMapRow("SELECT :i, :d, :s, :x, :e, :n, :t, datetime(:t), :big", [&bytes](anch::sql::ResultSet& res) {
    anch::ut::assertTrue(res.get<int64_t>(0) == -3 && res.get<std::string>(0) == "-3", "Unexpected integer");
    anch::ut::assertTrue(res.get<double>(1) == 1.5 && res.get<std::string>(1) == "1.5" && res.get<std::string>(2) == "x", "Unexpected real or text");
    anch::ut::assertTrue(res.get<anch::sql::Bytes>(3) == bytes, "Unexpected BLOB");
    std::optional<anch::sql::Bytes> empty = res.get<anch::sql::Bytes>(4);
    anch::ut::assertTrue(empty.has_value() && empty->empty() && !res.get<anch::sql::Bytes>(5).has_value() && !res.get<std::string>(5).has_value(),
			 "Empty BLOB and NULL expected");
    anch::ut::assertThat(res.get<std::string>(6) == "2026-11-30T12:34:56.789123Z", "Unexpected point in time text '{}'",
			 res.get<std::string>(6).value_or("NULL"));
    anch::ut::assertThat(res.get<std::string>(7) == "2026-11-30 12:34:56", "SQLite should understand points in time: '{}'",
			 res.get<std::string>(7).value_or("NULL"));
    anch::ut::assertTrue(res.get<uint64_t>(8) == std::numeric_limits<uint64_t>::max(), "Unexpected large unsigned integer");
    expectSqlError([&res]() { res.get<int32_t>(2); });
    expectSqlError([&res]() { res.get<int64_t>(1); });
  }, anch::sql::Parameters().add("i", int64_t(-3)).add("d", 1.5).add("s", "x").add("x", bytes).add("e", anch::sql::Bytes()).addNull("n")
		     .add("t", instant).add("big", std::numeric_limits<uint64_t>::max()));
  // BLOB columns
  dbCon->update("CREATE TEMP TABLE T_Blob (id INTEGER PRIMARY KEY, data BLOB)");
  dbCon->update("INSERT INTO T_Blob (id, data) VALUES (:id, :data)", {{"id", 1}, {"data", bytes}});
  std::optional<anch::sql::Bytes> data;
  dbCon->queryMapRow("SELECT data FROM T_Blob WHERE data = :data", [&data](anch::sql::ResultSet& res) { data = res.get<anch::sql::Bytes>(0); },
		     {{"data", bytes}});
  dbCon->update("DROP TABLE T_Blob");
  anch::ut::assertTrue(data == bytes, "BLOB should be found by value");
}

void
testSqlError() {
  testSqlErrorKeepsConnection(*dbCon);
}

void
testCache() {
  testStatementCache(*dbCon, true);
}

void
testCreateDatabase() {
  // Database file is created when it does not exist, unless mode=rw is set
  std::filesystem::remove("anch-created.db");
  bool refused = false;
  try {
    SQLite3Connection conn("anch-created.db?mode=rw");
  } catch(const SqlException&) {
    refused = true;
  }
  anch::ut::assertTrue(refused && !std::filesystem::exists("anch-created.db"), "Database has been created with mode=rw");
  {
    SQLite3Connection conn("anch-created.db");
    conn.update("CREATE TABLE T_Created (id INTEGER PRIMARY KEY, name TEXT)");
    conn.update("INSERT INTO T_Created (id, name) VALUES (:id, :name)", {{"id", 1}, {"name", "created"}});
  }
  anch::ut::assertTrue(std::filesystem::exists("anch-created.db"), "Database file has not been created");
  SQLite3Connection conn("anch-created.db?mode=rw");
  std::optional<std::string> name = conn.queryOne<std::string>("SELECT name FROM T_Created WHERE id = 1");
  anch::ut::assertThat(name == "created", "Unexpected value {}", name.value_or("<none>"));
}

void
testBusyTimeout() {
  std::filesystem::remove("anch-busy.db");
  anch::sql::SqlConnectionConfiguration config;
  config.driver = "SQLite3";
  config.database = "anch-busy.db";
  SQLite3Connection writer(config);
  writer.update("CREATE TABLE T_Busy (id INTEGER PRIMARY KEY)");

  // Without busy timeout: the lock held by the writer transaction makes the other connection fail immediately
  writer.begin();
  writer.update("INSERT INTO T_Busy (id) VALUES (1)");
  SQLite3Connection noWait(config);
  bool busy = false;
  try {
    noWait.update("INSERT INTO T_Busy (id) VALUES (2)");
  } catch(const SqlException&) {
    busy = true;
  }
  anch::ut::assertTrue(busy, "Locked database has been written without busy timeout");

  // With busy timeout: the other connection waits for the end of the writer transaction
  config.busyTimeout = std::chrono::milliseconds(5000);
  SQLite3Connection waiting(config);
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
  std::thread committer([&writer]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    writer.commit();
  });
  bool written = false;
  try {
    written = waiting.update("INSERT INTO T_Busy (id) VALUES (3)") == 1;
  } catch(const SqlException& e) {
    std::cerr << "Insert failed: " << e.what() << std::endl;
  }
  committer.join();
  std::chrono::milliseconds elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
  anch::ut::assertThat(written, "Insert has not waited for the lock ({} ms)", elapsed.count());
  anch::ut::assertThat(elapsed >= std::chrono::milliseconds(150), "Insert has not waited for the lock ({} ms)", elapsed.count());
  std::optional<int64_t> count = waiting.queryOne<int64_t>("SELECT COUNT(*) FROM T_Busy");
  anch::ut::assertThat(count == 2, "Unexpected number of rows {}", count.value_or(-1));
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH SQLite3 unit tests")
    .description("Test AnCH SQLite3 library")
    .initialize(beforeAll)
    .uninitialize(afterAll)
    .beforeTest(resetData)
    .add("query-manual-handling", testQueryManualHandling)
    .add("query-row-result-handling", testQueryRowResultHandling)
    .add("query-result-set-handling", testQueryResultSetHandling)
    .add("insert", testInsert)
    .add("update", testUpdate)
    .add("delete", testDelete)
    .add("query-stmt-row-result-handling", testQueryStmtRowHandling)
    .add("insert-stmt", testStmtInsert)
    .add("update-stmt", testStmtUpdate)
    .add("transactions", testTransaction)
    .add("stmt-operators", testOperators)
    .add("stmt-null", testNull)
    .add("stmt-named", testNamed)
    .add("builder-query", testBuilder)
    .add("stmt-fields", testFields)
    .add("stmt-batches", testBatches)
    .add("stmt-pipeline", testQueriesPipeline)
    .add("stmt-lists", testLists)
    .add("stmt-dates", testDates)
    .add("stmt-uuids", testUuids)
    .add("stmt-native-types", testNativeTypes)
    .add("stmt-time-points", testTimePoints)
    .add("stmt-timestamps", testTimestamps)
    .add("stmt-result-types", testResultTypes)
    .add("stmt-rows", testRows)
    .add("stmt-offset-times", testOffsetTimes)
    .add("sql-error", testSqlError)
    .add("statement-cache", testCache)
    .add("create-database", testCreateDatabase)
    .add("busy-timeout", testBusyTimeout)
    ;
}
