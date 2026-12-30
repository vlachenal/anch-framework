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

// Validation of a value (internal to anch-oas)

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "json/value.hpp"
#include "oas/validator.hpp"
#include "val/regex.hpp"

#include "oas/detail/validation/document.hpp"
#include "oas/detail/validation/keywords.hpp"
#include "oas/detail/validation/report.hpp"
#include "oas/detail/validation/values.hpp"
#include "oas/detail/validation/work.hpp"

namespace anch::oas::detail::validation {

  /*!
   * \brief Verdict of a schema on a value: the greatest one of its keywords
   */
  enum class Verdict : uint8_t {
    /*! Value accepted */
    VALID,

    /*! Value which may be refused by a part of the schema which is ignored: reference to another document, unknown type or
     * format, malformed keyword. It is accepted, but \c not and \c oneOf do not refuse it because of this schema. */
    IGNORED,

    /*! Value which may be refused by a part of the schema which has not been checked: pattern which is not supported,
     * too many schemas inside one another. The validation is not complete. */
    UNKNOWN,

    /*! Value refused */
    INVALID
  };

  /*!
   * \brief Description of a field or of an item by the schemas of its container: \c unevaluatedProperties and
   * \c unevaluatedItems apply to the others
   */
  enum class Mark : uint8_t {
    /*! Not described */
    NO,

    /*! Described by a schema which has not been completely checked: it may refuse the value, or not apply */
    MAYBE,

    /*! Described */
    YES
  };

  /*! Descriptions of the fields of an object, or of the items of an array */
  using Marks = std::vector<Mark>;

  /*!
   * \brief Value to check, and what has to be known about it
   */
  struct Target {
    /*! Value */
    const anch::json::Value& value;

    /*! Location, \c nullptr for the root value */
    const Location* location;

    /*! Violations to complete, \c nullptr when only the verdict is needed */
    Report* report;

    /*! Fields or items which are described, to complete ; \c nullptr when they are not needed */
    Marks* marks;
  };

  /*!
   * \brief Verdict of several keywords on the same value
   */
  class Result {

    // Attributes +
  private:
    /*! Value */
    const Target& _target;

    /*! Verdict of the keywords already checked */
    Verdict _verdict;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Result constructor
     *
     * \param target the value
     */
    explicit
    Result(const Target& target) noexcept: _target(target), _verdict(Verdict::VALID) {
      // Nothing to do
    }
    // Constructors -

    // Accessors +
  public:
    /*!
     * Value getter
     *
     * \return the value and what has to be known about it
     */
    const Target&
    target() const noexcept {
      return _target;
    }

    /*!
     * Verdict getter
     *
     * \return the verdict
     */
    Verdict
    verdict() const noexcept {
      return _verdict;
    }

    /*!
     * Check if the next keywords are useless
     *
     * \return \c true when there are enough violations, or when the value is refused and only the verdict is needed
     */
    bool
    done() const noexcept {
      return (_target.report != nullptr) ? _target.report->full() : _verdict == Verdict::INVALID;
    }
    // Accessors -

    // Methods +
  public:
    /*!
     * Add the verdict of a keyword or of a schema
     *
     * \param verdict the verdict (its violations are already in the report)
     */
    void
    add(Verdict verdict) noexcept {
      if(verdict == Verdict::UNKNOWN && _target.report != nullptr) {
	_target.report->incomplete();
      }
      _verdict = std::max(_verdict, verdict);
    }

    /*!
     * Refuse the value
     *
     * \tparam M the type of the function which writes the message
     *
     * \param keyword the name of the keyword which refuses it
     * \param message the function which writes the message, called only when it is needed
     */
    template<std::invocable M>
    void
    refuse(std::string_view keyword, M&& message) {
      _verdict = Verdict::INVALID;
      if(_target.report != nullptr) {
	_target.report->add(_target.location, keyword, std::forward<M>(message));
      }
    }

