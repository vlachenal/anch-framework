/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2019 Vincent Lachenal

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
#include "sql/builder/sqlFunctions.hpp"
#include "sql/builder/clauses.hpp"

#include <map>
#include <functional>
#include <iostream>
#include <any>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::sql::SQLQuery;
using anch::ut::assertTrue;


void
testNoFromNoWhere() {
  SQLQuery query = anch::sql::select().field("nextval()").build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT nextval()");
  assertTrue(query.getParameters().values().empty());
}

void
testQuerySingleColSingleTableWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("titi")
    .from("toto")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT titi FROM toto");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryDistinctSingleColSingleTableWithoutWhere() {
  SQLQuery query = anch::sql::select().distinct()
    .field("titi")
    .from("toto")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT DISTINCT titi FROM toto");
  assertTrue(query.getParameters().values().empty());
}

void
testQuerySingleColWithAliasSingleTableWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("titi").as("t")
    .from("toto")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT titi AS t FROM toto");
  assertTrue(query.getParameters().values().empty());
}

void
testQuerySingleTableWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("titi")
    .field("tata")
    .from("toto")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT titi,tata FROM toto");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("t.titi")
    .field("u.tata")
    .from("toto t")
    .selfJoin("tutu u")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT t.titi,u.tata FROM toto t,tutu u");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryWithSubqueryWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("t.titi")
    .field("u.tata")
    .from("toto t")
    .selfJoin(anch::sql::select().field("*").from("tutu").done(), "u")
    .selfJoin(anch::sql::select().field("*").from("titi").build(), "i")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT t.titi,u.tata "
	     "FROM toto t,"
	     "(SELECT * FROM tutu) u,"
	     "(SELECT * FROM titi) i");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryNaturalJoinWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("t.titi")
    .field("u.tata")
    .from("toto t")
    .naturalJoin("tutu u")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT t.titi,u.tata FROM toto t NATURAL JOIN tutu u");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryNaturalJoinWithSubqueryWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("t.titi")
    .field("u.tata")
    .from("toto t")
    .naturalJoin(anch::sql::select().field("*").from("tutu").done(), "u")
    .naturalJoin(anch::sql::select().field("*").from("titi").build(), "i")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT t.titi,u.tata "
	 "FROM toto t "
	 "NATURAL JOIN (SELECT * FROM tutu) u "
	 "NATURAL JOIN (SELECT * FROM titi) i");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryCrossJoinWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("t.titi")
    .field("u.tata")
    .from("toto t")
    .crossJoin("tutu u")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT t.titi,u.tata FROM toto t CROSS JOIN tutu u");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryCrossJoinWithSubqueryWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("t.titi")
    .field("u.tata")
    .from("toto t")
    .crossJoin(anch::sql::select().field("*").from("tutu").done(), "u")
    .crossJoin(anch::sql::select().field("*").from("titi").build(), "i")
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT t.titi,u.tata "
	 "FROM toto t "
	 "CROSS JOIN (SELECT * FROM tutu) u "
	 "CROSS JOIN (SELECT * FROM titi) i");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryInnerJoinWithoutWhere() {
  SQLQuery query = anch::sql::select()
    .field("t.titi")
    .field("u.tata")
    .from("toto t")
    .innerJoin("tutu u", anch::sql::clauses().field("t.i").equals().field("u.a"))
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT t.titi,u.tata FROM toto t INNER JOIN tutu u ON t.i = u.a");
  assertTrue(query.getParameters().values().empty());
}

void
testQueryJoinWithoutValidClause() {
  //std::string val("");
  SQLQuery query = anch::sql::select()
    .field("t.titi")
    .field("u.tata")
    .from("toto t")
    .innerJoin("tutu u", anch::sql::clauses().field("t.i").equals().field("u.a"))
    //.leftOuterJoin("tata a", anch::sql::clauses("a.a", anch::sql::equals, std::string("")))
    //.leftOuterJoin("tata a", anch::sql::clauses("a.a", anch::sql::equals, std::optional<std::string>()))
    .build();
  std::cout << query.getQuery() << std::endl;
  assertTrue(query.getQuery() == "SELECT t.titi,u.tata FROM toto t INNER JOIN tutu u ON t.i = u.a");
  assertTrue(query.getParameters().values().empty());
}

namespace {

