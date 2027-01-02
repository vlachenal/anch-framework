/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2027 Vincent Lachenal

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
#include "cli/args.hpp"
#include "cli/formatter.hpp"
#include "cli/utils.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::cli::App;
using anch::cli::Arg;
using anch::cli::ArgHandler;

namespace {

  /*! Command line: the executable and its arguments */
  class CommandLine {
  private:
    std::vector<std::string> _args;
    std::vector<char*> _argv;

  public:
    CommandLine(std::vector<std::string> args): _args(std::move(args)), _argv() {
      _args.insert(_args.begin(), "/usr/bin/prog");
      for(std::string& arg : _args) {
	_argv.push_back(arg.data());
      }
      _argv.push_back(NULL);
    }

    int
    argc() const {
      return static_cast<int>(_args.size());
    }

    char**
    argv() {
      return _argv.data();
    }
  };

  void
  parse(ArgHandler& handler, std::vector<std::string> args) {
    CommandLine line(std::move(args));
    handler.parse(line.argc(), line.argv());
  }

  /*! Check that std::invalid_argument is raised with a message */
  void
  expectInvalid(const std::function<void()>& func, std::string_view expected) {
    try {
      func();
    } catch(const std::invalid_argument& e) {
      anch::ut::assertThat(std::string_view(e.what()) == expected, "Error '{}' instead of '{}'", e.what(), expected);
      return;
    }
    anch::ut::fail("Error '" + std::string(expected) + "' expected");
  }

  /*! End of a process */
  struct Exit {
    int code = -1;
    std::string out;
    std::string err;
  };

  std::string
  content(std::FILE* file) {
    std::rewind(file);
    std::string res;
    for(int c = std::fgetc(file) ; c != EOF ; c = std::fgetc(file)) {
      res += static_cast<char>(c);
    }
    std::fclose(file);
    return res;
  }

  /*! Handle the command line of a program of \c anch-cli-handle , in another process */
  Exit
  handle(std::vector<std::string> args) {
    std::FILE* out = std::tmpfile();
    std::FILE* err = std::tmpfile();
    anch::ut::assertTrue(out != NULL && err != NULL, "Temporary files can not be created");
    const std::string program = std::filesystem::read_symlink("/proc/self/exe").parent_path() / "anch-cli-handle";
    CommandLine line(std::move(args));
    const pid_t pid = ::fork();
    if(pid == 0) {
      ::dup2(::fileno(out), STDOUT_FILENO);
      ::dup2(::fileno(err), STDERR_FILENO);
      ::execv(program.data(), line.argv());
      ::_exit(127);
    }
    Exit res;
    int status = 0;
    anch::ut::assertTrue(pid > 0 && ::waitpid(pid, &status, 0) == pid && WIFEXITED(status), program + " failure");
    res.code = WEXITSTATUS(status);
    res.out = content(out);
    res.err = content(err);
    return res;
  }

  void
  expectContains(const std::string& text, std::string_view expected) {
    anch::ut::assertThat(text.find(expected) != std::string::npos, "'{}' not found in '{}'", expected, text);
  }

  void
  ignore(const std::string&) {
    // Nothing to do
  }

  /*! Invalid declarations of arguments */
  void
  testRegistration() {
    ArgHandler handler(std::vector<Arg>{{.handler = ignore, .sopt = 'a', .lopt = "all"}});
    auto add = [&handler](Arg arg) { return [&handler, arg]() mutable { handler.arg(arg); }; };
    expectInvalid(add({.handler = {}, .sopt = 'b'}), "Argument has to have handling function");
    expectInvalid(add({.handler = ignore, .sopt = 'a'}), "-a has already been registered");
    expectInvalid(add({.handler = ignore, .lopt = "all"}), "--all has already been registered");
    const App app{.name = "app"};
    const std::function<void(std::istream&)> pipe = [](std::istream&) {};
    expectInvalid([&] {
      ArgHandler pipes(app, {
	  {.handler = ignore, .sopt = 'a', .pipe = pipe},
	  {.handler = ignore, .sopt = 'b', .pipe = pipe}
	});
      CommandLine line({});
      pipes.handle(line.argc(), line.argv());
    }, "Only one 'pipe' option can be declared");
  }

