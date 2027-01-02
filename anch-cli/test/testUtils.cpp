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
#include "cli/utils.hpp"
#include "cli/args.hpp"
#include "cli/formatter.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <list>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::cli::Arg;
using anch::cli::ArgHandler;

// Formatter output operator has to be found from a namespace which declares its own operator<<
namespace other {
  struct Other {};
  std::ostream& operator<<(std::ostream& out, const Other&) {
    return out;
  }
  void
  print(std::ostream& out) {
    out << anch::cli::RESET << Other();
  }
}

/*!
 * Check that binding function raises std::invalid_argument
 */
template<typename T>
void
checkInvalid(T& dest, const T& initial, const std::string& value) {
  dest = initial;
  bool raised = false;
  try {
    anch::cli::bindNum(dest)(value);
  } catch(const std::invalid_argument&) {
    raised = true;
  }
  anch::ut::assertThat(raised, "'{}' should be refused", value);
  anch::ut::assertThat(dest == initial, "Value has been modified by '{}'", value);
}

void
testNumbers() {
  uint16_t port = 42;
  checkInvalid<uint16_t>(port, 42, "70000"); // out of range
  checkInvalid<uint16_t>(port, 42, "");      // empty
  checkInvalid<uint16_t>(port, 42, "-1");
  checkInvalid<uint16_t>(port, 42, "12a");
  anch::cli::bindNum(port)("65535");
  anch::ut::assertThat(port == 65535, "port is {}", port);
  int16_t i16 = 0;
  checkInvalid<int16_t>(i16, 0, "-32769");
  anch::cli::bindNum(i16)("-32768");
  anch::ut::assertThat(i16 == -32768, "i16 is {}", i16);
  double d = 0.0;
  checkInvalid<double>(d, 0.0, "1e400");
  anch::cli::bindNum(d)("3.5");
  anch::ut::assertThat(d == 3.5, "d is {}", d);
}

void
testOutputFile() {
  std::shared_ptr<std::ostream> out;
  std::shared_ptr<std::ofstream> ofs;
  bool raised = false;
  try {
    anch::cli::bindOFS(out)("does-not-exist/out.txt");
  } catch(const std::invalid_argument&) {
    raised = true;
  }
  anch::ut::assertTrue(raised && !out, "Output file in missing directory should be refused");
  raised = false;
  try {
    anch::cli::bindOFS(ofs, std::ios_base::app)("does-not-exist/out.txt");
  } catch(const std::invalid_argument&) {
    raised = true;
  }
  anch::ut::assertTrue(raised && !ofs, "Output file (with mode) in missing directory should be refused");
  anch::cli::bindOFS(out)("utils-out.txt");
  anch::ut::assertTrue(out && out->good(), "Output file should be opened");
}

void
testRepeatedFlag() {
  bool verbose = false;
  ArgHandler handler(std::vector<Arg>{{.handler = anch::cli::bindTrue(verbose), .sopt = 'v', .lopt = "verbose"}});
  char prog[] = "prog";
  char lopt[] = "--verbose";
  char sopt[] = "-v";
  char* argv[] = {prog, lopt, sopt, lopt, NULL};
  handler.parse(4, argv);
  anch::ut::assertTrue(verbose, "verbose should be set");
}

void
testRepeatedValue() {
  std::optional<std::string> value;
  ArgHandler handler(std::vector<Arg>{{.handler = anch::cli::bindStr(value), .sopt = 'p', .lopt = "plop", .value = true}});
  char prog[] = "prog";
  char lopt[] = "--plop";
  char v1[] = "a";
  char v2[] = "b";
  char* argv[] = {prog, lopt, v1, lopt, v2, NULL};
  try {
    handler.parse(5, argv);
  } catch(const std::invalid_argument& e) {
    std::string msg = e.what();
    anch::ut::assertThat(msg == "Argument -p|--plop has already been found", "Unexpected message: '{}'", msg);
    return;
  }
  anch::ut::fail("Repeated value option should be refused");
}

void
testMultiPositionalLast() {
  std::vector<std::string> multi;
  std::optional<std::string> last;
  try {
    ArgHandler handler(std::vector<Arg>{
	{.handler = anch::cli::bindCol(multi), .value = true, .name = "M", .multi = true},
	{.handler = anch::cli::bindStr(last), .value = true, .name = "LAST"}
      });
  } catch(const std::invalid_argument&) {
    return;
  }
  anch::ut::fail("Multiple positional argument which is not the last one should be refused");
}

