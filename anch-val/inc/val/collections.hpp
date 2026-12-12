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

#include "anch-val-export.hpp"

#include "val/checks.hpp"

#include <cstddef>
#include <string>
#include <tuple>
#include <type_traits>


namespace anch::val {

  /*!
   * \brief Minimum number of items constraint ( \c minItems )
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT MinItems {
    /*! Minimum number of items */
    std::size_t value;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param items the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::Collection V>
    bool check(const V& items, std::string& message) const;
  };

  /*!
   * \brief Maximum number of items constraint ( \c maxItems )
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT MaxItems {
    /*! Maximum number of items */
    std::size_t value;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param items the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::Collection V>
    bool check(const V& items, std::string& message) const;
  };

  /*!
   * \brief Minimum number of map entries constraint ( \c minProperties )
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT MinProperties {
    /*! Minimum number of entries */
    std::size_t value;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param map the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::MapLike V>
    bool check(const V& map, std::string& message) const;
  };

  /*!
   * \brief Maximum number of map entries constraint ( \c maxProperties )
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT MaxProperties {
    /*! Maximum number of entries */
    std::size_t value;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param map the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::MapLike V>
    bool check(const V& map, std::string& message) const;
  };

  /*!
   * \brief Unique items constraint ( \c uniqueItems )
   *
   * Items have to be comparable with \c == . When they are also totally ordered, duplicates are found by sorting
   * (\c O(n.log(n)) ), otherwise every pair of items is compared (\c O(n²) ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct ANCH_VAL_EXPORT UniqueItems {
    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param items the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::Collection V>
    requires std::equality_comparable<std::ranges::range_value_t<V>>
    bool check(const V& items, std::string& message) const;
  };

  /*! \ref UniqueItems constraint instance */
  inline constexpr anch::val::UniqueItems uniqueItems{};

  /*!
   * \brief Items constraints
   *
   * Constraints are checked on every item of a collection or every value of a map. Error path contains the item
   * index or the map key.
   *
   * \snippet{trimleft} anch-json/examples/fragments.cpp items
   *
   * \tparam C the items constraints types
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  template<typename... C>
  struct Items {
    /*! Items constraints */
    std::tuple<C...> constraints;

    /*!
     * Check every item
     *
     * \tparam V the container type
     * \tparam X the context type (see \ref anch::val::CheckContext )
     *
     * \param items the container
     * \param context the context (the violation path contains the item index or the map key)
     */
    template<typename V, typename X>
    void apply(const V& items, X& context) const;
  };

  // Constraints factories +

  /*!
   * \c minItems constraint
   *
   * \param count the minimum number of items
   *
   * \return the constraint
   *
   * \since 0.2
   */
  constexpr anch::val::MinItems minItems(std::size_t count);

  /*!
   * \c maxItems constraint
   *
   * \param count the maximum number of items
   *
   * \return the constraint
   *
   * \since 0.2
   */
  constexpr anch::val::MaxItems maxItems(std::size_t count);

  /*!
   * \c minProperties constraint (map entries)
   *
   * \param count the minimum number of entries
   *
   * \return the constraint
   *
   * \since 0.2
   */
  constexpr anch::val::MinProperties minProperties(std::size_t count);

  /*!
   * \c maxProperties constraint (map entries)
   *
   * \param count the maximum number of entries
   *
   * \return the constraint
   *
   * \since 0.2
   */
  constexpr anch::val::MaxProperties maxProperties(std::size_t count);

  /*!
   * Items constraints
   *
   * \tparam C the items constraints types
   *
   * \param constraints the constraints to check on every item
   *
   * \return the constraint
   *
   * \since 0.2
   */
  template<typename... C>
  anch::val::Items<std::decay_t<C>...> items(C&&... constraints);

  // Constraints factories -

}  // anch::val

#include "val/impl/collections.hpp"
