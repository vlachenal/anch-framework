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

#include <format>

namespace anch::sql::detail {

  /*!
   * Compare names ignoring ASCII case
   *
   * \param left the first name
   * \param right the second name
   *
   * \return \c true when names are equal ignoring ASCII case
   */
  inline bool
  equalsIgnoreCase(std::string_view left, std::string_view right) noexcept {
    if(left.size() != right.size()) {
      return false;
    }
    for(std::size_t i = 0 ; i < left.size() ; ++i) {
      char l = left[i];
      char r = right[i];
      l = (l >= 'A' && l <= 'Z') ? static_cast<char>(l - 'A' + 'a') : l;
      r = (r >= 'A' && r <= 'Z') ? static_cast<char>(r - 'A' + 'a') : r;
      if(l != r) {
	return false;
      }
    }
    return true;
  }

  /*!
   * Read column value
   *
   * \tparam V the value type
   *
   * \param result the result set
   * \param index the column index
   * \param out the value
   * \param column the column name (error message)
   * \param field the field name, empty for a row which is not described (error message, formatted on error only)
   *
   * \throw anch::sql::SqlException \c NULL value which is not optional, invalid value (non fatal)
   */
  template<anch::sql::Readable V>
  void
  readValue(anch::sql::ResultSet& result, std::size_t index, V& out, std::string_view column, std::string_view field) {
    if constexpr (anch::sql::ReadableScalar<V>) {
      if(result.get<V>(index, out)) {
	throw anch::sql::SqlException(field.empty() ? std::format("column '{}' is NULL: the row is not optional", column)
				      : std::format("column '{}' is NULL: field '{}' is not optional", column, field), true);
      }
    } else {
      out = result.get<typename V::value_type>(index);
    }
  }

}

namespace anch::sql {

  // Row mapper +
  template<anch::Described T>
  RowMapper<T>::RowMapper(): _fields() {
    anch::describe<T>(*this);
  }

  template<anch::Described T>
  const RowMapper<T>&
  RowMapper<T>::instance() {
    static const RowMapper<T> mapper;
    return mapper;
  }

  template<anch::Described T>
  const typename RowMapper<T>::Field*
  RowMapper<T>::find(std::string_view column) const noexcept {
    for(const Field& field : _fields) {
      if(field.name == column) {
	return &field;
      }
    }
    for(const Field& field : _fields) {
      if(anch::sql::detail::equalsIgnoreCase(field.name, column)) {
	return &field;
      }
    }
    return nullptr;
  }

  template<anch::Described T>
  const std::vector<typename RowMapper<T>::Field>&
  RowMapper<T>::fields() const noexcept {
    return _fields;
  }

  template<anch::Described T>
  template<typename P, typename... C>
  RowMapper<T>&
  RowMapper<T>::registerField(const std::string& name, P T::* member, C&&...) {
    static_assert(anch::sql::Readable<std::remove_cv_t<P>>, "SQL columns are strings, integers, floating point numbers, booleans,"
		  " dates, UUID and std::optional of them: this field of the description can not be read");
    _fields.push_back(Field{name, [member, name](T& object, ResultSet& result, std::size_t index, std::string_view column) {
      anch::sql::detail::readValue(result, index, object.*member, column, name);
    }});
    return *this;
  }

  template<anch::Described T>
  template<typename P, typename... C>
  RowMapper<T>&
  RowMapper<T>::registerField(const std::string&, std::function<P(const T&)>, C&&...) {
    return *this;
  }

  template<anch::Described T>
  template<typename P, typename... C>
  RowMapper<T>&
  RowMapper<T>::registerField(const std::string& name, std::function<void(T&, const P&)> setter, C&&...) {
    static_assert(anch::sql::Readable<std::remove_cv_t<P>>, "SQL columns are strings, integers, floating point numbers, booleans,"
		  " dates, UUID and std::optional of them: this field of the description can not be read");
    _fields.push_back(Field{name, [setter, name](T& object, ResultSet& result, std::size_t index, std::string_view column) {
      std::remove_cv_t<P> value{};
      anch::sql::detail::readValue(result, index, value, column, name);
      setter(object, value);
    }});
    return *this;
  }

  template<anch::Described T>
  template<typename P, typename... C>
  RowMapper<T>&
  RowMapper<T>::registerField(const std::string& name, std::function<P(const T&)>, std::function<void(T&, const P&)> setter, C&&...) {
    return registerField(name, setter);
  }
  // Row mapper -

  // Row reader +
  template<anch::sql::Row T>
  RowReader<T>::RowReader(const ResultSet& result): _columns() {
    std::vector<std::string> names = result.columns();
    if constexpr (anch::Described<T>) {
      const anch::sql::RowMapper<T>& mapper = anch::sql::RowMapper<T>::instance();
      for(std::size_t i = 0 ; i < names.size() ; ++i) {
	const typename anch::sql::RowMapper<T>::Field* field = mapper.find(names[i]);
	if(field != nullptr) {
	  _columns.push_back(anch::sql::detail::RowColumn<T>{i, names[i], field});
	}
      }
    } else {
      if(names.empty()) {
	throw anch::sql::SqlException("result set has no column to read", true);
      }
      _columns.push_back(anch::sql::detail::RowColumn<T>{0, names[0]});
    }
  }

  template<anch::sql::Row T>
  void
  RowReader<T>::read(ResultSet& result, T& row) const {
    if constexpr (anch::Described<T>) {
      for(const anch::sql::detail::RowColumn<T>& column : _columns) {
	column.field->write(row, result, column.index, column.name);
      }
    } else {
      anch::sql::detail::readValue(result, _columns[0].index, row, _columns[0].name, std::string_view());
    }
  }

  template<anch::sql::Row T>
  T
  RowReader<T>::read(ResultSet& result) const {
    T row{};
    read(result, row);
    return row;
  }
  // Row reader -

  template<anch::sql::Row T>
  void
  readRow(ResultSet& result, T& row) {
    anch::sql::RowReader<T>(result).read(result, row);
  }

  template<anch::sql::Row T>
  T
  rowAs(ResultSet& result) {
    return anch::sql::RowReader<T>(result).read(result);
  }

}