void
testEndOfOptions() {
  // POSIX: first '--' ends options, next arguments ('--' included) are positional
  bool verbose = false;
  std::vector<std::string> files;
  ArgHandler handler(std::vector<Arg>{
      {.handler = anch::cli::bindTrue(verbose), .sopt = 'v', .lopt = "verbose"},
      {.handler = anch::cli::bindCol(files), .value = true, .name = "FILES", .multi = true}
    });
  char prog[] = "prog";
  char a1[] = "a";
  char dd1[] = "--";
  char v[] = "-v";
  char dd2[] = "--";
  char verb[] = "--verbose";
  char* argv[] = {prog, a1, dd1, v, dd2, verb, NULL};
  handler.handle(6, argv);
  anch::ut::assertThat(!verbose, "Options after '--' should not be parsed");
  std::vector<std::string> expected = {"a", "-v", "--", "--verbose"};
  anch::ut::assertThat(files == expected, "Unexpected positional arguments ({} found)", files.size());
}

void
testUserNoTermFmt() {
  // A user defined --no-term-fmt option was replaced by a mandatory positional argument
  bool noFmt = false;
  ArgHandler handler(std::vector<Arg>{{.handler = anch::cli::bindTrue(noFmt), .lopt = "no-term-fmt", .description = "user option"}});
  char prog[] = "prog";
  char* argv[] = {prog, NULL};
  handler.handle(1, argv); // exits with failure when an argument is missing
  std::ostringstream help;
  handler.printHelp(help);
  anch::ut::assertThat(help.str().find("Usage: prog [OPTIONS]\n") != std::string::npos, "Unexpected usage: {}", help.str());
}

void
testFormatterNoTerminal() {
  std::ostringstream out;
  other::print(out);
  if(::isatty(STDOUT_FILENO) == 0) {
    anch::ut::assertTrue(anch::cli::Formatter::DISABLED, "Formatting should be disabled when output is not a terminal");
    anch::ut::assertTrue(out.str().empty(), "Nothing should be written when formatting is disabled");
  }
}

namespace {

  using anch::cli::Color;
  using anch::cli::Formatter;

  /*! Limits of an integer type, and values just outside them */
  template<typename T>
  void
  checkLimits(const std::string& under, const std::string& over) {
    T value = 1;
    for(const T expected : {std::numeric_limits<T>::min(), std::numeric_limits<T>::max()}) {
      anch::cli::bindNum(value)(std::to_string(expected));
      anch::ut::assertThat(value == expected, "{} instead of {}", value, expected);
    }
    for(const std::string& invalid : {under, over, std::string(), std::string("1.5"), std::string("x")}) {
      checkInvalid<T>(value, 1, invalid);
    }
  }

  void
  testIntegers() {
    checkLimits<uint16_t>("-1", "65536");
    checkLimits<uint32_t>("-1", "4294967296");
    checkLimits<uint64_t>("-1", "18446744073709551616");
    checkLimits<int16_t>("-32769", "32768");
    checkLimits<int32_t>("-2147483649", "2147483648");
    checkLimits<int64_t>("-9223372036854775809", "9223372036854775808");
    float number = 0.0F;
    anch::cli::bindNum(number)("-2.5");
    anch::ut::assertThat(number == -2.5F, "{} instead of -2.5", number);
    checkInvalid<float>(number, 0.0F, "1e39");
    checkInvalid<float>(number, 0.0F, "");
  }

  void
  testTextsAndCollections() {
    bool flag = true;
    anch::cli::bindFalse(flag)("");
    anch::ut::assertTrue(!flag, "Flag should be false");
    std::string text = "previous";
    anch::cli::bindStr(text)("a b");
    anch::ut::assertThat(text == "a b", "Text is '{}'", text);
    std::filesystem::path path;
    anch::cli::bindPath(path)("dir/file.txt");
    anch::ut::assertThat(path.filename() == "file.txt", "Path is '{}'", path.string());
    std::vector<std::string> vector;
    std::list<std::string> list;
    std::set<std::string> set;
    for(const std::string value : {"b", "a", "b"}) {
      anch::cli::bindCol(vector)(value);
      anch::cli::bindCol(list)(value);
      anch::cli::bindCol(set)(value);
    }
    anch::ut::assertTrue(vector == std::vector<std::string>{"b", "a", "b"}, "Unexpected vector");
    anch::ut::assertTrue(list == std::list<std::string>{"b", "a", "b"}, "Unexpected list");
    anch::ut::assertTrue(set == std::set<std::string>{"a", "b"}, "Unexpected set");
  }

