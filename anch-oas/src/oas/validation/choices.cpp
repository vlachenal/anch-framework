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
// Keywords which apply other schemas to the same value
#include "oas/detail/validation/evaluation.hpp"

#include <limits>
#include <optional>

using anch::json::Array;
using anch::json::Value;
using anch::oas::Violation;
using anch::oas::detail::validation::Evaluation;
using anch::oas::detail::validation::Mark;
using anch::oas::detail::validation::Verdict;


void
Evaluation::choices(const Keywords& keywords, Result& result) {
  if(const Array* const schemas = keywords.array(Keyword::ALL_OF)) {
    for(std::size_t i = 0 ; i < schemas->size() && !result.done() ; ++i) {
      result.add(apply((*schemas)[i], result.target()));
    }
  }
  if(const Array* const schemas = keywords.array(Keyword::ANY_OF) ; schemas != nullptr && !result.done()) {
    anyOf(Keyword::ANY_OF, *schemas, result);
  }
  if(const Array* const schemas = keywords.array(Keyword::ONE_OF) ; schemas != nullptr && !result.done()) {
    if(keywords.find(Keyword::DISCRIMINATOR) != nullptr) { // the field chooses the schema, several ones can accept the value
      anyOf(Keyword::ONE_OF, *schemas, result);
    } else {
      oneOf(*schemas, result);
    }
  }
  if(const Value* const schema = keywords.find(Keyword::NOT) ; schema != nullptr && !result.done()) {
    negation(*schema, result);
  }
  if(keywords.find(Keyword::IF) != nullptr && !result.done()) {
    condition(keywords, result);
  }
}

void
Evaluation::anyOf(Keyword keyword, const Array& schemas, Result& result) {
  const Target& target = result.target();
  bool accepted = false;
  Verdict doubt = schemas.empty() ? Verdict::IGNORED : Verdict::VALID; // the worst one of the uncertain verdicts
  for(const Value& schema : schemas) {
    const Verdict verdict = option(schema, target);
    if(verdict == Verdict::VALID) {
      accepted = true;
      if(target.marks == nullptr) { // the next schemas can only describe fields or items
	return;
      }
    } else if(verdict != Verdict::INVALID) {
      doubt = std::max(doubt, verdict);
    }
  }
  if(!accepted && doubt == Verdict::VALID) {
    refuseAll(keyword, schemas, result);
  } else if(!accepted) {
    result.add(doubt);
  }
}

void
Evaluation::oneOf(const Array& schemas, Result& result) {
  const Target& target = result.target();
  std::optional<std::size_t> accepted;
  Verdict doubt = schemas.empty() ? Verdict::IGNORED : Verdict::VALID; // the worst one of the uncertain verdicts
  for(std::size_t i = 0 ; i < schemas.size() ; ++i) {
    const Verdict verdict = option(schemas[i], target);
    if(verdict == Verdict::VALID && accepted) {
      result.refuse(Keyword::ONE_OF, [first = *accepted, i]() {
	return "Value matches the schemas " + std::to_string(first) + " and " + std::to_string(i) + " of oneOf";
      });
      markAll(target, Mark::YES); // the next schemas can describe other fields
      return;
    }
    if(verdict == Verdict::VALID) {
      accepted = i;
    } else if(verdict != Verdict::INVALID) {
      doubt = std::max(doubt, verdict);
    }
  }
  if(!accepted && doubt == Verdict::VALID) {
    refuseAll(Keyword::ONE_OF, schemas, result);
  } else {
    result.add(doubt);
  }
}

void
Evaluation::negation(const Value& schema, Result& result) {
  const Target& target = result.target();
  const Verdict verdict = option(schema, {target.value, target.location, nullptr, nullptr});
  if(verdict == Verdict::VALID) {
    result.refuse(Keyword::NOT, []() { return std::string("Value matches the schema of not"); });
  } else if(verdict != Verdict::INVALID) {
    result.add(verdict);
  }
}

void
Evaluation::condition(const Keywords& keywords, Result& result) {
  const Target& target = result.target();
  const Value* const accepted = keywords.find(Keyword::THEN);
  const Value* const refused = keywords.find(Keyword::ELSE);
  if(accepted == nullptr && refused == nullptr && target.marks == nullptr) {
    return;
  }
  const Verdict verdict = option(*keywords.find(Keyword::IF), target);
  if(verdict == Verdict::VALID || verdict == Verdict::INVALID) {
    if(const Value* const schema = (verdict == Verdict::VALID) ? accepted : refused) {
      result.add(apply(*schema, target));
    }
    return;
  }
  // One of them applies: the verdict is certain only when they have the same one
  const Mark mark = (verdict == Verdict::UNKNOWN) ? Mark::MAYBE : Mark::YES;
  const auto check = [this, &target, mark](const Value* schema) {
    return (schema != nullptr) ? option(*schema, target, mark) : Verdict::VALID;
  };
  const Verdict first = check(accepted);
  const Verdict second = check(refused);
  if(first == Verdict::INVALID && second == Verdict::INVALID) {
    result.refuse(Keyword::IF, []() { return std::string("Value matches neither then nor else"); });
  } else if(first != Verdict::VALID || second != Verdict::VALID) {
    for(const Verdict other : {first, second}) {
      result.add((other == Verdict::INVALID) ? verdict : std::max(verdict, other));
    }
  }
}

void
Evaluation::refuseAll(Keyword keyword, const Array& schemas, Result& result) {
  const Target& target = result.target();
  result.refuse(keyword, [this, keyword, &schemas, &target]() {
    return std::string("Value matches none of the ").append(nameOf(keyword)).append(" schemas") + closest(schemas, target);
  });
  markAll(target, Mark::YES); // the schemas are refused, nothing is known about the fields that they describe
}

std::string
Evaluation::closest(const Array& schemas, const Target& target) {
  const std::size_t max = std::max(_document.options().max_violations, std::size_t{1});
  std::size_t depth = 0;
  for(const Location* location = target.location ; location != nullptr ; location = location->parent) {
    ++depth;
  }
  const auto concernsValue = [depth](const Violation& violation) { return violation.path.segments().size() == depth; };
  std::optional<Violation> res;
  std::size_t count = std::numeric_limits<std::size_t>::max(); // violations of the closest schema
  const Temporary options(_options, _options + 1);
  try {
    for(std::size_t i = 0 ; i < schemas.size() && count > 1 ; ++i) {
      Report report(_work, std::min(count, max), 1);
      apply(schemas[i], {target.value, target.location, &report, nullptr});
      if(report.count() == 0 || report.count() >= count) {
	continue;
      }
      Violation& violation = report.violations().front();
      // A value of another type has a single violation, but the schema is not close to it
      const bool type = violation.keyword == nameOf(Keyword::TYPE) && concernsValue(violation);
      if(!type || !res) {
	res = std::move(violation);
      }
      if(!type) {
	count = report.count();
      }
    }
  } catch(const Stopped&) {
    // The value is refused with certainty: only the explanation is not the best one
  }
  if(!res) {
    return {};
  }
  return (concernsValue(*res) ? ": " : ": " + shorten(res->path.pointer(), 500) + ": ") + res->message;
}