    /*!
     * Refuse the value
     *
     * \tparam M the type of the function which writes the message
     *
     * \param keyword the keyword which refuses it
     * \param message the function which writes the message, called only when it is needed
     */
    template<std::invocable M>
    void
    refuse(Keyword keyword, M&& message) {
      refuse(nameOf(keyword), std::forward<M>(message));
    }
    // Methods -

  };

  /*!
   * \brief Validation of a value: limits, and schemas which are being applied
   *
   * The schemas are applied to the value, then to its fields or to its items, by recursion. \ref Stopped is raised when a
   * limit is reached.
   */
  class Evaluation {

    // Types +
  private:
    /*!
     * \brief Schema which is being applied to a value
     */
    struct Scope {
      /*! Schema */
      const anch::json::Value* schema;

      /*! Value */
      const anch::json::Value* value;

      /*! Number of options which contain it */
      std::size_t options;

      /*! Schema which contains it, \c nullptr when it is applied to another value */
      const Scope* parent;
    };

    /*!
     * \brief Pattern used by the validation
     */
    struct RecentPattern {
      /*! Text in the schema, \c nullptr when there is none */
      const std::string* text = nullptr;

      /*! Regular expression, empty when the pattern is refused */
      std::optional<anch::val::Regex> regex = {};
    };
    // Types -

    // Attributes +
  private:
    /*! Document */
    Document& _document;

    /*! Keyword of the fields which are not sent: \c readOnly or \c writeOnly ; empty when the direction is unknown */
    std::string_view _unsent;

    /*! Work done */
    Work _work;

    /*! Schema which is being applied, \c nullptr before the first one */
    const Scope* _scope;

    /*! Number of schemas which are being applied, inside one another */
    std::size_t _depth;

    /*! Number of options which are being checked, inside one another */
    std::size_t _options;

    /*! Number of schemas applied */
    std::size_t _schemas;

    /*! Number of marks */
    std::size_t _marks;

    /*! Last patterns found in the document, whose patterns are shared by the threads: a lock for each string would be slow */
    std::array<RecentPattern, 16> _patterns;

    /*! Index of the oldest pattern */
    std::size_t _oldestPattern;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Evaluation constructor
     *
     * \param document the document
     * \param direction the direction in which the value is sent
     * \param work the work already done
     */
    Evaluation(Document& document, anch::oas::Direction direction, const Work& work);

    Evaluation(const Evaluation& other) = delete;
    Evaluation(Evaluation&& other) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Validate a value
     *
     * \param schema the schema
     * \param value the value
     *
     * \return the violations
     */
    anch::oas::Validation validate(const anch::json::Value& schema, const anch::json::Value& value);

  private:
    // Schemas (evaluation.cpp) +
    /*! Apply a schema */
    Verdict apply(const anch::json::Value& schema, const Target& target);

    /*! Apply a schema which may refuse the value ( \c anyOf , \c not , ...): only its verdict is needed. The fields and
     * the items that it describes are marked when it accepts the value, with \p mark at most. */
    Verdict option(const anch::json::Value& schema, const Target& target, Mark mark = Mark::YES);

    /*! Apply a schema which may not concern the value: it does not refuse it with certainty */
    Verdict perhaps(const anch::json::Value& schema, const Target& target);

    /*! Apply the schema of the fields or of the items which are not described */
    Verdict others(Keyword keyword, const anch::json::Value& schema, const Target& target);

    /*! Apply the schema of a reference */
    Verdict reference(const std::string& reference, const Target& target);

    /*! Check the keywords of a schema */
    void check(const Keywords& keywords, Result& result);

    /*! Check \c unevaluatedProperties or \c unevaluatedItems */
    void unevaluated(Keyword keyword, const anch::json::Value& schema, Result& result);

    /*! Add marks to the ones in use, whose number is limited, and get their total number */
    std::size_t reserve(std::size_t marks);

    /*! Mark a field or an item */
    void mark(const Target& target, std::size_t index, Mark mark) const noexcept;

