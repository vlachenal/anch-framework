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


namespace anch::val {

  /*!
   * \brief Minimum value constraint ( \c minimum and \c exclusiveMinimum )
   *
   * Integers are compared without conversion ( \c std::cmp_less ), floating point numbers as \c long \c double .
   *
   * \tparam N the bound type
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  template<anch::val::Number N>
  struct Minimum {
    /*! Minimum value */
    N value;

    /*! Value has to be greater than minimum (instead of greater or equal) */
    bool exclusive = false;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param number the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::Number V>
    bool check(const V& number, std::string& message) const;
  };

  /*!
   * \brief Maximum value constraint ( \c maximum and \c exclusiveMaximum )
   *
   * Integers are compared without conversion ( \c std::cmp_less ), floating point numbers as \c long \c double .
   *
   * \tparam N the bound type
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  template<anch::val::Number N>
  struct Maximum {
    /*! Maximum value */
    N value;

    /*! Value has to be lower than maximum (instead of lower or equal) */
    bool exclusive = false;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param number the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::Number V>
    bool check(const V& number, std::string& message) const;
  };

  /*!
   * \brief Multiple of constraint ( \c multipleOf )
   *
   * Integers are checked exactly. With floating point numbers, the quotient has to be an integer with a relative
   * tolerance ( \c 0.3 is a multiple of \c 0.1 ).
   *
   * \tparam N the divisor type
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  template<anch::val::Number N>
  struct MultipleOf {
    /*! Divisor (strictly positive) */
    N value;

    /*!
     * Check value
     *
     * \tparam V the value type
     *
     * \param number the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<anch::val::Number V>
    bool check(const V& number, std::string& message) const;
  };

  /*!
   * \brief Maximum number of digits constraint (XSD \c totalDigits facet)
   *
   * Digits are counted on the decimal value: leading zeros of the integer part and trailing zeros of the fraction
   * part are not counted. Floating point numbers are counted on their shortest decimal representation
   * ( \c std::to_chars ). Strings have to be decimals ( <tt>[+-]?[0-9]*(.[0-9]*)?</tt> with at least one digit, as
   * \c xs:decimal ).
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct ANCH_VAL_EXPORT TotalDigits {
    /*! Maximum number of digits */
    std::size_t value;

    /*!
     * Check value
     *
     * \tparam V the value type (number or decimal string)
     *
     * \param decimal the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<typename V>
    requires (anch::val::Number<V> || anch::val::StringLike<V>)
    bool check(const V& decimal, std::string& message) const;
  };

  /*!
   * \brief Maximum number of fraction digits constraint (XSD \c fractionDigits facet)
   *
   * Digits are counted as \ref TotalDigits does (trailing zeros are not counted): integers have no fraction digit.
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  struct ANCH_VAL_EXPORT FractionDigits {
    /*! Maximum number of fraction digits */
    std::size_t value;

    /*!
     * Check value
     *
     * \tparam V the value type (number or decimal string)
     *
     * \param decimal the value
     * \param message the error message (set when value is invalid)
     *
     * \return \c true when value is valid
     */
    template<typename V>
    requires (anch::val::Number<V> || anch::val::StringLike<V>)
    bool check(const V& decimal, std::string& message) const;
  };

  // Constraints factories +

  /*!
   * \c minimum constraint
   *
   * \tparam N the bound type
   *
   * \param value the minimum value
   * \param exclusive value has to be greater than \c value
   *
   * \return the constraint
   *
   * \since 0.2
   */
  template<anch::val::Number N>
  constexpr anch::val::Minimum<N> minimum(N value, bool exclusive = false);

  /*!
   * \c exclusiveMinimum constraint: value has to be greater than bound
   *
   * \tparam N the bound type
   *
   * \param value the bound
   *
   * \return the constraint
   *
   * \since 0.2
   */
  template<anch::val::Number N>
  constexpr anch::val::Minimum<N> exclusiveMinimum(N value);

  /*!
   * \c maximum constraint
   *
   * \tparam N the bound type
   *
   * \param value the maximum value
   * \param exclusive value has to be lower than \c value
   *
   * \return the constraint
   *
   * \since 0.2
   */
  template<anch::val::Number N>
  constexpr anch::val::Maximum<N> maximum(N value, bool exclusive = false);

  /*!
   * \c exclusiveMaximum constraint: value has to be lower than bound
   *
   * \tparam N the bound type
   *
   * \param value the bound
   *
   * \return the constraint
   *
   * \since 0.2
   */
  template<anch::val::Number N>
  constexpr anch::val::Maximum<N> exclusiveMaximum(N value);

  /*!
   * \c multipleOf constraint
   *
   * \tparam N the divisor type
   *
   * \param value the divisor
   *
   * \return the constraint
   *
   * \throw std::invalid_argument divisor is not strictly positive
   *
   * \since 0.2
   */
  template<anch::val::Number N>
  anch::val::MultipleOf<N> multipleOf(N value);

  /*!
   * XSD \c totalDigits facet
   *
   * \param digits the maximum number of digits
   *
   * \return the constraint
   *
   * \since 0.3
   */
  constexpr anch::val::TotalDigits totalDigits(std::size_t digits);

  /*!
   * XSD \c fractionDigits facet
   *
   * \param digits the maximum number of fraction digits
   *
   * \return the constraint
   *
   * \since 0.3
   */
  constexpr anch::val::FractionDigits fractionDigits(std::size_t digits);

  // Constraints factories -

}  // anch::val

#include "val/impl/numbers.hpp"
