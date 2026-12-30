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
#include "oas/detail/validation/evaluation.hpp"

using anch::json::Array;
using anch::json::Object;
using anch::json::Value;
using anch::oas::Direction;
using anch::oas::detail::validation::Evaluation;
using anch::oas::detail::validation::Mark;
using anch::oas::detail::validation::Verdict;


// Constructors +
Evaluation::Evaluation(Document& document, Direction direction, const Work& work):
  _document(document), _unsent(), _work(work), _scope(nullptr), _depth(0), _options(0), _schemas(0), _marks(0), _patterns(),
  _oldestPattern(0) {
  switch(direction) {
  case Direction::REQUEST:
    _unsent = "readOnly";
    break;
  case Direction::RESPONSE:
    _unsent = "writeOnly";
    break;
  case Direction::UNKNOWN:
    break;
  }
}
// Constructors -

// Methods +
anch::oas::Validation
Evaluation::validate(const Value& schema, const Value& value) {
  const std::size_t max = std::max(_document.options().max_violations, std::size_t{1});
  Report report(_work, max, max);
  try {
    if(apply(schema, {value, nullptr, &report, nullptr}) == Verdict::UNKNOWN) {
      report.incomplete();
    }
  } catch(const Stopped&) {
    report.incomplete();
  }
  return {.violations = std::move(report.violations()), .complete = report.complete()};
}

Verdict
Evaluation::apply(const Value& schema, const Target& target) {
  const Object* const object = schema.object();
  _work.add(1 + ((object != nullptr) ? object->fields().size() : 0));
  if(++_schemas > _document.options().max_schemas) {
    throw Stopped();
  }
  Result result(target);
  if(object == nullptr) {
    if(schema.boolean() == nullptr) {
      result.add(Verdict::IGNORED);
    } else if(!*schema.boolean()) {
      result.refuse("false", []() { return std::string("Value is not allowed (false schema)"); });
    }
    return result.verdict();
  }
  if(_depth >= _document.options().max_depth) {
    markAll(target, Mark::MAYBE);
    return Verdict::UNKNOWN;
  }
  const bool same = _scope != nullptr && _scope->value == &target.value;
  const Scope scope{.schema = &schema, .value = &target.value, .options = _options, .parent = same ? _scope : nullptr};
  const Temporary current(_scope, &scope);
  const Temporary depth(_depth, _depth + 1);
  const Keywords keywords(*object);
  const Value& value = target.value;
  if(value.isNull() && (keywords.isTrue(Keyword::NULLABLE) || keywords.isTrue(Keyword::X_NULLABLE))) {
    return Verdict::VALID;
  }
  const Keyword rest = (value.object() != nullptr) ? Keyword::UNEVALUATED_PROPERTIES : Keyword::UNEVALUATED_ITEMS;
  if(keywords.find(rest) == nullptr || (value.object() == nullptr && value.array() == nullptr)) {
    check(keywords, result);
    return result.verdict();
  }
  // Only the descriptions of this schema, and of the ones that it applies, count
  const std::size_t size = (value.object() != nullptr) ? value.object()->fields().size() : value.array()->size();
  const Temporary total(_marks, reserve(size));
  Marks marks(size);
  const Target marked{value, target.location, target.report, &marks};
  Result all(marked);
  check(keywords, all);
  unevaluated(rest, *keywords.find(rest), all);
  markAll(target, Mark::YES);
  return all.verdict();
}

Verdict
Evaluation::option(const Value& schema, const Target& target, Mark mark) {
  const Temporary options(_options, _options + 1);
  if(target.marks == nullptr) {
    return apply(schema, {target.value, target.location, nullptr, nullptr});
  }
  const Temporary total(_marks, reserve(target.marks->size()));
  Marks marks(target.marks->size());
  const Verdict res = apply(schema, {target.value, target.location, nullptr, &marks});
  if(res != Verdict::INVALID) {
    const Mark max = (res == Verdict::UNKNOWN) ? Mark::MAYBE : mark;
    for(std::size_t i = 0 ; i < marks.size() ; ++i) {
      this->mark(target, i, std::min(marks[i], max));
    }
  }
  return res;
}

