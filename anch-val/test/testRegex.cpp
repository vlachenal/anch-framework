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
#include "val/regex.hpp"
#include "regexCases.hpp"

#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"
#include "ut/unit.hpp"

using anch::val::Regex;

namespace {

  /*! Text repeated several times */
  std::string
  repeat(std::string_view text, std::size_t times) {
    std::string res;
    for(std::size_t i = 0 ; i < times ; ++i) {
      res += text;
    }
    return res;
  }

  /*! Message of the error of a pattern, empty when it is accepted */
  std::string
  error(std::string_view pattern) {
    try {
      Regex regex(pattern);
    } catch(const std::invalid_argument& error) {
      return error.what();
    }
    return "";
  }

  /*!
   * Check the result of a pattern, also when it is in an assertion: the text is then read from its end (lookahead) or
   * from its start (lookbehind)
   */
  void
  check(std::string_view source, std::string_view text, bool expected) {
    const std::string pattern(source);
    for(const auto& [variant, found] : {std::pair(pattern, expected), std::pair("(?=" + pattern + ')', expected),
	std::pair("(?<=" + pattern + ')', expected), std::pair("^(?![^]*(?:" + pattern + "))", !expected),
	std::pair("(?<![^]*(?:" + pattern + ")[^]*)$", !expected)}) {
      anch::ut::assertThat(Regex(variant).search(text) == found, "'{}' {} be found in '{}'", variant, found ? "has to" : "must not", text);
    }
  }

  void
  check(const std::vector<RegexCase>& cases) {
    for(const RegexCase& test : cases) {
      for(const std::string_view text : test.found) {
	check(test.pattern, text, true);
      }
      for(const std::string_view text : test.notFound) {
	check(test.pattern, text, false);
      }
    }
  }

}

void
testCharacters() {
  check(CHARACTERS);
  // The last character is one of the other characters (V8 forgets it)
  check("^[^\\u{0}-\\u{10FFFE}]$", "\U0010ffff", true);
  check("^[^\\u{0}-\\u{10FFFE}]$", "\U0010fffe", false);
  // A '\0' character is an ordinary one, in the pattern and in the text
  using namespace std::string_view_literals;
  check("^\\0\\x00\0$"sv, "\0\0\0"sv, true);
  check("^a$", "a\0"sv, false);
}

void
testTolerated() {
  check(TOLERATED);
}

void
testGroups() {
  check(GROUPS);
}

void
testConditions() {
  check(CONDITIONS);
}

void
testUsual() {
  check(USUAL);
}

void
testInvalidTexts() {
  // Each byte which is not in a valid UTF-8 sequence is one character, U+FFFD
  for(const auto& [text, characters] : {std::pair<std::string, int>("\xE9", 1), {"\x80", 1}, {"\xC3", 1}, {"\xE2\x82", 2}, {"\xE2\x82" "a", 3},
      {"\xF0\x9F\x98", 3}, {"\xC0\xAF", 2}, {"\xE0\x80\xAF", 3}, {"\xE0\x82\xA9", 3}, {"\xF0\x82\x82\xAC", 4}, {"\xED\xA0\x80", 3},
      {"\xF4\x90\x80\x80", 4}, {"\xFF\xFE", 2}, {"\xC3\xA9\xA9", 2}, {"a\x80\x80\x80\x80\x80", 6}}) {
    check("^.{" + std::to_string(characters) + "}$", text, true);
    check("\\ufffd", text, true);
  }
  check("^é\\ufffdé$", "é\xE9é", true);
  check("^[^\\ufffd]*$", "é\uFFFDé", false);
  check("^\\w\\b\\W$", "a\xE9", true);
}

