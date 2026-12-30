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

// Work of a validation (internal to anch-oas)

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <string_view>
#include <utility>

namespace anch::oas::detail::validation {

  /*!
   * \brief Raised when a validation reaches one of its limits: it stops there
   */
  struct Stopped {};

  /*!
   * \brief Value given to a variable until the end of a block, even when the validation is stopped
   *
   * \tparam T the type of the variable
   */
  template<typename T>
  class Temporary {

    // Attributes +
  private:
    /*! Variable */
    T& _variable;

    /*! Previous value */
    const T _previous;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Temporary constructor
     *
     * \param variable the variable
     * \param value its new value
     */
    Temporary(T& variable, T value) noexcept: _variable(variable), _previous(std::exchange(variable, value)) {
      // Nothing to do
    }

    Temporary(const Temporary& other) = delete;
    Temporary(Temporary&& other) = delete;
    // Constructors -

    // Destructor +
  public:
    /*! Give its previous value back to the variable */
    ~Temporary() {
      _variable = _previous;
    }
    // Destructor -

  };

  /*!
   * \brief Work done by a validation, which is stopped after its deadline
   *
   * Descriptions and values can be made to last for hours: each loop whose length depends on them is counted, and the clock
   * is read from time to time.
   */
  class Work {

    // Attributes +
  private:
    /*! Number of units between two readings of the clock: a unit is a few nanoseconds */
    static constexpr std::size_t PERIOD = 4096;

    /*! Deadline */
    std::chrono::steady_clock::time_point _deadline;

    /*! Units before the next reading of the clock */
    std::size_t _left;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Work constructor
     *
     * \param duration the maximum duration
     */
    explicit
    Work(std::chrono::milliseconds duration): _deadline(std::chrono::steady_clock::now()), _left(PERIOD) {
      const auto longest = std::chrono::steady_clock::time_point::max() - _deadline;
      _deadline += std::clamp(duration, std::chrono::milliseconds(0), std::chrono::duration_cast<std::chrono::milliseconds>(longest));
    }
    // Constructors -

    // Accessors +
  public:
    /*!
     * Deadline getter
     *
     * \return the deadline
     */
    std::chrono::steady_clock::time_point
    deadline() const noexcept {
      return _deadline;
    }
    // Accessors -

    // Methods +
  public:
    /*!
     * Count work, before doing it
     *
     * \param units the number of units: iterations of a loop
     *
     * \throw Stopped the deadline is passed
     */
    void
    add(std::size_t units = 1) {
      if(units < _left) {
	_left -= units;
	return;
      }
      _left = 0; // after the deadline, the next work is refused too
      if(std::chrono::steady_clock::now() > _deadline) {
	throw Stopped();
      }
      _left = PERIOD;
    }

    /*!
     * Count the reading of a text, before doing it
     *
     * \param text the text
     *
     * \throw Stopped the deadline is passed
     */
    void
    read(std::string_view text) {
      add(1 + text.size() / 16);
    }
    // Methods -

  };

}  // anch::oas::detail::validation
