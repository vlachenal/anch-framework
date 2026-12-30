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
// Keywords of any value, of the strings and of the numbers
#include "oas/detail/validation/evaluation.hpp"

#include <compare>
#include <limits>
#include <optional>
#include <ranges>

#include "val/regex.hpp"
#include "val/strings.hpp"

using anch::json::Array;
using anch::json::Number;
using anch::json::Value;
using anch::oas::detail::validation::Evaluation;
using anch::oas::detail::validation::Verdict;


// Any value +
void
Evaluation::type(const Value& types, Result& result) {
  const Value& value = result.target().value;
  if(value.number() != nullptr) {
    _work.read(value.number()->text());
  }
  const std::string_view type = typeOf(value);
  const auto check = [type](const Value& name) {
    const std::optional<bool> same = (name.text() != nullptr) ? isType(type, *name.text()) : std::nullopt;
    return !same ? Verdict::IGNORED : *same ? Verdict::VALID : Verdict::INVALID;
  };
  Verdict verdict = Verdict::INVALID;
  if(const Array* const names = types.array()) { // OpenAPI 3.1: one of them
    verdict = names->empty() ? Verdict::IGNORED : Verdict::INVALID;
    for(std::size_t i = 0 ; i < names->size() && verdict != Verdict::VALID ; ++i) {
      _work.add();
      verdict = std::min(verdict, check((*names)[i]));
    }
  } else {
    verdict = check(types);
  }
  if(verdict != Verdict::INVALID) {
    result.add(verdict);
    return;
  }
  result.refuse(Keyword::TYPE, [type, &types]() {
    const auto write = [](const Value& name) { return *name.text(); };
    return std::string("Type ").append(type).append(" is not ") + ((types.array() != nullptr) ? join(*types.array(), " or ", write) : write(types));
  });
}

void
Evaluation::accepted(const Keywords& keywords, Result& result) {
  const Value& value = result.target().value;
  if(const Array* const values = keywords.array(Keyword::ENUM)) {
    if(std::ranges::none_of(*values, [this, &value](const Value& accepted) { return equal(accepted, value, _work); })) {
      result.refuse(Keyword::ENUM, [&value, values]() {
	return "Value " + describe(value) + " is not allowed (enum: " + join(*values, ", ", &describe) + ')';
      });
    }
  }
  if(const Value* const expected = keywords.find(Keyword::CONST) ; expected != nullptr && !result.done()) {
    if(!equal(*expected, value, _work)) {
      result.refuse(Keyword::CONST, [&value, expected]() { return "Value " + describe(value) + " is not const " + describe(*expected); });
    }
  }
}

void
Evaluation::size(const Keywords& keywords, Keyword min, Keyword max, std::size_t size, std::string_view name, Result& result) {
  const auto message = [&keywords, size, name](std::string_view comparison, Keyword keyword) {
    return std::string(name).append(" ").append(std::to_string(size)).append(comparison).append(nameOf(keyword)).append(" ")
      .append(shorten(keywords.number(keyword)->text()));
  };
  if(const std::optional<std::size_t> expected = limit(keywords, min, result) ; expected && size < *expected) {
    result.refuse(min, [&message, min]() { return message(" is lower than ", min); });
  }
  if(const std::optional<std::size_t> expected = limit(keywords, max, result) ; expected && size > *expected) {
    result.refuse(max, [&message, max]() { return message(" is greater than ", max); });
  }
}

std::optional<std::size_t>
Evaluation::limit(const Keywords& keywords, Keyword keyword, Result& result) {
  const Number* const number = keywords.number(keyword);
  if(number == nullptr) {
    return std::nullopt;
  }
  _work.read(number->text());
  if(!number->isInteger() || *number < 0) {
    result.add(Verdict::IGNORED);
    return std::nullopt;
  }
  return number->to<std::size_t>().value_or(std::numeric_limits<std::size_t>::max());
}
// Any value -

// Strings +
void
Evaluation::string(const Keywords& keywords, const std::string& text, Result& result) {
  if(keywords.find(Keyword::MIN_LENGTH) != nullptr || keywords.find(Keyword::MAX_LENGTH) != nullptr) {
    _work.read(text);
    const auto characters = std::ranges::count_if(text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; });
    size(keywords, Keyword::MIN_LENGTH, Keyword::MAX_LENGTH, static_cast<std::size_t>(characters), "Length", result);
  }
  if(const std::string* const pattern = keywords.text(Keyword::PATTERN) ; pattern != nullptr && !result.done()) {
    const Verdict verdict = search(*pattern, text);
    if(verdict == Verdict::INVALID) {
      result.refuse(Keyword::PATTERN, [pattern]() { return "Value does not match pattern " + shorten(*pattern, 500); });
    } else {
      result.add(verdict);
    }
  }
  if(const std::string* const name = keywords.text(Keyword::FORMAT) ; name != nullptr && !result.done()) {
    format(*name, text, result);
  }
}

