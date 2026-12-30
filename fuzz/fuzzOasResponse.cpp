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
/*
 * Comparison of HTTP responses fuzzer: the first line is the document, the second one the method and the path, the third one
 * the status ; the next ones are the headers ( Name: value ) until an empty line, then the body. Any document and any
 * response give a result, whose differences are consistent ; the same endpoint and the same response, written in another
 * way, give the same one.
 */
#include "json/json.hpp"
#include "json/value.hpp"
#include "oas/validator.hpp"
#include "val/context.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using anch::json::Object;
using anch::json::Value;
using anch::oas::Difference;
using anch::oas::HttpResponse;
using anch::oas::ResponseValidation;
using anch::oas::Validator;
using anch::oas::ValidatorOptions;

namespace {

  constexpr std::size_t MAX_VIOLATIONS = 5;

  std::optional<Value>
  parse(std::string_view text) {
    anch::json::MappingOptions options;
    options.max_depth = 64;
    options.deserialize_max_discard_char = -1;
    try {
      return anch::json::parse(text, options);
    } catch(const std::exception&) {
      return std::nullopt;
    }
  }

  /*! Remove the first line of a text */
  std::string_view
  line(std::string_view& text) {
    const std::size_t end = std::min(text.find('\n'), text.size());
    const std::string_view res = text.substr(0, end);
    text.remove_prefix(std::min(end + 1, text.size()));
    return res;
  }

  std::string
  upper(std::string_view text) {
    std::string res(text);
    std::ranges::transform(res, res.begin(), [](char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; });
    return res;
  }

  std::string
  write(const ResponseValidation& result) {
    std::string res = "status " + result.status.value_or("none") + (result.complete ? "" : ", not complete") + '\n';
    for(const Difference& difference : result.differences) {
      res += std::to_string(static_cast<int>(difference.kind)) + " '" + difference.message + "' '" + difference.name + "' '"
	+ difference.path.pointer() + "' " + difference.keyword;
      for(const std::string& name : difference.described) {
	res += " '" + name + '\'';
      }
      res += '\n';
    }
    return res;
  }

  void
  check(bool condition, std::string_view rule, const std::string& found, const std::string& expected = "") {
    if(!condition) {
      std::cerr << rule << '\n' << found << expected;
      std::abort();
    }
  }

  /*! Texts are UTF-8 (the reader refuses the other ones), and their size is limited */
  bool
  isText(const std::string& text, std::size_t max) {
    const std::optional<Value> value = parse(anch::json::serialize(Value(text)));
    return value && *value == Value(text) && text.size() <= max;
  }

  /*! Differences which can be found together, and their content */
  void
  checkDifferences(const ResponseValidation& result, const HttpResponse& response) {
    using enum Difference::Kind;
    const std::string found = write(result);
    const auto count = [&result](Difference::Kind kind) { return std::ranges::count(result.differences, kind, &Difference::kind); };
    const auto whole = count(ENDPOINT) + count(STATUS);
    const auto body = count(MEDIA_TYPE) + count(BODY) + count(JSON);
    check(whole == 0 || (whole == 1 && result.differences.size() == 1 && !result.status), "Nothing else is compared", found);
    check(result.differences.empty() || whole == 1 || result.status, "The status is given", found);
    check(body + ((count(SCHEMA) > 0) ? 1 : 0) <= (response.body.empty() ? 0 : 1), "One kind of difference for a body", found);
    check(std::ranges::is_sorted(result.differences, {}, &Difference::kind), "Headers are before the body", found);
    check(count(HEADER) <= static_cast<std::ptrdiff_t>(MAX_VIOLATIONS) && count(SCHEMA) <= static_cast<std::ptrdiff_t>(MAX_VIOLATIONS),
	  "Number of differences", found);
    check(response.status != 0 || (!result.status && count(STATUS) == 0), "Nothing has been received", found);
    for(const Difference& difference : result.differences) {
      check(isText(difference.message, 4000) && !difference.message.empty() && isText(difference.name, 800)
	    && difference.described.size() <= 100
	    && std::ranges::all_of(difference.described, [](const std::string& name) { return isText(name, 800); }), "Texts", found);
      check(difference.keyword.empty() == (difference.kind != SCHEMA), "Only a schema has a keyword", found);
    }
  }

}

extern "C" int
LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
  std::string_view content(reinterpret_cast<const char*>(data), size);
  std::optional<Value> document = parse(line(content));
  if(!document) {
    return 0;
  }
  const std::string_view endpoint = line(content);
  const std::size_t space = std::min(endpoint.find(' '), endpoint.size());
  const std::string_view method = endpoint.substr(0, space);
  const std::string_view path = endpoint.substr(std::min(space + 1, endpoint.size()));
  if(!parse(anch::json::serialize(Value(endpoint)))) { // the endpoint is given by the application, in UTF-8
    return 0;
  }
  HttpResponse response;
  const std::string_view status = line(content);
  static_cast<void>(std::from_chars(status.data(), status.data() + status.size(), response.status));
  for(std::string_view header = line(content) ; !header.empty() ; header = line(content)) {
    const std::size_t colon = std::min(header.find(':'), header.size());
    response.headers.emplace_back(header.substr(0, colon), header.substr(std::min(colon + 1, header.size())));
  }
  response.body = content;

  ValidatorOptions options;
  options.max_violations = MAX_VIOLATIONS;
  options.max_depth = 100;
  options.max_schemas = 20'000;
  options.max_duration = std::chrono::hours(1);
  const ResponseValidation result = Validator(*document, options).validateResponse(method, path, response);
  checkDifferences(result, response);

  // Same endpoint and same response, written in another way: the endpoint through a reference, the names of the method, of the
  // headers and of the media type in upper case, and a header which is not described
  Value* const paths = document->find("paths");
  if(paths == nullptr || paths->object() == nullptr || paths->find(path) == nullptr
     || upper(anch::json::serialize(*document)).contains("FUZZ")) {
    return 0;
  }
  std::string reference = "#";
  for(const char character : anch::val::Path({std::string("paths"), std::string(path)}).pointer()) {
    reference += (character == '%') ? std::string("%25") : std::string(1, character);
  }
  paths->object()->set("/fuzz", Object{{"$ref", reference}});
  std::vector<std::pair<std::string, std::string>> headers = {{"X-Fuzz", "1"}};
  for(const auto& [name, value] : response.headers) {
    headers.emplace_back(upper(name), upper(name) == "CONTENT-TYPE" ? ' ' + upper(value) + ";a=b" : std::string(value));
  }
  HttpResponse other = {.status = response.status, .body = response.body};
  other.headers.assign(headers.begin(), headers.end());
  ResponseValidation expected = result;
  ResponseValidation same = Validator(*document, options).validateResponse(upper(method), "/fuzz", other);
  for(ResponseValidation* const texts : {&expected, &same}) { // the texts which contain the names are not the same
    for(Difference& difference : texts->differences) {
      if(difference.kind == Difference::Kind::ENDPOINT || difference.kind == Difference::Kind::MEDIA_TYPE) {
	difference.message.clear();
	difference.name = upper(difference.name);
      }
    }
  }
  check(write(same) == write(expected), "Same endpoint and same response", write(same), "expected:\n" + write(expected));
  return 0;
}