  void
  testInputFile() {
    std::shared_ptr<std::istream> in;
    auto refused = [&in](const std::string& file, const std::string& expected) {
      try {
	anch::cli::bindIFS(in)(file);
      } catch(const std::invalid_argument& e) {
	anch::ut::assertThat(e.what() == expected && !in, "Error '{}' instead of '{}'", e.what(), expected);
	return;
      }
      anch::ut::fail("File " + file + " should be refused");
    };
    refused("does-not-exist.txt", "\"does-not-exist.txt\" does not exist");
    refused(".", "File path . is not a regular file");
    const std::filesystem::path file = "utils-in.txt";
    std::ofstream(file) << "content";
    if(::geteuid() != 0) { // root reads every file
      std::filesystem::permissions(file, std::filesystem::perms::none);
      refused(file, "File utils-in.txt can not be read");
      std::filesystem::permissions(file, std::filesystem::perms::owner_all);
    }
    anch::cli::bindIFS(in)(file);
    std::string text;
    *in >> text;
    anch::ut::assertThat(text == "content", "Content is '{}'", text);
    std::filesystem::remove(file);
  }

  /*! The open mode is used: end of the file, or replaced content */
  void
  testOutputMode() {
    const std::string file = "utils-mode.txt";
    std::shared_ptr<std::ofstream> out;
    for(const auto& [mode, expected] : std::vector<std::pair<std::ios_base::openmode, std::string>>{
	{std::ios_base::out, "x"}, {std::ios_base::app, "xx"}, {std::ios_base::out, "x"}}) {
      anch::cli::bindOFS(out, mode)(file);
      *out << 'x';
      out->close();
      std::string text;
      std::ifstream(file) >> text;
      anch::ut::assertThat(text == expected, "Content is '{}' instead of '{}'", text, expected);
    }
    std::filesystem::remove(file);
  }

  /*! Escape sequences of a formatter */
  void
  checkFormat(const Formatter& format, const std::string& expected) {
    const bool disabled = std::exchange(Formatter::DISABLED, false);
    std::ostringstream out;
    out << format;
    Formatter::DISABLED = disabled;
    // ESC character is replaced in the message
    const std::string found = out.str();
    anch::ut::assertThat(found == expected, "Sequence '{}' instead of '{}'",
			 found.empty() ? found : "ESC" + found.substr(1),
			 expected.empty() ? expected : "ESC" + expected.substr(1));
  }

  void
  testFormatterColors() {
    const std::vector<std::pair<Color, std::string>> colors{
      {Color::BLACK, "0"}, {Color::RED, "1"}, {Color::GREEN, "2"}, {Color::YELLOW, "3"}, {Color::BLUE, "4"},
      {Color::MAGENTA, "5"}, {Color::CYAN, "6"}, {Color::WHITE, "7"}, {Color::DEFAULT, "9"}
    };
    for(const auto& [color, code] : colors) {
      checkFormat(Formatter::format().fgColor(color), "\033[3" + code + "m");
      checkFormat(Formatter::format().bgColor(color), "\033[4" + code + "m");
    }
    const std::array<uint8_t, 3> rgb{0, 127, 255};
    checkFormat(Formatter::format().fgColor(rgb), "\033[38;2;0;127;255m");
    checkFormat(Formatter::format().bgColor(rgb), "\033[48;2;0;127;255m");
    checkFormat(Formatter::format().bgColor(rgb).fgColor(Color::RED), "\033[31;48;2;0;127;255m");
  }

  /*! The last color replaces the previous one, whatever their kinds */
  void
  testFormatterLastColor() {
    const std::array<uint8_t, 3> rgb{1, 2, 3};
    checkFormat(Formatter::format().fgColor(Color::RED).fgColor(Color::BLUE), "\033[34m");
    checkFormat(Formatter::format().fgColor(rgb).fgColor(Color::BLUE), "\033[34m");
    checkFormat(Formatter::format().bgColor(rgb).bgColor(Color::BLUE), "\033[44m");
    checkFormat(Formatter::format().fgColor(Color::RED).fgColor(rgb), "\033[38;2;1;2;3m");
    checkFormat(Formatter::format().bgColor(Color::RED).bgColor(rgb), "\033[48;2;1;2;3m");
  }

  void
  testFormatterEffects() {
    checkFormat(Formatter::format(), "");
    checkFormat(anch::cli::BOLD, "\033[1m");
    checkFormat(anch::cli::UNBOLD, "\033[22m");
    checkFormat(anch::cli::UNDERLINE, "\033[4m");
    checkFormat(anch::cli::UNUNDERLINE, "\033[24m");
    checkFormat(anch::cli::BLINK, "\033[5m");
    checkFormat(anch::cli::UNBLINK, "\033[25m");
    checkFormat(anch::cli::RESET, "\033[0m\033[K");
    checkFormat(Formatter::format().bold().reset(), "\033[0m\033[K");
    checkFormat(Formatter::format().fgColor(Color::RED).bgColor(Color::BLUE).bold().underline().blink(false),
		"\033[31;44;1;4;25m");
    const bool disabled = std::exchange(Formatter::DISABLED, true);
    std::ostringstream out;
    out << anch::cli::BOLD << anch::cli::RESET;
    Formatter::DISABLED = disabled;
    anch::ut::assertTrue(out.str().empty(), "Nothing should be written when formatting is disabled");
  }

