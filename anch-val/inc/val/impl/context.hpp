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

#include <utility>


namespace anch::val {

  /*!
   * \brief Constraints checked by a validation: every constraint is checked and violations are collected
   */
  template<>
  struct CheckContext<anch::val::ValidationContext> {

    /*!
     * Constraints are always checked by a validation
     *
     * \return \c true
     */
    static bool
    enabled(const anch::val::ValidationContext&) noexcept {
      return true;
    }

    /*!
     * Add violation (validation goes on)
     *
     * \param context the validation context
     * \param message the violation message
     */
    static void
    violation(anch::val::ValidationContext& context, const std::string& message) {
      context.add(message);
    }

    /*!
     * Check map value
     *
     * \param context the validation context
     * \param key the map key
     * \param check the check function
     */
    template<typename F>
    static void
    item(anch::val::ValidationContext& context, std::string_view key, F&& check) {
      context.enter(key);
      std::forward<F>(check)();
      context.leave();
    }

    /*!
     * Check collection item
     *
     * \param context the validation context
     * \param index the item index
     * \param check the check function
     */
    template<typename F>
    static void
    item(anch::val::ValidationContext& context, std::size_t index, F&& check) {
      context.enter(index);
      std::forward<F>(check)();
      context.leave();
    }

  };

  inline
  void
  ValidationContext::enter(std::string_view field) {
    _path.emplace_back(std::string(field));
  }

  inline
  void
  ValidationContext::enter(std::size_t index) {
    _path.emplace_back(index);
  }

  inline
  void
  ValidationContext::leave() {
    _path.pop_back();
  }

  inline
  void
  ValidationContext::add(const std::string& message) {
    _violations.push_back(anch::val::Violation{anch::val::Path(_path), message});
  }

  inline
  std::vector<anch::val::Violation>&
  ValidationContext::violations() {
    return _violations;
  }

}  // anch::val
