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

#include <cstdlib>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using anch::cli::App;
using anch::cli::Arg;

namespace {

  /*! Exit code when the handler does not stop the program */
  constexpr int HANDLED = 42;

  /*! Application and its arguments */
  struct Program {
    App app;
    std::vector<Arg> args;
  };

  void
  ignore(const std::string&) {
    // Nothing to do
  }

  void
  fail(const std::string&) {
    throw std::runtime_error("handler error");
  }

  const std::map<std::string, Program> PROGRAMS{
    {"full", {
	{
	  .name = "My app",
	  .description = "What it does",
	  .version = "1.2",
	  .author = "Me",
	  .copyright = "2027",
	  .licence = "LGPL"
	},
	{
	  {.handler = ignore, .sopt = 'b'},
	  {.handler = ignore, .lopt = "long", .value = true, .multi = true, .description = "Long option"},
	  {.handler = ignore, .sopt = 'a', .lopt = "all", .value = true, .name = "VALUE",
	   .description = "All", .example = "x"},
	  {.handler = ignore, .lopt = "other", .value = true, .name = "O", .multi = true},
	  {.handler = ignore, .name = "FIRST"},
	  {.handler = ignore, .multi = true}
	}
      }},
    {"empty", {}},
    {"version", {{.version = "1.2"}, {}}},
    {"short", {{.version = "1"}, {{.handler = ignore, .sopt = 'h'}, {.handler = ignore, .sopt = 'v'}}}},
    {"long", {{.version = "1"}, {{.handler = ignore, .lopt = "help"}, {.handler = ignore, .lopt = "version"}}}},
    {"replaced", {{.version = "1"}, {
	  {.handler = ignore, .sopt = 'h', .lopt = "help"},
	  {.handler = ignore, .sopt = 'v', .lopt = "version"},
	  {.handler = ignore, .lopt = "no-term-fmt"}
	}}},
    {"errors", {{}, {
	  {.handler = fail, .sopt = 'e'},
	  {.handler = ignore, .sopt = 'm', .value = true, .mandatory = true}
	}}}
  };

}

/*!
 * Handle a command line, in a program which ends with the code 42 when the handler does not stop it (executed by
 * anch-cli-args-test, where a test can not call \c exit )
 *
 * \c anch-cli-handle <program> [arguments]
 */
int
main(int argc, char** argv) {
  const auto program = argc > 1 ? PROGRAMS.find(argv[1]) : PROGRAMS.end();
  if(program == PROGRAMS.end()) {
    std::cerr << "Unknown program" << std::endl;
    return EXIT_FAILURE;
  }
  argv[1] = argv[0];
  anch::cli::ArgHandler handler(program->second.app, program->second.args);
  handler.handle(argc - 1, argv + 1);
  return HANDLED;
}