  /*! Output of anch-format-test (blue text), executed in a terminal with an environment variable */
  std::string
  terminalOutput(const char* variable, const char* value) {
    const int terminal = ::posix_openpt(O_RDWR | O_NOCTTY);
    anch::ut::assertTrue(terminal >= 0 && ::grantpt(terminal) == 0 && ::unlockpt(terminal) == 0, "No terminal");
    const int device = ::open(::ptsname(terminal), O_RDWR | O_NOCTTY);
    anch::ut::assertTrue(device >= 0, "Terminal can not be opened");
    const std::string program = std::filesystem::read_symlink("/proc/self/exe").parent_path() / "anch-format-test";
    std::cout.flush();
    const pid_t pid = ::fork();
    if(pid == 0) {
      ::dup2(device, STDOUT_FILENO);
      ::unsetenv("NO_COLOR");
      ::unsetenv("ANCH_CLI_NO_FMT");
      if(variable != NULL) {
	::setenv(variable, value, 1);
      }
      ::execl(program.data(), program.data(), "fg_blue", NULL);
      ::_exit(127);
    }
    ::close(device);
    std::string res;
    std::array<char, 1024> buffer;
    for(ssize_t size = 0 ; (size = ::read(terminal, buffer.data(), buffer.size())) > 0 ;) { // error at the end
      res.append(buffer.data(), static_cast<std::size_t>(size));
    }
    ::close(terminal);
    int status = 0;
    anch::ut::assertTrue(::waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0,
			 program + " failure");
    anch::ut::assertTrue(res.find("I am blue text") != std::string::npos, "Unexpected output");
    return res;
  }

  void
  testFormatterTerminal() {
    auto formatted = [](const char* variable = NULL, const char* value = NULL) {
      return terminalOutput(variable, value).find("\033[34m") != std::string::npos;
    };
    anch::ut::assertTrue(formatted(), "Formatting should be enabled in a terminal");
    anch::ut::assertTrue(!formatted("NO_COLOR", "1"), "NO_COLOR should disable formatting");
    anch::ut::assertTrue(formatted("NO_COLOR", ""), "Empty NO_COLOR should not disable formatting");
    anch::ut::assertTrue(!formatted("ANCH_CLI_NO_FMT", "1"), "ANCH_CLI_NO_FMT should disable formatting");
    anch::ut::assertTrue(formatted("ANCH_CLI_NO_FMT", "0"), "Only 1 disables formatting");
  }

  void
  testNoFormatVariable() {
    const bool disabled = std::exchange(Formatter::DISABLED, false);
    ::unsetenv("ANCH_CLI_NO_FMT");
    anch::cli::manageEnvNoFormat();
    const bool unset = Formatter::DISABLED;
    ::setenv("ANCH_CLI_NO_FMT", "0", 1);
    anch::cli::manageEnvNoFormat();
    const bool zero = Formatter::DISABLED;
    ::setenv("ANCH_CLI_NO_FMT", "1", 1);
    anch::cli::manageEnvNoFormat();
    const bool one = Formatter::DISABLED;
    ::unsetenv("ANCH_CLI_NO_FMT");
    Formatter::DISABLED = disabled;
    anch::ut::assertTrue(!unset && !zero && one, "Only 1 disables formatting");
  }

}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH CLI utils unit tests")
    .description("Test AnCH CLI binding functions and argument handler")
    .add("numbers", testNumbers)
    .add("output-file", testOutputFile)
    .add("repeated-flag", testRepeatedFlag)
    .add("repeated-value", testRepeatedValue)
    .add("multi-positional-last", testMultiPositionalLast)
    .add("end-of-options", testEndOfOptions)
    .add("user-no-term-fmt", testUserNoTermFmt)
    .add("formatter-no-terminal", testFormatterNoTerminal)
    .add("integers", testIntegers)
    .add("texts-and-collections", testTextsAndCollections)
    .add("input-file", testInputFile)
    .add("output-mode", testOutputMode)
    .add("formatter-colors", testFormatterColors)
    .add("formatter-last-color", testFormatterLastColor)
    .add("formatter-effects", testFormatterEffects)
    .add("formatter-terminal", testFormatterTerminal)
    .add("no-format-variable", testNoFormatVariable)
    ;
}