Verdict
Evaluation::perhaps(const Value& schema, const Target& target) {
  const Verdict verdict = option(schema, {target.value, target.location, nullptr, nullptr});
  return (verdict == Verdict::INVALID) ? Verdict::UNKNOWN : verdict;
}

Verdict
Evaluation::others(Keyword keyword, const Value& schema, const Target& target) {
  if(schema.boolean() == nullptr || *schema.boolean()) {
    return apply(schema, target);
  }
  _work.add();
  Result result(target);
  result.refuse(keyword, [keyword, &target]() {
    return std::string((target.location->name != nullptr) ? "Field" : "Item").append(" is not described (").append(nameOf(keyword)) + ')';
  });
  return result.verdict();
}

Verdict
Evaluation::reference(const std::string& reference, const Target& target) {
  _work.read(reference);
  const Value* const schema = _document.resolve(reference);
  if(schema == nullptr) { // it may describe any field or item
    markAll(target, Mark::YES);
    return Verdict::IGNORED;
  }
  for(const Scope* scope = _scope ; scope != nullptr ; scope = scope->parent) {
    if(scope->schema == schema) { // already applied to this value: it adds nothing, except in a choice of itself
      markAll(target, Mark::MAYBE);
      return (scope->options == _options) ? Verdict::VALID : Verdict::UNKNOWN;
    }
  }
  return apply(*schema, target);
}

void
Evaluation::check(const Keywords& keywords, Result& result) {
  const Target& target = result.target();
  if(keywords.malformed()) {
    result.add(Verdict::IGNORED);
  }
  if(const Value* const types = keywords.find(Keyword::TYPE)) {
    type(*types, result);
    if(result.verdict() == Verdict::INVALID) { // the other keywords expect another type
      markAll(target, Mark::YES);
      return;
    }
  }
  accepted(keywords, result);
  if(const std::string* const text = target.value.text()) {
    string(keywords, *text, result);
  } else if(const anch::json::Number* const number = target.value.number()) {
    this->number(keywords, *number, result);
  } else if(const Array* const items = target.value.array()) {
    array(keywords, *items, result);
  } else if(const Object* const object = target.value.object()) {
    this->object(keywords, *object, result);
  }
  for(const Keyword keyword : {Keyword::REF, Keyword::DYNAMIC_REF}) {
    if(const std::string* const reference = keywords.text(keyword) ; reference != nullptr && !result.done()) {
      result.add(this->reference(*reference, target));
    }
  }
  choices(keywords, result);
}

void
Evaluation::unevaluated(Keyword keyword, const Value& schema, Result& result) {
  const Target& target = result.target();
  const Object* const object = target.value.object();
  for(std::size_t i = 0 ; i < target.marks->size() && !result.done() ; ++i) {
    _work.add();
    const Mark mark = (*target.marks)[i];
    if(mark != Mark::YES) {
      const Location location{target.location, (object != nullptr) ? &object->fields()[i].name : nullptr, i};
      const Target child{(object != nullptr) ? object->fields()[i].value : (*target.value.array())[i], &location, target.report, nullptr};
      result.add((mark == Mark::NO) ? others(keyword, schema, child) : perhaps(schema, child));
    }
  }
}

std::size_t
Evaluation::reserve(std::size_t marks) {
  constexpr std::size_t MAX_MARKS = 64 * 1024 * 1024; // choices inside one another, for a value of millions of items
  _work.add(marks / 16);
  if(marks > MAX_MARKS - _marks) {
    throw Stopped();
  }
  return _marks + marks;
}

void
Evaluation::mark(const Target& target, std::size_t index, Mark mark) const noexcept {
  if(target.marks != nullptr) {
    Mark& current = (*target.marks)[index];
    current = std::max(current, mark);
  }
}

void
Evaluation::markAll(const Target& target, Mark mark) {
  if(target.marks != nullptr) {
    _work.add(target.marks->size() / 16);
    std::ranges::for_each(*target.marks, [mark](Mark& current) { current = std::max(current, mark); });
  }
}
// Methods -
