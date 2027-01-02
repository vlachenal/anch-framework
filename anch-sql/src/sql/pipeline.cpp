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
#include "sql/pipeline.hpp"

using anch::sql::ExecuteQuery;
using anch::sql::PipelineQuery;
using anch::sql::PreparedStatement;
using anch::sql::ResultSet;

// PipelineQuery +
PipelineQuery::PipelineQuery(std::string query, std::function<void(PreparedStatement&)> binder):
  _query(std::move(query)),
  _binder(std::move(binder)) {
  // Nothing to do
}

PipelineQuery::~PipelineQuery() {
  // Nothing to do
}

const std::string&
PipelineQuery::getQuery() const noexcept {
  return _query;
}

void
PipelineQuery::bind(PreparedStatement& stmt) const {
  _binder(stmt);
}

void
PipelineQuery::read(ResultSet* res) {
  delete res;
}

void
PipelineQuery::updated(uint64_t) noexcept {
  // Nothing to do
}
// PipelineQuery -

// ExecuteQuery +
ExecuteQuery::ExecuteQuery(std::string query, std::function<void(PreparedStatement&)> binder):
  PipelineQuery(std::move(query), std::move(binder)),
  _result(0) {
  // Nothing to do
}

bool
ExecuteQuery::isUpdate() const noexcept {
  return true;
}

void
ExecuteQuery::updated(uint64_t rows) noexcept {
  _result = rows;
}

ExecuteQuery::Result
ExecuteQuery::take() const noexcept {
  return _result;
}

ExecuteQuery
anch::sql::execute(std::string query, anch::sql::Parameters parameters) {
  return ExecuteQuery(std::move(query), [parameters = std::move(parameters)](PreparedStatement& stmt) {
    stmt.set(parameters);
  });
}
// ExecuteQuery -
