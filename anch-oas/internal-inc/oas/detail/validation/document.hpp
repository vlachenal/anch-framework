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

// Document of a validator: references and compiled patterns (internal to anch-oas)

#include <cstddef>
#include <list>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "json/value.hpp"
#include "oas/validator.hpp"
#include "val/regex.hpp"

#include "oas/detail/validation/work.hpp"

namespace anch::oas::detail::validation {

  /*!
   * \brief Document of a validator, shared by its validations
   *
   * The document is never modified. The patterns are compiled when they are needed, and kept for the next validations.
   */
  class Document {

    // Attributes +
  private:
    /*!
     * \brief Compiled pattern
     */
    struct Pattern {
      /*! Text of the pattern */
      std::string text;

      /*! Regular expression, empty when the pattern is refused */
      std::optional<anch::val::Regex> regex;

      /*! Memory used by the pattern */
      std::size_t memory;
    };

    /*! Document */
    const anch::json::Value _root;

    /*! Options */
    const anch::oas::ValidatorOptions _options;

    /*! Protection of the patterns */
    std::mutex _mutex;

    /*! Patterns, from the most recently used one */
    std::list<Pattern> _patterns;

    /*! Patterns by text. Hostile patterns can have the same hash: a tree is always fast. */
    std::map<std::string_view, std::list<Pattern>::iterator> _patternsByText;

    /*! Memory used by the patterns */
    std::size_t _patternsMemory;

    /*! Schemas which have a name ( \c $anchor , \c $dynamicAnchor ) are searched once */
    std::once_flag _anchorsSearch;

    /*! Schemas by name */
    std::map<std::string_view, const anch::json::Value*> _anchors;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Document constructor
     *
     * \param root the document
     * \param options the options of the validator
     */
    Document(anch::json::Value&& root, anch::oas::ValidatorOptions&& options);

    Document(const Document& other) = delete;
    Document(Document&& other) = delete;
    // Constructors -

    // Accessors +
  public:
    /*!
     * Document getter
     *
     * \return the document
     */
    const anch::json::Value&
    root() const noexcept {
      return _root;
    }

    /*!
     * Options getter
     *
     * \return the options of the validator
     */
    const anch::oas::ValidatorOptions&
    options() const noexcept {
      return _options;
    }
    // Accessors -

    // Methods +
  public:
    /*!
     * Find the value of a reference
     *
     * \param reference the reference: <tt>#/components/schemas/Pet</tt> , or \c #pet for the name of a schema
     *
     * \return the value, \c nullptr when it does not exist or when it is in another document
     */
    const anch::json::Value* resolve(std::string_view reference);

    /*!
     * Compile a pattern, or find it when it is already compiled
     *
     * \param text the text of the pattern
     * \param work the work of the validation
     *
     * \return the regular expression, empty when the pattern is refused
     *
     * \throw Stopped the deadline is passed
     */
    std::optional<anch::val::Regex> pattern(const std::string& text, Work& work);

  private:
    /*! Find the schemas which have a name */
    void findAnchors();
    // Methods -

  };

}  // anch::oas::detail::validation