  /*! Short options can be grouped, long ones can not */
  void
  testOptions() {
    bool a = false;
    bool b = true;
    std::string value;
    std::vector<std::string> values;
    ArgHandler handler(std::vector<Arg>{
	{.handler = anch::cli::bindTrue(a), .sopt = 'a'},
	{.handler = anch::cli::bindFalse(b), .sopt = 'b', .lopt = "no-b"},
	{.handler = anch::cli::bindStr(value), .sopt = 'v', .lopt = "value", .value = true},
	{.handler = anch::cli::bindCol(values), .sopt = 'm', .lopt = "multi", .value = true, .multi = true}
      });
    parse(handler, {"-ab", "--value", "-a", "-m", "1", "--multi", "2", "-m", "3"});
    anch::ut::assertTrue(a && !b, "Grouped options have not been found");
    anch::ut::assertThat(value == "-a", "Value is '{}'", value);
    anch::ut::assertThat(values == std::vector<std::string>{"1", "2", "3"}, "{} values", values.size());
    handler.check();
  }

  /*! Invalid command lines */
  void
  testInvalidOptions() {
    std::string value;
    auto parser = [&value](std::vector<std::string> args) {
      return [&value, args] {
	ArgHandler handler(std::vector<Arg>{
	    {.handler = ignore, .sopt = 'a'},
	    {.handler = anch::cli::bindStr(value), .sopt = 'v', .lopt = "value", .value = true}
	  });
	parse(handler, args);
      };
    };
    expectInvalid(parser({"-x"}), "Unknown argument -x");
    expectInvalid(parser({"-ax"}), "Unknown argument -x");
    expectInvalid(parser({"--unknown"}), "Unknown argument --unknown");
    expectInvalid(parser({"file"}), "Unknown argument file");
    expectInvalid(parser({"-av", "1"}), "Argument v consumes value and is defined in multiple arguments list: -av");
    expectInvalid(parser({"-v"}), "No more argument for option v which needs value");
    expectInvalid(parser({"--value"}), "No more argument for option value which needs value");
    expectInvalid(parser({"-v", "1", "-v", "2"}), "Argument -v|--value has already been found");
    ArgHandler positional(std::vector<Arg>{{.handler = anch::cli::bindStr(value)}});
    expectInvalid([&positional] { parse(positional, {"1", "2"}); }, "Too many positional arguments");
    anch::ut::assertThat(value == "1", "Value is '{}'", value);
  }

  /*! Arguments which are not given */
  void
  testMissing() {
    ArgHandler handler(std::vector<Arg>{
	{.handler = ignore, .sopt = 'a', .mandatory = true},
	{.handler = ignore, .lopt = "b", .value = true, .mandatory = true},
	{.handler = ignore, .sopt = 'c', .lopt = "cc", .value = true, .name = "C", .mandatory = true},
	{.handler = ignore, .sopt = 'd'},
	{.handler = ignore, .name = "POS"},
	{.handler = ignore}
      });
    expectInvalid([&handler] { handler.check(); }, "-a, --b ARG, -c --cc C, POS, ARG");
    parse(handler, {"--b", "1", "-a", "pos"});
    expectInvalid([&handler] { handler.check(); }, "-c --cc C, ARG");
  }

