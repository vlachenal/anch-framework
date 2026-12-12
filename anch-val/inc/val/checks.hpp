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

#include "mapping.hpp"
#include "val/context.hpp"
#include "val/scalar.hpp"

#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>


namespace anch::val {

  // Items constraint early declaration
  template<typename... C>
  struct Items;

  /*!
   * \brief Required field constraint
   *
   * The field has to be present (checked by the format: anch-json raises \c anch::json::MappingError with
   * \c MISSING_FIELD error code).\n
   * A \c null value is accepted only when the field can hold it ( \c std::optional , \c std::shared_ptr ,
   * \c std::unique_ptr or pointer): otherwise the format reports a constraint violation ( anch-json:
   * \c CONSTRAINT_VIOLATION error code).
   *
   * \snippet{trimleft} anch-json/examples/fragments.cpp required
   *
   * \author Vincent Lachenal
   *
   * \since 0.2
   */
  struct Required {};

  /*! \ref Required constraint instance */
  inline constexpr anch::val::Required required{};

}  // anch::val

namespace anch::val::detail {

  /*! Type can hold \c null value (default: \c false ) */
  template<typename P>
  struct IsNullable: std::is_pointer<P> {};

  /*! \c std::optional can hold \c null value */
  template<typename P>
  struct IsNullable<std::optional<P>>: std::true_type {};

  /*! \c std::shared_ptr can hold \c null value */
  template<typename P>
  struct IsNullable<std::shared_ptr<P>>: std::true_type {};

  /*! \c std::unique_ptr can hold \c null value */
  template<typename P, typename D>
  struct IsNullable<std::unique_ptr<P,D>>: std::true_type {};

  /*! Value type (default: the type itself) */
  template<typename P>
  struct UnwrapType {
    /*! Value type */
    using type = P;
  };

  /*! \c std::optional value type */
  template<typename P>
  struct UnwrapType<std::optional<P>> {
    /*! Value type */
    using type = P;
  };

  /*! \c std::shared_ptr value type */
  template<typename P>
  struct UnwrapType<std::shared_ptr<P>> {
    /*! Value type */
    using type = P;
  };

  /*! \c std::unique_ptr value type */
  template<typename P, typename D>
  struct UnwrapType<std::unique_ptr<P,D>> {
    /*! Value type */
    using type = P;
  };

  /*! Pointer value type */
  template<typename P>
  struct UnwrapType<P*> {
    /*! Value type */
    using type = P;
  };

  /*! Value type of nullable type ( \c std::optional , smart pointer or pointer), the type itself otherwise */
  template<typename P>
  using Unwrap = typename UnwrapType<std::remove_cvref_t<P>>::type;

  /*! Constraint \c C can check value of type \c V (constraint has a <tt>bool check(const V&, std::string&) const</tt> method) */
  template<typename C, typename V>
  struct IsValueConstraint: std::bool_constant<requires(const C& constraint, const V& value, std::string& message) {
      { constraint.check(value, message) } -> std::same_as<bool>;
    }> {};

  /*!
   * Check if items constraints can be applied to container items
   *
   * \tparam V the container type
   * \tparam C the items constraints types
   *
   * \return \c true when \c V is a container and every constraint can check its items
   */
  template<typename V, typename... C>
  constexpr bool itemsApplicable() {
    if constexpr (anch::val::MapLike<V>) {
      return (IsValueConstraint<C, Unwrap<typename V::mapped_type>>::value && ...);
    } else if constexpr (anch::val::Collection<V>) {
      return (IsValueConstraint<C, Unwrap<std::ranges::range_value_t<V>>>::value && ...);
    } else {
      return false;
    }
  }

  /*! \ref anch::val::Items constraint can check container items */
  template<typename... C, typename V>
  struct IsValueConstraint<anch::val::Items<C...>, V>: std::bool_constant<itemsApplicable<V, C...>()> {};

  /*!
   * Check value format with the registered validator
   *
   * \param name the format name
   * \param value the value
   *
   * \return \c false when the format is known and the value is invalid, \c true otherwise
   */
  ANCH_VAL_EXPORT bool matchesFormat(const std::string& name, std::string_view value);

  /*!
   * Number of Unicode code points in UTF-8 string (JSON Schema string length)
   *
   * \param str the string
   *
   * \return the number of code points
   */
  ANCH_VAL_EXPORT std::size_t codePoints(std::string_view str);