  void
  checkParameters(const SQLQuery& query, const std::vector<std::pair<std::string, std::string>>& expected) {
    std::vector<std::pair<std::string, std::string>> found;
    std::string text;
    for(const anch::sql::Parameter& parameter : query.getParameters().values()) {
      found.emplace_back(parameter.name, anch::sql::toText(parameter.value).value_or("NULL"));
      text += parameter.name + '=' + anch::sql::toText(parameter.value).value_or("NULL") + ' ';
    }
    anch::ut::assertThat(found == expected, "Unexpected parameters '{}' of query '{}'", text, query.getQuery());
  }

}

void
testWhereValues() {
  // Parameters are named from their columns ; clauses of absent values are skipped
  int64_t min = 1;
  std::optional<std::string> email;
  SQLQuery query = anch::sql::select()
    .field("id")
    .from("T_Test t")
    .where(anch::sql::clauses()
	   .AND("t.id", anch::sql::greater, min)
	   .AND("t.id", anch::sql::between, 2, 5)
	   .AND("last_name", anch::sql::like, std::string("%o%"))
	   .AND("email", anch::sql::equals, email)
	   .AND("first_name", anch::sql::equals, std::string())
	   .OR("t.id", anch::sql::equals, 9))
    .build();
  anch::ut::assertThat(query.getQuery() == "SELECT id FROM T_Test t WHERE t.id > :t_id AND t.id BETWEEN :t_id_min AND :t_id_max"
		       " AND last_name LIKE :last_name OR t.id = :t_id_2", "Unexpected query '{}'", query.getQuery());
  checkParameters(query, {{"t_id", "1"}, {"t_id_min", "2"}, {"t_id_max", "5"}, {"last_name", "%o%"}, {"t_id_2", "9"}});
}

void
testMergedNames() {
  // Names of merged parts which are already used are renamed
  SQLQuery query = anch::sql::select()
    .field("a")
    .from("t")
    .where(anch::sql::clauses()
	   .AND("id", anch::sql::equals, 1)
	   .AND(anch::sql::clauses().AND("id", anch::sql::equals, 2).OR("id", anch::sql::equals, 3)))
    .build();
  anch::ut::assertThat(query.getQuery() == "SELECT a FROM t WHERE id = :id AND (id = :id_2 OR id = :id_2_2)", "Unexpected query '{}'",
		       query.getQuery());
  checkParameters(query, {{"id", "1"}, {"id_2", "2"}, {"id_2_2", "3"}});
  // Join on a subquery
  query = anch::sql::select()
    .field("t.a")
    .from("t")
    .innerJoin(anch::sql::select().field("*").from("u").where(anch::sql::clauses().AND("id", anch::sql::equals, 2)), "s",
	       anch::sql::clauses().field("s.id").equals().field("t.id").AND("id", anch::sql::equals, 1))
    .build();
  anch::ut::assertThat(query.getQuery() == "SELECT t.a FROM t INNER JOIN (SELECT * FROM u WHERE id = :id) s ON s.id = t.id AND id = :id_2",
		       "Unexpected query '{}'", query.getQuery());
  checkParameters(query, {{"id", "2"}, {"id_2", "1"}});
  // Union (the parameters of the other query were lost)
  anch::sql::SelectBuilder other = anch::sql::select();
  other.field("a").from("u").where(anch::sql::clauses().AND("a", anch::sql::equals, 2));
  anch::sql::SelectBuilder first = anch::sql::select();
  first.field("a").from("t").where(anch::sql::clauses().AND("a", anch::sql::equals, 1));
  query = first.unionAll(other).build();
  anch::ut::assertThat(query.getQuery() == "SELECT a FROM t WHERE a = :a UNION ALL SELECT a FROM u WHERE a = :a_2", "Unexpected query '{}'",
		       query.getQuery());
  checkParameters(query, {{"a", "1"}, {"a_2", "2"}});
}

namespace {

  using anch::sql::clauses;
  using anch::sql::select;
  using anch::sql::ClausesBuilder;
  using anch::sql::SelectBuilder;

  /*! Parameters of a query: names and values */
  using Values = std::vector<std::pair<std::string, std::string>>;

  /*! Check the text and the parameters of a query */
  void
  check(const SQLQuery& query, std::string_view expected, const Values& values = {}) {
    anch::ut::assertThat(query.getQuery() == expected, "Query '{}' instead of '{}'", query.getQuery(), expected);
    checkParameters(query, values);
  }

