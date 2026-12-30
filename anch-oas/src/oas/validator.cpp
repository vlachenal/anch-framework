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
#include "oas/validator.hpp"

#include <utility>

#include "oas/detail/validation/document.hpp"
#include "oas/detail/validation/evaluation.hpp"
#include "oas/detail/validation/response.hpp"
#include "oas/detail/validation/work.hpp"

using anch::json::Value;
using anch::oas::Direction;
using anch::oas::HttpResponse;
using anch::oas::ResponseValidation;
using anch::oas::Validation;
using anch::oas::Validator;
using anch::oas::ValidatorOptions;
using anch::oas::detail::validation::Document;
using anch::oas::detail::validation::Evaluation;
using anch::oas::detail::validation::ResponseCheck;
using anch::oas::detail::validation::Work;


Validator::Validator(Value document, ValidatorOptions options):
  _document(std::make_shared<Document>(std::move(document), std::move(options))) {
  // Nothing to do
}

const Value&
Validator::document() const noexcept {
  return _document->root();
}

Validation
Validator::validate(const Value& schema, const Value& value, Direction direction) const {
  return Evaluation(*_document, direction, Work(_document->options().max_duration)).validate(schema, value);
}

ResponseValidation
Validator::validateResponse(std::string_view method, std::string_view path, const HttpResponse& response) const {
  return ResponseCheck(*_document, response).check(method, path);
}
