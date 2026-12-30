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
// Keywords of the arrays and of the objects
#include "oas/detail/validation/evaluation.hpp"

#include <functional>
#include <unordered_set>

using anch::json::Array;
using anch::json::Field;
using anch::json::Object;
using anch::json::Value;
using anch::oas::detail::validation::Evaluation;
using anch::oas::detail::validation::Mark;
using anch::oas::detail::validation::Verdict;


// Arrays +
void
Evaluation::array(const Keywords& keywords, const Array& items, Result& result) {
  const Target& target = result.target();
  size(keywords, Keyword::MIN_ITEMS, Keyword::MAX_ITEMS, items.size(), "Item count", result);
  if(keywords.isTrue(Keyword::UNIQUE_ITEMS) && !result.done()) {
    unique(items, result);
  }
  const Array* const first = keywords.array(Keyword::PREFIX_ITEMS); // schemas of the first items, by position
  const Value* const next = keywords.find(Keyword::ITEMS);
  const std::size_t prefix = (first != nullptr) ? std::min(first->size(), items.size()) : 0;
  const std::size_t size = (next != nullptr) ? items.size() : prefix;
  for(std::size_t i = 0 ; i < size && !result.done() ; ++i) {
    const Location location{target.location, nullptr, i};
    result.add(apply((i < prefix) ? (*first)[i] : *next, {items[i], &location, target.report, nullptr}));
    mark(target, i, Mark::YES);
  }
  if(!result.done()) {
    contains(keywords, items, result);
  }
}

void
Evaluation::unique(const Array& items, Result& result) {
  struct Item {
    std::size_t hash;
    std::size_t index;
  };
  std::vector<Item> sorted;
  sorted.reserve(items.size());
  for(std::size_t i = 0 ; i < items.size() ; ++i) {
    sorted.push_back({hash(items[i], _work), i});
  }
  std::ranges::sort(sorted, [this](const Item& left, const Item& right) {
    _work.add();
    return left.hash < right.hash;
  });
  for(std::size_t i = 0 ; i < sorted.size() ; ++i) {
    for(std::size_t j = i + 1 ; j < sorted.size() && sorted[j].hash == sorted[i].hash ; ++j) {
      const auto [first, second] = std::minmax(sorted[i].index, sorted[j].index);
      if(equal(items[first], items[second], _work)) {
	result.refuse(Keyword::UNIQUE_ITEMS, [first, second]() {
	  return "Items " + std::to_string(first) + " and " + std::to_string(second) + " are equal (uniqueItems)";
	});
	return;
      }
    }
  }
}

void
Evaluation::contains(const Keywords& keywords, const Array& items, Result& result) {
  const Value* const schema = keywords.find(Keyword::CONTAINS);
  if(schema == nullptr) {
    return;
  }
  const Target& target = result.target();
  std::size_t accepted = 0;
  std::size_t uncertain = 0;
  Verdict doubt = Verdict::VALID; // of the uncertain items
  for(std::size_t i = 0 ; i < items.size() ; ++i) {
    const Location location{target.location, nullptr, i};
    const Verdict verdict = apply(*schema, {items[i], &location, nullptr, nullptr});
    if(verdict == Verdict::VALID) {
      ++accepted;
      mark(target, i, Mark::YES);
    } else if(verdict != Verdict::INVALID) {
      ++uncertain;
      doubt = std::max(doubt, verdict);
      mark(target, i, (verdict == Verdict::UNKNOWN) ? Mark::MAYBE : Mark::YES);
    }
  }
  // Each limit is certain when the uncertain items do not change it
  const auto message = [&keywords, accepted](std::string_view comparison, Keyword keyword) {
    return ("Matching item count " + std::to_string(accepted)).append(comparison).append(nameOf(keyword)).append(" ")
      .append(shorten(keywords.number(keyword)->text()));
  };
  const std::optional<std::size_t> min = limit(keywords, Keyword::MIN_CONTAINS, result);
  if(accepted + uncertain < min.value_or(1)) {
    result.refuse(min ? Keyword::MIN_CONTAINS : Keyword::CONTAINS, [&message, &min]() {
      return min ? message(" is lower than ", Keyword::MIN_CONTAINS) : "No item matches contains";
    });
  } else if(accepted < min.value_or(1)) {
    result.add(doubt);
  }
  const std::optional<std::size_t> max = limit(keywords, Keyword::MAX_CONTAINS, result);
  if(max && accepted > *max) {
    result.refuse(Keyword::MAX_CONTAINS, [&message]() { return message(" is greater than ", Keyword::MAX_CONTAINS); });
  } else if(max && accepted + uncertain > *max) {
    result.add(doubt);
  }
}
// Arrays -