  /*!
   * Count digits of a decimal ( <tt>[+-]?[0-9]*(.[0-9]*)?</tt> with at least one digit): leading zeros of the integer
   * part and trailing zeros of the fraction part are not counted (\c 0 has one digit)
   *
   * \param decimal the decimal
   *
   * \return the number of digits and of fraction digits, empty when the value is not a decimal
   */
  ANCH_VAL_EXPORT std::optional<std::pair<std::size_t, std::size_t>> decimalDigits(std::string_view decimal);

  /*!
   * Decimal representation of a value: string as is, integer, or shortest decimal representation of a floating point
   * number ( \c std::to_chars , fixed notation)
   *
   * \tparam V the value type
   *
   * \param value the value
   *
   * \return the representation, empty for infinite and NaN values
   */
  template<typename V>
  std::string decimalOf(const V& value);

  /*!
   * Format value for error message: quoted string, number, or empty string when value can not be formatted
   *
   * \tparam V the value type
   *
   * \param value the value
   *
   * \return the formatted value
   */
  template<typename V>
  std::string formatValue(const V& value);

  /*!
   * Check one constraint on value. \c null values ( \c std::optional , smart pointers and pointers) are not checked.
   *
   * \tparam C the constraint type
   * \tparam P the value type
   * \tparam X the context type (see \ref anch::val::CheckContext )
   *
   * \param constraint the constraint
   * \param value the value
   * \param context the context
   */
  template<typename C, typename P, typename X>
  void applyConstraint(const C& constraint, const P& value, X& context);

  /*!
   * Check field value constraints ( \ref anch::val::Required is ignored, it is checked by the format). Constraints
   * are not checked when the context disables them ( \ref anch::val::CheckContext::enabled ).
   *
   * \tparam P the value type
   * \tparam X the context type (see \ref anch::val::CheckContext )
   * \tparam C the constraints types
   *
   * \param value the value
   * \param context the context
   * \param constraints the constraints
   */
  template<typename P, typename X, typename... C>
  void checkConstraints(const P& value, X& context, const C&... constraints);

}  // anch::val::detail

namespace anch::val {

  /*!
   * Value constraint which can check value of type \c V
   *
   * \tparam C the constraint type
   * \tparam V the value type
   *
   * \since 0.2
   */
  template<typename C, typename V>
  concept ValueConstraint = anch::val::detail::IsValueConstraint<std::remove_cvref_t<C>, V>::value;

  /*!
   * Field constraint which can be given to \c ObjectMapper::registerField for field of type \c P :
   * \ref anch::val::Required , value constraint which can check the value type ( \c std::optional and pointers are
   * unwrapped), or field option of a format ( \c anch::FieldOption , not checked)
   *
   * \tparam C the constraint type
   * \tparam P the field type
   *
   * \since 0.2
   */
  template<typename C, typename P>
  concept FieldConstraint = std::same_as<std::remove_cvref_t<C>, anch::val::Required>
    || anch::val::ValueConstraint<C, anch::val::detail::Unwrap<P>>
    || anch::FieldOption<C>;

  /*!
   * Check if constraints contain \ref Required
   *
   * \tparam C the constraints types
   *
   * \return \c true when one of the constraints is \ref Required
   *
   * \since 0.2
   */
  template<typename... C>
  constexpr bool isRequired() {
    return (std::same_as<std::remove_cvref_t<C>, anch::val::Required> || ...);
  }

  /*!
   * Check if constraints contain value constraints (other than \ref anch::val::Required and field options)
   *
   * \tparam C the constraints types
   *
   * \return \c true when one of the constraints is not \ref anch::val::Required
   *
   * \since 0.2
   */
  template<typename... C>
  constexpr bool hasValueConstraints() {
    return ((!std::same_as<std::remove_cvref_t<C>, anch::val::Required> && !anch::FieldOption<C>) || ...);
  }

  /*!
   * Check if type can hold \c null value: \c std::optional , \c std::shared_ptr , \c std::unique_ptr or pointer
   *
   * \tparam P the type
   *
   * \return \c true when type can hold \c null value
   *
   * \since 0.2
   */
  template<typename P>
  constexpr bool isNullable() {
    return anch::val::detail::IsNullable<std::remove_cvref_t<P>>::value;
  }

}  // anch::val

#include "val/impl/checks.hpp"