  /*! Check the clauses of a query */
  void
  checkWhere(const ClausesBuilder& where, std::string_view expected, const Values& values = {}) {
    check(select().field("a").from("t").where(where).build(), "SELECT a FROM t WHERE " + std::string(expected),
	  values);
  }

  /*! Fill a subquery which has a parameter: <tt>SELECT id FROM u WHERE b = :b</tt> */
  SelectBuilder&
  subquery(SelectBuilder& builder) {
    return builder.field("id").from("u").where(clauses().AND("b", anch::sql::equals, 7));
  }

  /*! Operators between columns: nothing is checked, and there is no parameter */
  void
  testColumnsOperators() {
    checkWhere(clauses().field("a").equals().field("b"), "a = b");
    checkWhere(clauses().field("a").notEquals().field("b"), "a <> b");
    checkWhere(clauses().field("a").greater().field("b"), "a > b");
    checkWhere(clauses().field("a").greaterEquals().field("b"), "a >= b");
    checkWhere(clauses().field("a").lesser().field("b"), "a < b");
    checkWhere(clauses().field("a").lesserEquals().field("b"), "a <= b");
    checkWhere(clauses().field("a").like().field("b"), "a LIKE b");
    checkWhere(clauses().field("a").notLike().field("b"), "a NOT LIKE b");
    checkWhere(clauses().field("a").between().field("b").AND().field("c"), "a BETWEEN b AND c");
    checkWhere(clauses().field("a").notBetween().field("b").AND().field("c"), "a NOT BETWEEN b AND c");
    checkWhere(clauses().field("a").isNull().OR().field("b").isNotNull(), "a IS NULL OR b IS NOT NULL");
    checkWhere(clauses().NOT("a = b").AND("c", anch::sql::equals, 1), "NOT(a = b) AND c = :c", {{"c", "1"}});
  }

  /*! Operators with values: one parameter for each value */
  void
  testValuesOperators() {
    checkWhere(clauses().AND("a", anch::sql::equals, 1), "a = :a", {{"a", "1"}});
    checkWhere(clauses().AND("a", anch::sql::notEquals, 1), "a <> :a", {{"a", "1"}});
    checkWhere(clauses().AND("a", anch::sql::greater, 1), "a > :a", {{"a", "1"}});
    checkWhere(clauses().AND("a", anch::sql::greaterEquals, 1), "a >= :a", {{"a", "1"}});
    checkWhere(clauses().AND("a", anch::sql::lesser, 1), "a < :a", {{"a", "1"}});
    checkWhere(clauses().AND("a", anch::sql::lesserEquals, 1), "a <= :a", {{"a", "1"}});
    checkWhere(clauses().AND("a", anch::sql::like, std::string("x%")), "a LIKE :a", {{"a", "x%"}});
    checkWhere(clauses().AND("a", anch::sql::notLike, std::string("x%")), "a NOT LIKE :a", {{"a", "x%"}});
    checkWhere(clauses().AND("a", anch::sql::between, 1, 2), "a BETWEEN :a_min AND :a_max",
	       {{"a_min", "1"}, {"a_max", "2"}});
    checkWhere(clauses().OR("a", anch::sql::notBetween, 1, 2).OR("b", anch::sql::between, 3, 4),
	       "a NOT BETWEEN :a_min AND :a_max OR b BETWEEN :b_min AND :b_max",
	       {{"a_min", "1"}, {"a_max", "2"}, {"b_min", "3"}, {"b_max", "4"}});
    // Lists: one parameter, skipped when the list is empty
    const std::vector<int> list{1, 2};
    const std::vector<int> empty;
    SQLQuery query = select().field("a").from("t").where(clauses()
							 .AND("a", anch::sql::in, list)
							 .AND("b", anch::sql::notIn, list)
							 .AND("c", anch::sql::in, empty)).build();
    anch::ut::assertThat(query.getQuery() == "SELECT a FROM t WHERE a IN (:a) AND b NOT IN (:b)",
			 "Unexpected query '{}'", query.getQuery());
    const std::size_t count = query.getParameters().values().size();
    anch::ut::assertThat(count == 2, "{} parameters", count);
    // Clause and value checker of the application
    auto lower = [](const std::string&, std::span<const std::string> names) { return "LOWER(a) = :" + names[0]; };
    checkWhere(clauses().AND(lower, std::string("x")).OR(lower, std::string("y")), "LOWER(a) = :p OR LOWER(a) = :p_2",
	       {{"p", "x"}, {"p_2", "y"}});
    const anch::sql::ValueChecker<int> positive = [](const int& value) {
      return value > 0 ? std::optional<anch::sql::Value>(anch::sql::toParameter(value)) : std::nullopt;
    };
    checkWhere(clauses().AND("a", anch::sql::equals, -1, positive).AND("b", anch::sql::equals, 1, positive), "b = :b",
	       {{"b", "1"}});
  }