  /*! Standard streams are used when their options are not given */
  void
  testStandardStreams() {
    std::shared_ptr<std::istream> in;
    std::shared_ptr<std::ostream> out;
    const std::vector<Arg> options{
      {.handler = anch::cli::bindIFS(in), .sopt = 'i', .value = true, .pipe = anch::cli::bindPipe(in)},
      {.handler = anch::cli::bindOFS(out), .sopt = 'o', .value = true, .cout = anch::cli::bindCout(out)}
    };
    ArgHandler standard(options);
    parse(standard, {});
    standard.check();
    anch::ut::assertTrue(in && in->rdbuf() == std::cin.rdbuf(), "Input is not the standard one");
    anch::ut::assertTrue(out && out->rdbuf() == std::cout.rdbuf(), "Output is not the standard one");
    std::ofstream("args-in.txt") << "content";
    ArgHandler files(options);
    parse(files, {"-i", "args-in.txt", "-o", "args-out.txt"});
    files.check();
    std::string text;
    *in >> text;
    anch::ut::assertThat(text == "content", "Input is '{}'", text);
    anch::ut::assertTrue(out->rdbuf() != std::cout.rdbuf(), "Output should be the file");
  }

  /*! Help: usage, options in alphabetical order with their values, descriptions and examples */
  void
  testHelp() {
    const std::string expected = "My app, version 1.2\n"
      "Usage: prog [OPTIONS] FIRST ARG1+\n"
      "What it does\n"
      "OPTIONS:\n"
      "  --long         ARG+   Long option\n"
      "  --no-term-fmt         Disable AnCH CLI formatting\n"
      "  --other        O+     \n"
      "  -a|--all       VALUE  All\n"
      "                        Example: x\n"
      "  -b                    \n"
      "  -h|--help             Print help and exit\n"
      "  -v|--version          Print version and exit\n";
    for(const std::string option : {"-h", "--help"}) {
      const Exit exit = handle({"full", option});
      anch::ut::assertThat(exit.code == 0, "Exit code is {}", exit.code);
      anch::ut::assertThat(exit.out == expected, "Help is '{}' instead of '{}'", exit.out, expected);
      anch::ut::assertThat(exit.err.empty(), "Error output is '{}'", exit.err);
    }
  }

  /*! Help with formatting: escape sequences do not change the alignment */
  void
  testFormattedHelp() {
    ArgHandler handler(App{.name = "app"}, {
	{.handler = ignore, .sopt = 'a', .description = "A"},
	{.handler = ignore, .lopt = "bb", .description = "B"},
	{.handler = ignore, .sopt = 'c', .lopt = "cc", .description = "C"}
      });
    std::ostringstream plain;
    handler.printHelp(plain);
    anch::cli::Formatter::DISABLED = false;
    std::ostringstream out;
    handler.printHelp(out);
    anch::cli::Formatter::DISABLED = true;
    const std::string formatted = out.str();
    expectContains(formatted, "\033[4m-c\033[24m|\033[4m--cc\033[24m");
    std::string text;
    for(std::size_t i = 0 ; i < formatted.size() ; ++i) {
      if(formatted[i] == '\033') {
	i = formatted.find_first_of("mK", i);
      } else {
	text += formatted[i];
      }
    }
    auto line = [](const std::string& help, std::string_view description) {
      std::istringstream lines(help);
      for(std::string res ; std::getline(lines, res) ;) {
	if(res.ends_with(description)) {
	  return res;
	}
      }
      return std::string("not found");
    };
    for(const std::string_view description : {"  A", "  B", "  C"}) {
      const std::string found = line(text, description);
      anch::ut::assertThat(found == line(plain.str(), description), "Line '{}' instead of '{}'", found,
			   line(plain.str(), description));
    }
  }

  /*! Options of the application which have the names of the default ones */
  void
  testDefaultOptions() {
    const std::string both = handle({"short", "--help"}).out;
    expectContains(both, "\n  --help ");
    expectContains(both, "\n  --version ");
    const std::string names = handle({"long", "-h"}).out;
    expectContains(names, "\n  -h ");
    expectContains(names, "\n  -v ");
    // No version: no option to print it
    const std::string none = handle({"empty", "-h"}).out;
    anch::ut::assertThat(none.starts_with("prog\nUsage: prog [OPTIONS]\n"), "Unexpected help '{}'", none);
    anch::ut::assertThat(none.find("version") == std::string::npos, "Unexpected version in '{}'", none);
    // Every default option is replaced
    const Exit exit = handle({"replaced", "-h", "-v", "--help", "--version", "--no-term-fmt"});
    anch::ut::assertThat(exit.code == 42 && exit.out.empty(), "Exit code is {} with output '{}'", exit.code, exit.out);
  }