void
testRefused() {
  const std::vector<std::pair<std::string_view, std::string_view>> errors = {
    // Invalid patterns
    {R"((a)", "Pattern '(a': missing ')' (character 3)"},
    {R"(a))", "Pattern 'a)': unmatched ')' (character 2)"},
    {R"(é[a-)", "Pattern 'é[a-': missing ']' (character 5)"},
    {R"([b-a])", "Pattern '[b-a]': the characters of the range are out of order (character 2)"},
    {R"(a{2,1})", "Pattern 'a{2,1}': the numbers of the quantifier are out of order (character 2)"},
    {R"(*a)", "Pattern '*a': nothing to repeat (character 1)"},
    {R"(a|+)", "Pattern 'a|+': nothing to repeat (character 3)"},
    {R"(a**)", "Pattern 'a**': nothing to repeat (character 3)"},
    {R"(a{2}{3})", "Pattern 'a{2}{3}': nothing to repeat (character 5)"},
    {R"(^*)", "Pattern '^*': nothing to repeat (character 2)"},
    {R"(\b+)", "Pattern '\\b+': nothing to repeat (character 3)"},
    {R"((?<=a)?)", "Pattern '(?<=a)?': nothing to repeat (character 7)"},
    {R"(a\)", "Pattern 'a\\': '\\' at the end of the pattern (character 2)"},
    {R"([\)", "Pattern '[\\': '\\' at the end of the pattern (character 2)"},
    {R"((?<>a))", "Pattern '(?<>a)': invalid group name (character 4)"},
    {R"((?<1>a))", "Pattern '(?<1>a)': invalid group name (character 4)"},
    {R"((?<a)", "Pattern '(?<a': invalid group name (character 5)"},
    {R"(\x4)", "Pattern '\\x4': missing hexadecimal digit (character 4)"},
    {R"(\u12z4)", "Pattern '\\u12z4': missing hexadecimal digit (character 5)"},
    {R"(\u{})", "Pattern '\\u{}': missing hexadecimal digit (character 4)"},
    {R"(\u{41)", "Pattern '\\u{41': missing '}' (character 6)"},
    {R"(\u{110000})", "Pattern '\\u{110000}': the number is greater than 10FFFF (character 10)"},
    {R"(\u{100000041})", "Pattern '\\u{100000041}': the number is greater than 10FFFF (character 13)"},
    {R"(\c1)", "Pattern '\\c1': '\\c' is not followed by a letter (character 1)"},
    {"a\xE9", "Pattern 'a\xE9': invalid UTF-8 character"},
    // Not supported
    {R"(^\p{L}+$)", "Pattern '^\\p{L}+$': Unicode properties are not supported (character 2)"},
    {R"([^\P{L}])", "Pattern '[^\\P{L}]': Unicode properties are not supported (character 3)"},
    {R"(^(a)\1$)", "Pattern '^(a)\\1$': back references are not supported (character 5)"},
    {R"((?<n>a)\k<n>)", "Pattern '(?<n>a)\\k<n>': back references are not supported (character 8)"},
    {R"(\01)", "Pattern '\\01': octal numbers are not supported (character 1)"},
    {R"((?i)a)", "Pattern '(?i)a': this type of group is not supported (character 1)"},
    {R"(a(?>b))", "Pattern 'a(?>b)': this type of group is not supported (character 2)"},
    // Other languages: ordinary characters in ECMAScript
    {R"(\Aa\z)", "Pattern '\\Aa\\z': '\\A' is not an ECMAScript escape sequence (character 1)"},
    {R"(^[\h]$)", "Pattern '^[\\h]$': '\\h' is not an ECMAScript escape sequence (character 3)"},
    {R"(a{,3})", "Pattern 'a{,3}': quantifier without minimum (character 2)"},
    {R"(^[[:alpha:]_]+$)", "Pattern '^[[:alpha:]_]+$': POSIX classes are not supported (character 3)"},
  };
  for(const auto& [pattern, expected] : errors) {
    const std::string message = error(pattern);
    anch::ut::assertThat(message == expected, "'{}' expected for '{}', found '{}'", expected, pattern, message);
  }
  // The pattern is cut in the message when it is too long, between two characters ; control characters are escaped
  std::string message = error('(' + repeat("é", 1000));
  anch::ut::assertThat(message == "Pattern '(" + repeat("é", 99) + "...': missing ')' (character 1002)", "Long pattern: '{}'", message);
  message = error(std::string_view("\0\n\x7F(", 4));
  anch::ut::assertThat(message == "Pattern '\\x00\\x0a\\x7f(': missing ')' (character 5)", "Control characters: '{}'", message);
}