  /*! Merged clauses: between parentheses, skipped when they are empty */
  void
  testMergedClauses() {
    const ClausesBuilder other = clauses().AND("b", anch::sql::equals, 2).OR("c", anch::sql::equals, 3);
    const Values values{{"a", "1"}, {"b", "2"}, {"c", "3"}};
    checkWhere(clauses().AND("a", anch::sql::equals, 1).AND(other), "a = :a AND (b = :b OR c = :c)", values);
    checkWhere(clauses().AND("a", anch::sql::equals, 1).OR(other), "a = :a OR (b = :b OR c = :c)", values);
    checkWhere(clauses().AND("a", anch::sql::equals, 1) || other, "a = :a OR (b = :b OR c = :c)", values);
    const anch::sql::ClausesProvider provider = [&other]() -> const ClausesBuilder& { return other; };
    checkWhere(clauses().AND("a", anch::sql::equals, 1).AND(provider), "a = :a AND (b = :b OR c = :c)", values);
    checkWhere(clauses().AND("a", anch::sql::equals, 1).OR(provider), "a = :a OR (b = :b OR c = :c)", values);
    checkWhere(clauses().AND(clauses()).AND("a", anch::sql::equals, 1).OR(clauses()), "a = :a", {{"a", "1"}});
    check(select().field("a").from("t").where(clauses().AND(clauses())).build(), "SELECT a FROM t");
  }

  /*! \c EXISTS and <tt>NOT EXISTS</tt> are clauses as the others (the condition was lost when it was the first one) */
  void
  testExists() {
    SelectBuilder builder = select();
    const SelectBuilder& sub = subquery(builder);
    const std::string exists = "EXISTS(SELECT id FROM u WHERE b = :b)";
    checkWhere(clauses().exists(sub), exists, {{"b", "7"}});
    checkWhere(clauses().notExists(sub), "NOT " + exists, {{"b", "7"}});
    checkWhere(clauses().exists(sub).AND("a", anch::sql::equals, 1), exists + " AND a = :a", {{"b", "7"}, {"a", "1"}});
    checkWhere(clauses().AND("a", anch::sql::equals, 1).AND(clauses().exists(sub)), "a = :a AND (" + exists + ')',
	       {{"a", "1"}, {"b", "7"}});
    checkWhere(clauses().AND("a", anch::sql::equals, 1).OR().notExists(sub), "a = :a OR NOT " + exists,
	       {{"a", "1"}, {"b", "7"}});
    check(select().field("a").from("t").innerJoin("v", clauses().exists(sub)).build(),
	  "SELECT a FROM t INNER JOIN v ON " + exists, {{"b", "7"}});
    ClausesBuilder having = clauses().exists(sub);
    check(select().field("a").from("t").groupBy("a").having(having).build(),
	  "SELECT a FROM t GROUP BY a HAVING " + exists, {{"b", "7"}});
  }

  /*! \c IN and <tt>NOT IN</tt> with a subquery */
  void
  testInSubquery() {
    SelectBuilder builder = select();
    SelectBuilder& sub = subquery(builder);
    const std::string in = "IN(SELECT id FROM u WHERE b = :b)";
    checkWhere(clauses().field("a").in(sub), "a " + in, {{"b", "7"}});
    checkWhere(clauses().field("a").notIn(sub), "a NOT " + in, {{"b", "7"}});
    checkWhere(clauses().field("a").in(sub.build()), "a " + in, {{"b", "7"}});
    checkWhere(clauses().field("a").notIn(sub.build()), "a NOT " + in, {{"b", "7"}});
    checkWhere(clauses().AND("b", anch::sql::equals, 1).AND().field("a").in(sub),
	       "b = :b AND a IN(SELECT id FROM u WHERE b = :b_2)", {{"b", "1"}, {"b_2", "7"}});
  }

