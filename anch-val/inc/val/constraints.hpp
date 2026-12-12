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
#pragma once

#include "val/checks.hpp"
#include "val/collections.hpp"
#include "val/context.hpp"
#include "val/numbers.hpp"
#include "val/scalar.hpp"
#include "val/strings.hpp"

#include <concepts>
#include <functional>
#include <initializer_list>
#include <string>
#include <vector>


namespace anch::val {

  /*!
   * \brief Allowed values constraint ( \c enum )
   *
   * \tparam A the allowed values type
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  template<typename A>
  struct Allowed {
    /*! Allowed values */
    std::vector<A> values;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param value the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<typename V>
    requires std::equality_comparable_with<V, A>
    bool check(const V& value, std::string& message) const;
  };

  /*!
   * \brief Custom constraint
   *
   * \tparam V the value type
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  template<typename V>
  struct Custom {
    /*! Predicate: \c true when value is valid */
    std::function<bool(const V&)> predicate;

    /*! Error message */
    std::string message;

    /*!
     * Check value
     *
     * \param value the value
     * \param error the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    bool check(const V& value, std::string& error) const;
  };

  // Constraints factories +

  /*!
   * Allowed values constraint ( \c enum ). Character strings literals are stored as \c std::string .
   *
   * \tparam A the values type
   *
   * \param values the allowed values
   *
   * \return the constraint
   *
   * \since 0.2
   */
  template<typename A>
  auto allowed(std::initializer_list<A> values);

  /*!
   * Custom constraint
   *
   * \tparam V the value type
   *
   * \param predicate the predicate (\c true when value is valid)
   * \param message the error message
   *
   * \return the constraint
   *
   * \since 0.2
   */
  template<typename V>
  anch::val::Custom<V> custom(std::function<bool(const V&)> predicate, std::string message);

  // Constraints factories -

}  // anch::val

#include "val/impl/constraints.hpp"
