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
#pragma once

#include <array>

namespace anch::sql {

  // OneQuery +
  template<anch::sql::Row T>
  OneQuery<T>::OneQuery(std::string query, std::function<void(PreparedStatement&)> binder):
    PipelineQuery(std::move(query), std::move(binder)),
    _result() {
    // Nothing to do
  }

  template<anch::sql::Row T>
  bool
  OneQuery<T>::isUpdate() const noexcept {
    return false;
  }

  template<anch::sql::Row T>
  void
  OneQuery<T>::read(ResultSet* res) {
    _result = Connection::readOne<T>(res);
  }

  template<anch::sql::Row T>
  typename OneQuery<T>::Result
  OneQuery<T>::take() noexcept {
    return std::move(_result);
  }
  // OneQuery -

  // ListQuery +
  template<anch::sql::Row T>
  ListQuery<T>::ListQuery(std::string query, std::function<void(PreparedStatement&)> binder):
    PipelineQuery(std::move(query), std::move(binder)),
    _result() {
    // Nothing to do
  }

  template<anch::sql::Row T>
  bool
  ListQuery<T>::isUpdate() const noexcept {
    return false;
  }

  template<anch::sql::Row T>
  void
  ListQuery<T>::read(ResultSet* res) {
    _result = Connection::readList<T>(res);
  }

  template<anch::sql::Row T>
  typename ListQuery<T>::Result
  ListQuery<T>::take() noexcept {
    return std::move(_result);
  }
  // ListQuery -

  // Queries +
  template<anch::sql::Row T>
  OneQuery<T>
  one(std::string query, anch::sql::Parameters parameters) {
    return OneQuery<T>(std::move(query), [parameters = std::move(parameters)](PreparedStatement& stmt) {
      stmt.set(parameters);
    });
  }

  template<anch::sql::Row T, anch::Described U>
  OneQuery<T>
  one(std::string query, const anch::sql::FieldsOf<U>& fields) {
    return OneQuery<T>(std::move(query), [fields](PreparedStatement& stmt) { stmt.set(fields); });
  }

  template<anch::sql::Row T>
  ListQuery<T>
  list(std::string query, anch::sql::Parameters parameters) {
    return ListQuery<T>(std::move(query), [parameters = std::move(parameters)](PreparedStatement& stmt) {
      stmt.set(parameters);
    });
  }

  template<anch::sql::Row T, anch::Described U>
  ListQuery<T>
  list(std::string query, const anch::sql::FieldsOf<U>& fields) {
    return ListQuery<T>(std::move(query), [fields](PreparedStatement& stmt) { stmt.set(fields); });
  }

  template<anch::Described U>
  ExecuteQuery
  execute(std::string query, const anch::sql::FieldsOf<U>& fields) {
    return ExecuteQuery(std::move(query), [fields](PreparedStatement& stmt) { stmt.set(fields); });
  }
  // Queries -

  // Connection +
  template<anch::sql::PipelineItem... Q>
  requires (sizeof...(Q) > 0)
  std::tuple<typename Q::Result...>
  Connection::pipeline(Q... queries) {
    const std::array<anch::sql::PipelineQuery*, sizeof...(Q)> items{&queries...};
    runPipeline(items);
    return std::tuple<typename Q::Result...>(queries.take()...);
  }
  // Connection -

}  // anch::sql