  /*! Version, with and without the other informations of the application */
  void
  testVersion() {
    Exit exit = handle({"full", "-v"});
    anch::ut::assertThat(exit.code == 0, "Exit code is {}", exit.code);
    anch::ut::assertThat(exit.out == "My app, version 1.2\n\nCopyright © 2027\nLicence: LGPL\nAuthor: Me\n",
			 "Version is '{}'", exit.out);
    exit = handle({"version", "--version"});
    anch::ut::assertThat(exit.code == 0 && exit.out == "prog, version 1.2\n\n", "Version is '{}'", exit.out);
  }

  /*! Banner: a text, a file, a file which can not be read, an empty file */
  void
  testBanner() {
    auto banner = [](const App& app) {
      std::ostringstream out;
      ArgHandler(app).printBanner(out);
      return out.str();
    };
    std::ofstream("args-banner.txt") << "From file";
    std::ofstream("args-empty.txt").flush();
    anch::ut::assertTrue(banner({}).empty(), "No banner expected");
    anch::ut::assertTrue(banner({.banner = "Text"}) == "Text\n", "Text banner");
    anch::ut::assertTrue(banner({.bannerPath = "args-banner.txt"}) == "From file\n", "File banner");
    anch::ut::assertTrue(banner({.bannerPath = "args-empty.txt"}) == "\n", "Empty banner");
    // The text replaces the file, which is not read
    for(const std::string file : {"args-banner.txt", "does-not-exist.txt"}) {
      const std::string both = banner({.banner = "Text", .bannerPath = file});
      anch::ut::assertThat(both == "Text\n", "Text and file banner: '{}'", both);
    }
    const std::string missing = banner({.bannerPath = "does-not-exist.txt"});
    anch::ut::assertThat(missing == "Can not read \"does-not-exist.txt\"\n", "Missing banner: '{}'", missing);
  }

  /*! Errors: message and help on the error output, one exit code for each kind of error */
  void
  testExitCodes() {
    auto check = [](std::vector<std::string> args, int code, std::string_view message) {
      args.insert(args.begin(), "errors");
      const Exit exit = handle(std::move(args));
      anch::ut::assertThat(exit.code == code, "Exit code is {} instead of {}", exit.code, code);
      anch::ut::assertThat(exit.out.empty(), "Output is '{}'", exit.out);
      if(message.empty()) {
	anch::ut::assertThat(exit.err.empty(), "Error output is '{}'", exit.err);
      } else {
	expectContains(exit.err, std::string(message) + "\nprog\nUsage: prog [OPTIONS]\n");
      }
    };
    check({"-x"}, 1, "Invalid arguments: Unknown argument -x");
    check({}, 2, "Missing arguments: -m ARG");
    check({"-e"}, 3, "Error while handling argument: handler error");
    check({"-m", "1", "--no-term-fmt"}, 42, "");
  }

}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH CLI arguments unit tests")
    .description("Test AnCH CLI arguments handler")
    .initialize([] { anch::cli::Formatter::DISABLED = true; })
    .add("registration", testRegistration)
    .add("options", testOptions)
    .add("invalid-options", testInvalidOptions)
    .add("missing", testMissing)
    .add("standard-streams", testStandardStreams)
    .add("help", testHelp)
    .add("formatted-help", testFormattedHelp)
    .add("default-options", testDefaultOptions)
    .add("version", testVersion)
    .add("banner", testBanner)
    .add("exit-codes", testExitCodes)
    ;
}
