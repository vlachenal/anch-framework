/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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
#include "sql/preparedStatement.hpp"

#include <algorithm>

#include <string>

#include "sql/connection.hpp"

using anch::sql::PreparedStatement;
using anch::sql::ResultSet;
using anch::sql::SqlException;


PreparedStatement::PreparedStatement() noexcept:
  _query(), _names(), _values(), _lists(), _bound(), _bindings(), _named(), _style(anch::sql::ParameterStyle::POSITIONAL), _prepared(),
  _shape(), _connection(NULL), _openResults(0), _invalid(false) {
  // Nothing to do
}

PreparedStatement::~PreparedStatement() noexcept {
  // Nothing to do
}

ResultSet*
PreparedStatement::executeQuery() {
  checkBindings();
  ResultSet* res = NULL;
  if(_connection == NULL) {
    reshape();
    res = doExecuteQuery();
  } else {
    res = _connection->guard([this]() {
      reshape();
      _connection->ensureBegun(); // first statement of a transaction
      return doExecuteQuery();
    });
    res->_connection = _connection;
  }
  res->_statement = this; // statement is kept in connection cache while the result set is alive
  ++_openResults;
  return res;
}

uint64_t
PreparedStatement::executeUpdate() {
  checkBindings();
  if(_connection == NULL) {
    reshape();
    return doExecuteUpdate();
  }
  return _connection->guard([this]() {
    reshape();
    _connection->ensureBegun(); // first statement of a transaction
    return doExecuteUpdate();
  });
}

void
PreparedStatement::prepareExecution() {
  checkBindings();
  reshape();
}

std::string
PreparedStatement::parse(const std::string& query, const anch::sql::SqlSyntax& syntax, anch::sql::ParameterStyle style) {
  _named.emplace(query, syntax);
  anch::sql::NamedQuery::Rendered rendered = _named->render(style);
  _query = query;
  _names = _named->names();
  _style = style;
  _bindings = std::move(rendered.bindings);
  _prepared = rendered.query;
  _shape.assign(_names.size(), anch::sql::NamedQuery::SCALAR);
  clearParameters();
  return std::move(rendered.query);
}

/*!
 * List size of a bound value in the rendered query
 *
 * \param list the bound list, if any
 * \param style the parameters style of the driver
 *
 * \return the list size ( \c 0 for PostgreSQL arrays, which do not depend on their size), \c NamedQuery::SCALAR for a
 *         value which is not a list
 */
static std::size_t
shapeOf(const std::optional<anch::sql::ParameterList>& list, anch::sql::ParameterStyle style) noexcept {
  if(!list.has_value()) {
    return anch::sql::NamedQuery::SCALAR;
  }
  return (style == anch::sql::ParameterStyle::DOLLAR) ? 0 : list->size();
}

bool
PreparedStatement::reshapes() const noexcept {
  for(std::size_t slot = 0 ; slot < _names.size() ; ++slot) {
    if(shapeOf(_lists[slot], _style) != _shape[slot]) {
      return true;
    }
  }
  return false;
}

void
PreparedStatement::reshape() {
  // Shape of the bound values compared in place: the query is rendered again only when a list size changes it
  if(!reshapes()) {
    return;
  }
  std::vector<std::size_t> shape(_names.size(), anch::sql::NamedQuery::SCALAR);
  bool lists = false;
  for(std::size_t slot = 0 ; slot < _names.size() ; ++slot) {
    shape[slot] = shapeOf(_lists[slot], _style);
    lists = lists || _lists[slot].has_value();
  }
  anch::sql::NamedQuery::Rendered rendered = lists ? _named->render(_style, shape) : _named->render(_style);
  std::vector<anch::sql::NamedQuery::Binding> previous = std::move(_bindings);
  _bindings = std::move(rendered.bindings); // drivers check the parameters count of the new query
  if(rendered.query != _prepared) {
    try {
      doPrepare(rendered.query);
    } catch(...) {
      _bindings = std::move(previous); // the previous query is still prepared
      throw;
    }
    _prepared = std::move(rendered.query);
  }
  _shape = std::move(shape);
}

std::size_t
PreparedStatement::getParameterCount() const noexcept {
  return _names.size();
}

const std::vector<std::string>&
PreparedStatement::getParameterNames() const noexcept {
  return _names;
}

const std::string&
PreparedStatement::getQuery() const noexcept {
  return _query;
}

std::size_t
PreparedStatement::getBindingCount() const noexcept {
  return _bindings.size();
}

const anch::sql::Value&
PreparedStatement::getBindingValue(std::size_t idx) const {
  const anch::sql::NamedQuery::Binding& binding = _bindings[idx];
  if(binding.element == anch::sql::NamedQuery::SCALAR) {
    return _values[binding.slot]; // value, or PostgreSQL array literal
  }
  return (*_lists[binding.slot])[binding.element];
}

void
PreparedStatement::deallocate() noexcept {
  // Nothing to do by default
}

void
PreparedStatement::invalidate() noexcept {
  _invalid = true;
}

void
PreparedStatement::clearParameters() noexcept {
  _values.assign(_names.size(), anch::sql::Value());
  _lists.assign(_names.size(), std::nullopt);
  _bound.assign(_names.size(), false);
}

std::size_t
PreparedStatement::slotOf(std::string_view name) const {
  auto iter = std::find(_names.begin(), _names.end(), name);
  if(iter == _names.end()) {
    std::string names;
    for(const std::string& known : _names) {
      names += (names.empty() ? "" : ", ") + known;
    }
    throw SqlException("no parameter '" + std::string(name) + "' in query (parameters: " + (names.empty() ? std::string("none") : names)
		       + "): " + _query, true);
  }
  return static_cast<std::size_t>(iter - _names.begin());
}

void
PreparedStatement::bind(std::string_view name, anch::sql::BoundValue value) {
  const std::size_t slot = slotOf(name);
  _values[slot] = std::move(value.value);
  _lists[slot] = std::move(value.list);
  _bound[slot] = true;
}

void
PreparedStatement::checkBindings() const {
  std::string missing;
  std::size_t count = 0;
  for(std::size_t i = 0 ; i < _names.size() ; ++i) {
    if(!_bound[i]) {
      missing += (count++ == 0 ? "'" : ", '") + _names[i] + "'";
    }
  }
  if(count > 0) {
    throw SqlException((count == 1 ? "parameter " : "parameters ") + missing + (count == 1 ? " has" : " have")
		       + " not been bound: " + _query, true);
  }
}

void
PreparedStatement::setNull(std::string_view name) {
  bind(name, anch::sql::BoundValue{anch::sql::Value(), std::nullopt});
}

void
PreparedStatement::set(const anch::sql::Parameters& parameters) {
  // Values are assigned to the values of the previous execution: a string reuses the buffer of the previous one
  _bound.assign(_names.size(), false);
  for(const anch::sql::Parameter& parameter : parameters.values()) {
    const std::size_t slot = slotOf(parameter.name);
    _values[slot] = parameter.value;
    _lists[slot] = parameter.list;
    _bound[slot] = true;
  }
  for(std::size_t slot = 0 ; slot < _names.size() ; ++slot) { // the other parameters are unbound (as clearParameters)
    if(!_bound[slot]) {
      _values[slot] = anch::sql::Value();
      _lists[slot].reset();
    }
  }
}