void
testLimits() {
  anch::ut::assertThat(error(repeat("[a]", 21'846)) == "Pattern '" + repeat("[a]", 66) + "[a...': more than 65536 characters", "Characters");
  anch::ut::assertThat(Regex('^' + repeat("a", 49'997) + '$').search(repeat("a", 49'997)), "50000 instructions");
  anch::ut::assertThat(error("^a{49998}$") == "Pattern '^a{49998}$': more than 50000 instructions", "Instructions");
  for(const std::string_view pattern : {"a{0,4000000000}", "a{4294967297}", "a{18446744073709551617}"}) {
    anch::ut::assertThat(error(pattern).ends_with("more than 50000 instructions"), "Large quantifier: '{}'", pattern);
  }
  anch::ut::assertThat(error("((((a{99}){99}){99}){99}){99}").ends_with("more than 50000 instructions"), "Nested quantifiers");
  anch::ut::assertThat(Regex(repeat("(", 100) + 'a' + repeat(")*", 100)).search("a"), "100 nested groups");
  anch::ut::assertThat(Regex('^' + repeat("(a)", 200) + '$').search(repeat("a", 200)), "200 groups");
  anch::ut::assertThat(error(repeat("(", 101) + 'a' + repeat(")", 101)).ends_with("more than 100 nested groups (character 102)"), "Nested groups");
  anch::ut::assertThat(Regex(repeat("(?=a)", 32)).search("a"), "32 assertions");
  anch::ut::assertThat(error(repeat("(?=a)", 33)).ends_with("more than 32 lookahead and lookbehind assertions"), "Assertions");
  anch::ut::assertThat(Regex("a").memory() < 200 && Regex("a{1000}").memory() > 10'000 && Regex("a{49000}").memory() < 1'000'000, "Memory");
  // A repeated assertion counts once, and an empty group is not repeated
  anch::ut::assertThat(Regex("^(?:(?!b)[a-z]){1000}$").search(repeat("a", 1000)), "Repeated assertion");
  anch::ut::assertThat(Regex("^((){1000000000}){1000000000}(){0,1000000000}$").search(""), "Repeated empty group");
}

void
testHostile() {
  // Backtracking engines need an exponential time for these patterns, or a quadratic one for the assertions
  const std::string text = repeat("a", 200'000);
  for(const std::string_view pattern : {"^(a+)+$", "^(a|a)*$", "^(a|aa)+$", "^(a*)*$", "^((a?)*)*$", "(.*)*b", "^(.*a){20}$", "^(?:a*b?)*c",
      "(?=.*b)", "(?<=b.*)a", "(?=(?=(?=.*b).*b).*b)", "(?<!b.*)b", "^(?:(?!.*b)a)*$", "^(?:a(?<!b.*))*$", "a.*a.*a.*b"}) {
    const Regex regex(pattern);
    anch::ut::assertThat(!regex.search(text + '!'), "'{}' must not be found", pattern);
  }
  // Elements without effect which are repeated: the time needed to compile them was not limited
  for(const std::string& element : {repeat("()", 32'000), repeat("a{0}", 16'000), repeat("(?:(){9}b{0})", 5'000)}) {
    for(const std::string_view start : {"(?:a", "(?<=(?:a", "(?:(?=a)"}) {
      const std::string pattern = std::string(start) + element + "){1000000}" + ((start.size() > 6 && start[2] == '<') ? ")" : "");
      anch::ut::assertThat(error(pattern).ends_with("more than 50000 instructions"), "Compilation of {}...", start);
    }
  }
  anch::ut::assertThat(Regex('^' + repeat("(?:", 97) + "(a)" + repeat("){1}", 96) + "){49000}$").search(repeat("a", 49'000)), "Repeated groups");
  anch::ut::assertThat(error(repeat("(?<=", 99) + repeat("(a)", 21'600) + repeat(")", 99)).ends_with("lookbehind assertions"), "Nested assertions");
  anch::ut::assertThat(!Regex("(a?){500}b").search(repeat("a", 5'000)), "Optional characters");
  anch::ut::assertThat(!Regex(repeat("a|", 10'000) + 'b').search(repeat("c", 200)), "Choices");
}

void
testDeadline() {
  const auto now = []() { return std::chrono::steady_clock::now(); };
  const Regex large("(a?){10000}b");
  const std::string text = repeat("a", 100'000);
  const auto start = now();
  anch::ut::assertThat(!large.search(text, start + std::chrono::milliseconds(20)).has_value(), "The search has to be stopped");
  anch::ut::assertThat(now() - start >= std::chrono::milliseconds(20), "The search has been stopped before its deadline");
  anch::ut::assertThat(!Regex("(?=(a?){10000}b)").search(text, start).has_value(), "The evaluation of an assertion has to be stopped");
  // Short searches end before the first reading of the clock
  anch::ut::assertThat(Regex("^a+$").search("aaa", start) == std::optional(true) && Regex("^a+$").search("b", start) == std::optional(false),
		       "Short searches must not be stopped");
  anch::ut::assertThat(Regex("^a+$").search(text, now() + std::chrono::hours(1)) == std::optional(true), "Search before the deadline");
}

void
testThreads() {
  // An object can be used by several threads ; copies share the compiled pattern
  std::optional<Regex> original(Regex("^(?!.*--)(?:[a-z0-9]+-?)+(?<!-)$"));
  const Regex copy = *original;
  original.reset();
  std::vector<std::thread> threads;
  anch::ut::ThreadErrors errors;
  for(int i = 0 ; i < 4 ; ++i) {
    threads.emplace_back(errors.wrap([&copy, i]() {
      const std::string name = "name-" + std::to_string(i);
      for(int j = 0 ; j < 500 ; ++j) {
	anch::ut::assertThat(copy.search(name + '-' + std::to_string(j)) && !copy.search(name + "--" + std::to_string(j))
			     && !copy.search(name + '-'), "Unexpected result in a thread");
      }
    }));
  }
  for(std::thread& thread : threads) {
    thread.join();
  }
  errors.rethrow();
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH validation regular expressions tests")
    .description("Test AnCH validation regular expressions")
    .add("characters", testCharacters)
    .add("tolerated", testTolerated)
    .add("groups", testGroups)
    .add("conditions", testConditions)
    .add("usual", testUsual)
    .add("invalid-texts", testInvalidTexts)
    .add("refused", testRefused)
    .add("limits", testLimits)
    .add("hostile", testHostile)
    .add("deadline", testDeadline)
    .add("threads", testThreads);
}