  /*! \c IN and <tt>NOT IN</tt> with a list: one parameter, named from the last field, whatever the size of the list */
  void
  testInList() {
    auto checkList = [](const ClausesBuilder& where, std::string_view expected,
			const std::vector<std::pair<std::string, std::size_t>>& sizes) {
      const SQLQuery query = select().field("a").from("t").where(where).build();
      anch::ut::assertThat(query.getQuery() == "SELECT a FROM t WHERE " + std::string(expected),
			   "Unexpected query '{}'", query.getQuery());
      std::vector<std::pair<std::string, std::size_t>> found;
      for(const anch::sql::Parameter& parameter : query.getParameters().values()) {
	anch::ut::assertThat(parameter.list.has_value(), "Parameter '{}' is not a list", parameter.name);
	found.emplace_back(parameter.name, parameter.list->size());
      }
      anch::ut::assertThat(found == sizes, "Unexpected lists in query '{}'", query.getQuery());
    };
    const std::vector<int64_t> ids{1, 2, 3};
    const std::vector<std::string> names{"x", "y"};
    const std::vector<int64_t> empty;
    checkList(clauses().field("t.id").in(ids), "t.id IN (:t_id)", {{"t_id", 3}});
    checkList(clauses().field("t.id").notIn(names), "t.id NOT IN (:t_id)", {{"t_id", 2}});
    checkList(clauses().field("a").in(ids).AND().field("b").notIn(names), "a IN (:a) AND b NOT IN (:b)",
	      {{"a", 3}, {"b", 2}});
    checkList(clauses().field("a").in(ids).OR().field("a").in(names), "a IN (:a) OR a IN (:a_2)",
	      {{"a", 3}, {"a_2", 2}});
    // An empty list is a list: the clause is not skipped
    checkList(clauses().field("a").in(empty).OR().field("b").notIn(empty), "a IN (:a) OR b NOT IN (:b)",
	      {{"a", 0}, {"b", 0}});
    // Merged clauses, and copy between the field and its list
    checkList(clauses().AND("a", anch::sql::in, ids).AND(clauses().field("a").in(names)),
	      "a IN (:a) AND (a IN (:a_2))", {{"a", 3}, {"a_2", 2}});
    ClausesBuilder copy(clauses().field("a"));
    checkList(copy.in(ids), "a IN (:a)", {{"a", 3}});
  }

  /*! Joins with clauses: on a table, a builder and a query */
  void
  testJoins() {
    SelectBuilder builder = select();
    SelectBuilder& sub = subquery(builder);
    const SQLQuery query = sub.build();
    const ClausesBuilder on = clauses().field("t.id").equals().field("s.id");
    const std::string table = " s ON t.id = s.id";
    const std::string inner = " (SELECT id FROM u WHERE b = :b) s ON t.id = s.id";
    const Values values{{"b", "7"}};
    auto from = [](auto join) {
      SelectBuilder main = select();
      anch::sql::FromBuilder part = main.field("a").from("t");
      join(part);
      return part.build();
    };
    auto checkJoin = [&from](const std::string& expected, const Values& params, auto... joins) {
      (check(from(joins), "SELECT a FROM t " + expected, params), ...);
    };
    checkJoin("INNER JOIN" + table, {}, [&](auto& f) { f.innerJoin("s", on); }, [&](auto& f) { f.join("s", on); });
    checkJoin("INNER JOIN" + inner, values,
	      [&](auto& f) { f.innerJoin(sub, "s", on); }, [&](auto& f) { f.join(sub, "s", on); },
	      [&](auto& f) { f.innerJoin(query, "s", on); }, [&](auto& f) { f.join(query, "s", on); });
    checkJoin("LEFT OUTER JOIN" + table, {},
	      [&](auto& f) { f.leftOuterJoin("s", on); }, [&](auto& f) { f.leftJoin("s", on); });
    checkJoin("LEFT OUTER JOIN" + inner, values,
	      [&](auto& f) { f.leftOuterJoin(sub, "s", on); }, [&](auto& f) { f.leftJoin(sub, "s", on); },
	      [&](auto& f) { f.leftOuterJoin(query, "s", on); }, [&](auto& f) { f.leftJoin(query, "s", on); });
    checkJoin("RIGHT OUTER JOIN" + table, {},
	      [&](auto& f) { f.rightOuterJoin("s", on); }, [&](auto& f) { f.rightJoin("s", on); });
    checkJoin("RIGHT OUTER JOIN" + inner, values,
	      [&](auto& f) { f.rightOuterJoin(sub, "s", on); }, [&](auto& f) { f.rightJoin(sub, "s", on); },
	      [&](auto& f) { f.rightOuterJoin(query, "s", on); }, [&](auto& f) { f.rightJoin(query, "s", on); });
    checkJoin("FULL OUTER JOIN" + table, {},
	      [&](auto& f) { f.fullOuterJoin("s", on); }, [&](auto& f) { f.fullJoin("s", on); });
    checkJoin("FULL OUTER JOIN" + inner, values,
	      [&](auto& f) { f.fullOuterJoin(sub, "s", on); }, [&](auto& f) { f.fullJoin(sub, "s", on); },
	      [&](auto& f) { f.fullOuterJoin(query, "s", on); }, [&](auto& f) { f.fullJoin(query, "s", on); });
    // Without clause, there is no join
    check(select().field("a").from("t")
	  .innerJoin("s", clauses()).leftJoin(sub, "s", clauses()).rightJoin(query, "s", clauses())
	  .build(), "SELECT a FROM t");
  }