// Objects +
void
Evaluation::object(const Keywords& keywords, const Object& object, Result& result) {
  if(const Array* const names = keywords.array(Keyword::REQUIRED)) {
    required(*names, nullptr, object, result);
  }
  if(!result.done()) {
    size(keywords, Keyword::MIN_PROPERTIES, Keyword::MAX_PROPERTIES, object.fields().size(), "Property count", result);
  }
  if(!result.done()) {
    fields(keywords, object, result);
  }
  // Keywords which concern the whole object when it has a field
  const auto forEachPresent = [this, &object, &result](const Object* dependents, const auto& check) {
    for(std::size_t i = 0 ; dependents != nullptr && i < dependents->fields().size() && !result.done() ; ++i) {
      const Field& dependent = dependents->fields()[i];
      _work.read(dependent.name);
      if(object.find(dependent.name) != nullptr) {
	check(dependent);
      }
    }
  };
  forEachPresent(keywords.object(Keyword::DEPENDENT_REQUIRED), [this, &object, &result](const Field& dependent) {
    if(dependent.value.array() != nullptr) {
      required(*dependent.value.array(), &dependent.name, object, result);
    } else {
      result.add(Verdict::IGNORED);
    }
  });
  forEachPresent(keywords.object(Keyword::DEPENDENT_SCHEMAS), [this, &result](const Field& dependent) {
    result.add(apply(dependent.value, result.target()));
  });
}

void
Evaluation::required(const Array& names, const std::string* source, const Object& object, Result& result) {
  for(std::size_t i = 0 ; i < names.size() && !result.done() ; ++i) {
    const std::string* const name = names[i].text();
    if(name == nullptr) {
      _work.add();
      result.add(Verdict::IGNORED);
      continue;
    }
    _work.read(*name);
    if(object.find(*name) != nullptr) {
      continue;
    }
    if(unsent(*name)) {
      result.add(Verdict::IGNORED); // not VALID: "not" and "oneOf" would refuse the value because of it
    } else {
      result.refuse((source != nullptr) ? Keyword::DEPENDENT_REQUIRED : Keyword::REQUIRED, [name, source]() {
	return (source == nullptr) ? "Missing required field '" + shorten(*name, 200) + '\''
	  : "Missing field '" + shorten(*name, 200) + "', required with field '" + shorten(*source, 200) + '\'';
      });
    }
  }
}

