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

// Violations found by a validation (internal to anch-oas)

#include <concepts>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "oas/validator.hpp"

#include "oas/detail/validation/work.hpp"

namespace anch::oas::detail::validation {

  /*!
   * \brief Location of a value: field of an object or item of an array
   *
   * The locations of the values which contain it are on the stack: the path is only built for the violations.
   */
  struct Location {
    /*! Location of the object or of the array, \c nullptr for the root value */
    const Location* parent;

    /*! Name of the field, \c nullptr for an item */
    const std::string* name;

    /*! Index of the item */
    std::size_t index;
  };

  /*!
   * \brief Violations of a value
   */
  class Report {

    // Attributes +
  private:
    /*! Maximum size of the paths, in bytes: long names are repeated in each path */
    static constexpr std::size_t MAX_PATHS = 1024 * 1024;

    /*! Work of the validation */
    Work& _work;

    /*! Violations which are kept: the first ones */
    std::vector<anch::oas::Violation> _violations;

    /*! Number of violations */
    std::size_t _count;

    /*! Maximum number of violations: the next ones are not searched */
    std::size_t _max;

    /*! Maximum number of violations which are kept */
    std::size_t _kept;

    /*! Size of the paths */
    std::size_t _size;

    /*! Every part of the value has been checked */
    bool _complete;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Report constructor
     *
     * \param work the work of the validation
     * \param max the maximum number of violations: the next ones are not searched
     * \param kept the maximum number of violations which are kept: the next ones are only counted
     */
    Report(Work& work, std::size_t max, std::size_t kept) noexcept;
    // Constructors -

    // Accessors +
  public:
    /*!
     * Number of violations getter
     *
     * \return the number of violations
     */
    std::size_t
    count() const noexcept {
      return _count;
    }

    /*!
     * Check if there are enough violations
     *
     * \return \c true when no other violation has to be searched
     */
    bool
    full() const noexcept {
      return _count >= _max || _size > MAX_PATHS;
    }

    /*!
     * Violations getter
     *
     * \return the violations which have been kept
     */
    std::vector<anch::oas::Violation>&
    violations() noexcept {
      return _violations;
    }

    /*!
     * Check if the whole value has been checked
     *
     * \return \c false after \ref incomplete
     */
    bool
    complete() const noexcept {
      return _complete;
    }
    // Accessors -

    // Methods +
  public:
    /*!
     * Remember that a part of the value has not been checked. It has no effect when there are enough violations: the
     * other parts are not checked either.
     */
    void
    incomplete() noexcept {
      _complete = _complete && full();
    }

    /*!
     * Add a violation
     *
     * \tparam M the type of the function which writes the message
     *
     * \param location the location of the value, \c nullptr for the root value
     * \param keyword the name of the keyword
     * \param message the function which writes the message, called only when the violation is kept
     *
     * \throw Stopped the deadline is passed (the violation is in the report)
     */
    template<std::invocable M>
    void
    add(const Location* location, std::string_view keyword, M&& message) {
      ++_count;
      if(_violations.size() < _kept) {
	keep(location, keyword, std::invoke(std::forward<M>(message)));
      }
    }

  private:
    /*! Keep a violation */
    void keep(const Location* location, std::string_view keyword, std::string&& message);
    // Methods -

  };

}  // anch::oas::detail::validation