    /*! Mark all the fields or all the items */
    void markAll(const Target& target, Mark mark);
    // Schemas (evaluation.cpp) -

    // Scalars (scalars.cpp) +
    /*! Check \c type */
    void type(const anch::json::Value& types, Result& result);

    /*! Check \c enum and \c const */
    void accepted(const Keywords& keywords, Result& result);

    /*! Check the keywords of a string */
    void string(const Keywords& keywords, const std::string& text, Result& result);

    /*! Check \c format */
    void format(const std::string& name, const std::string& text, Result& result);

    /*! Check the keywords of a number */
    void number(const Keywords& keywords, const anch::json::Number& number, Result& result);

    /*! Check a minimum and a maximum size: \c minLength and \c maxLength , ... */
    void size(const Keywords& keywords, Keyword min, Keyword max, std::size_t size, std::string_view name, Result& result);

    /*! Get a size, no value when the keyword is absent or when its value is not a size */
    std::optional<std::size_t> limit(const Keywords& keywords, Keyword keyword, Result& result);

    /*! Search a pattern in a text */
    Verdict search(const std::string& pattern, const std::string& text);

    /*! Get a compiled pattern, empty when it is refused */
    const std::optional<anch::val::Regex>& pattern(const std::string& text);
    // Scalars (scalars.cpp) -

    // Arrays and objects (containers.cpp) +
    /*! Check the keywords of an array */
    void array(const Keywords& keywords, const anch::json::Array& items, Result& result);

    /*! Check \c uniqueItems */
    void unique(const anch::json::Array& items, Result& result);

    /*! Check \c contains , \c minContains and \c maxContains */
    void contains(const Keywords& keywords, const anch::json::Array& items, Result& result);

    /*! Check the keywords of an object */
    void object(const Keywords& keywords, const anch::json::Object& object, Result& result);

    /*! Check \c required , or the names required with the field \p source by \c dependentRequired */
    void required(const anch::json::Array& names, const std::string* source, const anch::json::Object& object, Result& result);

    /*! Check \c properties , \c patternProperties , \c additionalProperties and \c propertyNames */
    void fields(const Keywords& keywords, const anch::json::Object& object, Result& result);

    /*! Check a field with \c patternProperties , and know if it is described */
    Mark patterns(const anch::json::Object& patterns, const std::string& name, const Target& field, Result& result);

    /*! Check \c propertyNames */
    void name(const anch::json::Value& schema, const std::string& name, const Target& field, Result& result);

    /*! Check if a required field is not sent in the direction of the value */
    bool unsent(const std::string& name);

    /*! Search in schemas and in the ones that they always apply to the same value: references and \c allOf */
    template<std::predicate<const anch::json::Object&> P>
    bool anySchema(std::vector<const anch::json::Value*> schemas, P&& predicate);
    // Arrays and objects (containers.cpp) -

    // Choices (choices.cpp) +
    /*! Check \c allOf , \c anyOf , \c oneOf , \c not and \c if */
    void choices(const Keywords& keywords, Result& result);

    /*! Check \c anyOf , or \c oneOf with a \c discriminator */
    void anyOf(Keyword keyword, const anch::json::Array& schemas, Result& result);

    /*! Check \c oneOf without \c discriminator */
    void oneOf(const anch::json::Array& schemas, Result& result);

    /*! Check \c not */
    void negation(const anch::json::Value& schema, Result& result);

    /*! Check \c if , \c then and \c else */
    void condition(const Keywords& keywords, Result& result);

    /*! Refuse a value which is accepted by none of the schemas of a choice: the message explains the closest one */
    void refuseAll(Keyword keyword, const anch::json::Array& schemas, Result& result);

    /*! Get the first violation of the closest schema of a choice, the one which has the fewest violations */
    std::string closest(const anch::json::Array& schemas, const Target& target);
    // Choices (choices.cpp) -
    // Methods -

  };

}  // anch::oas::detail::validation