void
Evaluation::fields(const Keywords& keywords, const Object& object, Result& result) {
  const Object* const properties = keywords.object(Keyword::PROPERTIES);
  const Object* const patterns = keywords.object(Keyword::PATTERN_PROPERTIES);
  const Value* const additional = keywords.find(Keyword::ADDITIONAL_PROPERTIES);
  const Value* const names = keywords.find(Keyword::PROPERTY_NAMES);
  if(properties == nullptr && patterns == nullptr && additional == nullptr && names == nullptr) {
    return;
  }
  for(std::size_t i = 0 ; i < object.fields().size() && !result.done() ; ++i) {
    const Field& field = object.fields()[i];
    const Location location{result.target().location, &field.name, 0};
    const Target target{field.value, &location, result.target().report, nullptr};
    Mark described = Mark::NO;
    _work.read(field.name);
    if(const Value* const schema = (properties != nullptr) ? properties->find(field.name) : nullptr) {
      result.add(apply(*schema, target));
      described = Mark::YES;
    }
    if(patterns != nullptr) {
      described = std::max(described, this->patterns(*patterns, field.name, target, result));
    }
    if(additional != nullptr && described != Mark::YES) {
      result.add((described == Mark::NO) ? others(Keyword::ADDITIONAL_PROPERTIES, *additional, target) : perhaps(*additional, target));
      described = Mark::YES;
    }
    if(names != nullptr && !result.done()) {
      name(*names, field.name, target, result);
    }
    mark(result.target(), i, described);
  }
}

Mark
Evaluation::patterns(const Object& patterns, const std::string& name, const Target& field, Result& result) {
  Mark res = Mark::NO;
  for(std::size_t i = 0 ; i < patterns.fields().size() && !result.done() ; ++i) {
    const Field& pattern = patterns.fields()[i];
    const Verdict found = search(pattern.name, name);
    if(found == Verdict::VALID) {
      result.add(apply(pattern.value, field));
      res = Mark::YES;
    } else if(found == Verdict::UNKNOWN) {
      result.add(perhaps(pattern.value, field));
      res = std::max(res, Mark::MAYBE);
    }
  }
  return res;
}

void
Evaluation::name(const Value& schema, const std::string& name, const Target& field, Result& result) {
  _work.read(name);
  const Value value(name);
  Report report(_work, 1, 1);
  const Verdict verdict = apply(schema, {value, nullptr, (field.report != nullptr) ? &report : nullptr, nullptr});
  if(verdict == Verdict::INVALID) {
    Result(field).refuse(Keyword::PROPERTY_NAMES, [&report]() {
      return "Name is not valid (propertyNames): " + report.violations().front().message;
    });
  }
  result.add(verdict);
}

bool
Evaluation::unsent(const std::string& name) {
  if(_unsent.empty()) {
    return false;
  }
  std::vector<const Value*> schemas;
  for(const Scope* scope = _scope ; scope != nullptr ; scope = scope->parent) {
    schemas.push_back(scope->schema);
  }
  return anySchema(std::move(schemas), [this, &name](const Object& schema) {
    const Value* const properties = schema.find(nameOf(Keyword::PROPERTIES));
    const Value* const field = (properties != nullptr) ? properties->find(name) : nullptr;
    return field != nullptr && anySchema({field}, [this](const Object& description) {
      const Value* const unsent = description.find(_unsent);
      return unsent != nullptr && unsent->boolean() != nullptr && *unsent->boolean();
    });
  });
}

template<std::predicate<const Object&> P>
bool
Evaluation::anySchema(std::vector<const Value*> schemas, P&& predicate) {
  std::unordered_set<const Value*> visited;
  while(!schemas.empty()) {
    const Value* const schema = schemas.back();
    schemas.pop_back();
    if(schema == nullptr || schema->object() == nullptr || !visited.insert(schema).second) {
      _work.add();
      continue;
    }
    const Object& object = *schema->object();
    _work.add(1 + object.fields().size());
    if(std::invoke(predicate, object)) {
      return true;
    }
    if(const Value* const reference = object.find(nameOf(Keyword::REF)) ; reference != nullptr && reference->text() != nullptr) {
      _work.read(*reference->text());
      schemas.push_back(_document.resolve(*reference->text()));
    }
    if(const Value* const all = object.find(nameOf(Keyword::ALL_OF)) ; all != nullptr && all->array() != nullptr) {
      _work.add(all->array()->size());
      std::ranges::transform(*all->array(), std::back_inserter(schemas), [](const Value& each) { return &each; });
    }
  }
  return false;
}
// Objects -