  /*! \c FROM a subquery */
  void
  testFromSubquery() {
    SelectBuilder builder = select();
    SelectBuilder& sub = subquery(builder);
    const std::string expected = "SELECT a FROM (SELECT id FROM u WHERE b = :b)";
    auto from = [](const auto&... args) {
      SelectBuilder main = select();
      main.field("a");
      return anch::sql::FromBuilder(main, args...).build();
    };
    check(from(sub), expected, {{"b", "7"}});
    check(from(sub.build()), expected, {{"b", "7"}});
    check(from(sub, std::string("s")), expected + " s", {{"b", "7"}});
    check(from(sub.build(), std::string("s")), expected + " s", {{"b", "7"}});
  }

  /*! <tt>GROUP BY</tt>, \c HAVING, <tt>ORDER BY</tt>, \c OFFSET and \c FETCH, after the clauses or not */
  void
  testGroupAndOrder() {
    ClausesBuilder having = clauses().AND("COUNT(*)", anch::sql::greater, 1);
    ClausesBuilder none = clauses();
    check(select().field("a").field("COUNT(*)").as("nb").from("t")
	  .where(clauses().AND("b", anch::sql::equals, 2))
	  .groupBy("a").field("b")
	  .having(having)
	  .orderBy("a").desc().field("b").asc()
	  .offset(5)
	  .fetch(10)
	  .build(),
	  "SELECT a,COUNT(*) AS nb FROM t WHERE b = :b GROUP BY a,b HAVING COUNT(*) > :COUNT___ ORDER BY a DESC,b ASC"
	  " OFFSET 5 ROWS FETCH FIRST 10 ROWS ONLY", {{"b", "2"}, {"COUNT___", "1"}});
    check(select().field("a").from("t").groupBy("a").having(none).build(), "SELECT a FROM t GROUP BY a");
    check(select().field("a").from("t").orderBy("a").fetch(1).build(),
	  "SELECT a FROM t ORDER BY a FETCH FIRST 1 ROWS ONLY");
    check(select().field("a").from("t").offset(1).build(), "SELECT a FROM t OFFSET 1 ROWS");
  }

  /*! \c UNION and <tt>UNION ALL</tt>, on the query or on one of its parts */
  void
  testUnion() {
    SelectBuilder builder = select();
    SelectBuilder& sub = subquery(builder);
    const Values values{{"b", "1"}, {"b_2", "7"}};
    auto where = [] { return clauses().AND("b", anch::sql::equals, 1); };
    check(select().field("a").from("t").where(where()).unionOnce(sub).build(),
	  "SELECT a FROM t WHERE b = :b UNION SELECT id FROM u WHERE b = :b_2", values);
    check(select().field("a").from("t").unionOnce(sub).build(),
	  "SELECT a FROM t UNION SELECT id FROM u WHERE b = :b", {{"b", "7"}});
    check(select().field("a").from("t").unionAll(sub).build(),
	  "SELECT a FROM t UNION ALL SELECT id FROM u WHERE b = :b", {{"b", "7"}});
  }