void
Evaluation::format(const std::string& name, const std::string& text, Result& result) {
  _work.add(1 + text.size() / 8);
  std::optional<bool> valid; // no value: unknown format
  if(const auto& formats = _document.options().formats) {
    const auto found = formats->find(name);
    if(found != formats->end() && found->second) {
      valid = found->second(text);
    }
  } else {
    valid = anch::val::checkFormat(name, text);
  }
  if(!valid) {
    result.add(Verdict::IGNORED);
  } else if(!*valid) {
    result.refuse(Keyword::FORMAT, [&name]() { return "Value is not a valid " + name + " (format)"; });
  }
}

Verdict
Evaluation::search(const std::string& pattern, const std::string& text) {
  constexpr std::size_t MAX_STEPS = 16'384; // a longer search reads the clock itself
  _work.add(8 + pattern.size() / 8);
  const std::optional<anch::val::Regex>& regex = this->pattern(pattern);
  if(!regex) {
    return Verdict::UNKNOWN;
  }
  const std::optional<bool> found = regex->search(text, _work.deadline());
  if(!found) {
    throw Stopped();
  }
  _work.add(std::min(text.size() * pattern.size(), MAX_STEPS) / 8);
  return *found ? Verdict::VALID : Verdict::INVALID;
}

const std::optional<anch::val::Regex>&
Evaluation::pattern(const std::string& text) {
  const auto found = std::ranges::find(_patterns, &text, &RecentPattern::text);
  if(found != _patterns.end()) {
    return found->regex;
  }
  RecentPattern& oldest = _patterns[_oldestPattern];
  oldest.text = nullptr; // the document can stop the validation
  oldest.regex = _document.pattern(text, _work);
  oldest.text = &text;
  _oldestPattern = (_oldestPattern + 1) % _patterns.size();
  return oldest.regex;
}
// Strings -

// Numbers +
void
Evaluation::number(const Keywords& keywords, const Number& number, Result& result) {
  // exclusiveMinimum and exclusiveMaximum: number in OpenAPI 3.1, boolean which completes the other limit before
  for(const Keyword keyword : {Keyword::MINIMUM, Keyword::MAXIMUM, Keyword::EXCLUSIVE_MINIMUM, Keyword::EXCLUSIVE_MAXIMUM}) {
    const Number* const limit = keywords.number(keyword);
    if(limit == nullptr || result.done()) {
      continue;
    }
    _work.read(number.text());
    _work.read(limit->text());
    const std::weak_ordering order = number <=> *limit;
    const bool lower = keyword == Keyword::MINIMUM || keyword == Keyword::EXCLUSIVE_MINIMUM;
    const Keyword strict = lower ? Keyword::EXCLUSIVE_MINIMUM : Keyword::EXCLUSIVE_MAXIMUM;
    const bool exclusive = keyword == strict || keywords.isTrue(strict);
    if((lower ? order < 0 : order > 0) || (exclusive && order == 0)) {
      result.refuse(keyword, [&number, limit, lower, exclusive, keyword]() {
	return "Value " + shorten(number.text()) + (lower ? " is lower than " : " is greater than ") + (exclusive ? "or equal to " : "")
	  + std::string(nameOf(keyword)) + ' ' + shorten(limit->text());
      });
    }
  }
  if(const Number* const divisor = keywords.number(Keyword::MULTIPLE_OF) ; divisor != nullptr && !result.done()) {
    _work.read(number.text());
    _work.read(divisor->text());
    if(*divisor <= 0) {
      result.add(Verdict::IGNORED);
    } else if(const std::optional<bool> multiple = number.isMultipleOf(*divisor) ; !multiple) {
      result.add(Verdict::UNKNOWN);
    } else if(!*multiple) {
      result.refuse(Keyword::MULTIPLE_OF, [&number, divisor]() {
	return "Value " + shorten(number.text()) + " is not a multiple of " + shorten(divisor->text());
      });
    }
  }
}
// Numbers -
