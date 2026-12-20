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

namespace anch::sql {

  inline void
  Connection::begin() {
    startTransaction();
  }

  template<typename F>
  auto
  Connection::guard(F&& func) -> decltype(func()) {
    try {
      return func();
    } catch(const SqlException& e) {
      onError(e);
      throw;
    }
  }

  template<typename T, typename Iterable>
  uint64_t
  Connection::batchUpdate(const std::string& query, std::function<void(anch::sql::Parameters&, const T&)> mapper, const Iterable& values) {
    PreparedStatement& stmt = prepareStatement(query);
    bool single = false;
    if constexpr(std::ranges::sized_range<const Iterable>) {
      single = (std::ranges::size(values) == 1);
    }
    auto iter = values.cbegin();
    const auto end = values.cend();
    auto next = [&stmt, &mapper, &iter, &end]() {
      if(iter == end) {
	return false;
      }
      anch::sql::Parameters parameters; // parameters of the previous value are not reused
      mapper(parameters, *iter);
      ++iter;
      stmt.set(parameters);
      return true;
    };
    return batch(stmt, std::ref(next), single); // reference: std::function without memory allocation
  }

  template<std::ranges::input_range Iterable>
  requires anch::Described<std::ranges::range_value_t<Iterable>>
  uint64_t
  Connection::batchUpdate(const std::string& query, const Iterable& values) {
    PreparedStatement& stmt = prepareStatement(query);
    bool single = false;
    if constexpr(std::ranges::sized_range<const Iterable>) {
      single = (std::ranges::size(values) == 1);
    }
    auto iter = std::ranges::begin(values);
    const auto end = std::ranges::end(values);
    auto next = [&stmt, &iter, &end]() {
      if(iter == end) {
	return false;
      }
      stmt.set(anch::sql::fieldsOf(*iter));
      ++iter;
      return true;
    };
    return batch(stmt, std::ref(next), single); // reference: std::function without memory allocation
  }

  template<anch::Described T>
  ResultSet*
  Connection::query(const std::string& query, const anch::sql::FieldsOf<T>& fields) {
    PreparedStatement& stmt = prepareStatement(query);
    stmt.set(fields);
    return stmt.executeQuery();
  }

  template<anch::Described T>
  void
  Connection::queryMapRow(const std::string& query, std::function<void(ResultSet&)> rowMapper, const anch::sql::FieldsOf<T>& fields) {
    Connection::mapRow(this->query(query, fields), rowMapper);
  }

  template<anch::Described T>
  void
  Connection::queryExtract(const std::string& query, std::function<void(ResultSet&)> resExtractor, const anch::sql::FieldsOf<T>& fields) {
    Connection::extract(this->query(query, fields), resExtractor);
  }

  template<anch::Described T>
  uint64_t
  Connection::update(const std::string& query, const anch::sql::FieldsOf<T>& fields) {
    PreparedStatement& stmt = prepareStatement(query);
    stmt.set(fields);
    return stmt.executeUpdate();
  }

  // Rows +
  template<anch::sql::Row T>
  std::vector<T>
  Connection::readList(ResultSet* res) {
    std::vector<T> rows;
    Connection::extract(res, [&rows](ResultSet& result) {
      if(!result.next()) {
	return;
      }
      if(const std::optional<std::size_t> count = result.rowCount()) { // drivers which read the whole result (PostgreSQL)
	rows.reserve(*count);
      }
      const anch::sql::RowReader<T> reader(result); // columns are known once the first row has been fetched
      do {
	rows.push_back(reader.read(result));
      } while(result.next());
    });
    return rows;
  }

  template<anch::sql::Row T>
  std::optional<T>
  Connection::readOne(ResultSet* res) {
    std::optional<T> row;
    Connection::extract(res, [&row](ResultSet& result) {
      if(!result.next()) {
	return;
      }
      row = anch::sql::rowAs<T>(result);
      if(result.next()) {
	throw anch::sql::SqlException("query returned more than one row", true);
      }
    });
    return row;
  }

  template<anch::sql::Row T>
  void
  Connection::readEach(ResultSet* res, std::function<void(T&&)> rowHandler) {
    Connection::extract(res, [&rowHandler](ResultSet& result) {
      if(!result.next()) {
	return;
      }
      const anch::sql::RowReader<T> reader(result); // columns are known once the first row has been fetched
      do {
	rowHandler(reader.read(result));
      } while(result.next());
    });
  }

  template<anch::sql::Row T>
  std::vector<T>
  Connection::queryList(const std::string& query) {
    return Connection::readList<T>(this->query(query));
  }

  template<anch::sql::Row T>
  std::vector<T>
  Connection::queryList(const std::string& query, const anch::sql::Parameters& parameters) {
    return Connection::readList<T>(this->query(query, parameters));
  }

  template<anch::sql::Row T, anch::Described U>
  std::vector<T>
  Connection::queryList(const std::string& query, const anch::sql::FieldsOf<U>& fields) {
    return Connection::readList<T>(this->query(query, fields));
  }

  template<anch::sql::Row T>
  std::optional<T>
  Connection::queryOne(const std::string& query) {
    return Connection::readOne<T>(this->query(query));
  }

  template<anch::sql::Row T>
  std::optional<T>
  Connection::queryOne(const std::string& query, const anch::sql::Parameters& parameters) {
    return Connection::readOne<T>(this->query(query, parameters));
  }

  template<anch::sql::Row T, anch::Described U>
  std::optional<T>
  Connection::queryOne(const std::string& query, const anch::sql::FieldsOf<U>& fields) {
    return Connection::readOne<T>(this->query(query, fields));
  }

  template<anch::sql::Row T>
  void
  Connection::queryEach(const std::string& query, std::function<void(T&&)> rowHandler) {
    Connection::readEach<T>(this->query(query), rowHandler);
  }

  template<anch::sql::Row T>
  void
  Connection::queryEach(const std::string& query, std::function<void(T&&)> rowHandler, const anch::sql::Parameters& parameters) {
    Connection::readEach<T>(this->query(query, parameters), rowHandler);
  }

  template<anch::sql::Row T, anch::Described U>
  void
  Connection::queryEach(const std::string& query, std::function<void(T&&)> rowHandler, const anch::sql::FieldsOf<U>& fields) {
    Connection::readEach<T>(this->query(query, fields), rowHandler);
  }
  // Rows -

  inline
  bool
  Connection::isValid() const noexcept {
    return _valid && checkConnection();
  }

  inline
  void
  Connection::setValid(bool valid) noexcept {
    _valid = valid;
  }

}