  /*! Window functions: the rows are numbered in a subquery, whose rows are filtered */
  void
  testWindow() {
    // First row included, last one excluded
    check(select().field("a").from("t").windowByRowNumber("w", "rn", "a DESC", 10, 20).build(),
	  "SELECT * FROM (SELECT a,row_number() OVER(ORDER BY a DESC) AS rn FROM t) AS w"
	  " WHERE rn >= :rn_min AND rn < :rn_max",
	  {{"rn_min", "10"}, {"rn_max", "20"}});
    check(select().field("a").from("t").windowByRank("w", "r", "a", 2, 0).build(),
	  "SELECT * FROM (SELECT a,rank() OVER(ORDER BY a) AS r FROM t) AS w WHERE r >= :r_min", {{"r_min", "2"}});
    check(select().field("a").from("t").windowByRank("w", "r", "a", 0, 1).build(),
	  "SELECT * FROM (SELECT a,rank() OVER(ORDER BY a) AS r FROM t) AS w WHERE r < :r_max", {{"r_max", "1"}});
    check(select().field("a").from("t").windowByRowNumber("w", "rn", "a", 0, 0).build(),
	  "SELECT * FROM (SELECT a,row_number() OVER(ORDER BY a) AS rn FROM t) AS w");
    // FROM in the fields, clauses before and after the window, parameter with the same name
    SelectBuilder builder = select();
    builder.field("EXTRACT(YEAR FROM d)").as("y").field("(SELECT MAX(x) FROM v)").from("t")
      .where(clauses().AND("rn_min", anch::sql::equals, 1))
      .windowByRowNumber("w", "rn", "d", 3, 0)
      .orderBy("rn");
    check(builder.build(),
	  "SELECT * FROM (SELECT EXTRACT(YEAR FROM d) AS y,(SELECT MAX(x) FROM v),row_number() OVER(ORDER BY d) AS rn"
	  " FROM t WHERE rn_min = :rn_min) AS w WHERE rn >= :rn_min_2 ORDER BY rn",
	  {{"rn_min", "1"}, {"rn_min_2", "3"}});
    // Window on a window, and without table
    check(select().field("a").from("t")
	  .windowByRowNumber("w", "rn", "a", 0, 0).windowByRank("x", "r", "a", 0, 3)
	  .build(),
	  "SELECT * FROM (SELECT *,rank() OVER(ORDER BY a) AS r"
	  " FROM (SELECT a,row_number() OVER(ORDER BY a) AS rn FROM t) AS w) AS x WHERE r < :r_max", {{"r_max", "3"}});
    check(select().field("1").windowByRowNumber("w", "rn", "1", 0, 0).build(),
	  "SELECT * FROM (SELECT 1,row_number() OVER(ORDER BY 1) AS rn) AS w");
  }

  /*! Stream insertion of a builder */
  void
  testStream() {
    SelectBuilder builder = select();
    std::ostringstream out;
    out << subquery(builder);
    anch::ut::assertThat(out.str() == "SELECT id FROM u WHERE b = :b", "Unexpected query '{}'", out.str());
  }

}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH select builder unit tests")
    .description("Test AnCH select builder library")
    .add("0_from_no_where", testNoFromNoWhere)
    .add("1_from_no_where", testQuerySingleColSingleTableWithoutWhere)
    .add("distinct_1_from_no_where", testQueryDistinctSingleColSingleTableWithoutWhere)
    .add("1_as_from_no_where", testQuerySingleColWithAliasSingleTableWithoutWhere)
    .add("2_from_no_where", testQuerySingleTableWithoutWhere)
    .add("self_join_no_where", testQueryWithoutWhere)
    .add("self_join_subquery_no_where", testQueryWithSubqueryWithoutWhere)
    .add("natural_join_no_where", testQueryNaturalJoinWithoutWhere)
    .add("natural_join_subquery_no_where", testQueryNaturalJoinWithSubqueryWithoutWhere)
    .add("cross_join_no_where", testQueryCrossJoinWithoutWhere)
    .add("cross_join_subquery_no_where", testQueryCrossJoinWithSubqueryWithoutWhere)
    .add("inner_join_no_where", testQueryInnerJoinWithoutWhere)
    .add("inner_join_without_valid_clause", testQueryJoinWithoutValidClause)
    .add("where_values", testWhereValues)
    .add("merged_names", testMergedNames)
    .add("columns_operators", testColumnsOperators)
    .add("values_operators", testValuesOperators)
    .add("merged_clauses", testMergedClauses)
    .add("exists", testExists)
    .add("in_subquery", testInSubquery)
    .add("in_list", testInList)
    .add("joins", testJoins)
    .add("from_subquery", testFromSubquery)
    .add("group_and_order", testGroupAndOrder)
    .add("union", testUnion)
    .add("window", testWindow)
    .add("stream", testStream)
    ;
}
