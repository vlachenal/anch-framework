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
#include "log/stream.hpp"
#include "log/writer.hpp"
#include "log/mdc.hpp"

#include <iomanip>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include "conf/section.hpp"

#include "ut/assert.hpp"
#include "ut/unit.hpp"

using anch::log::Level;
using anch::log::LogLine;
using anch::log::Logger;
using anch::log::MDC;
using anch::log::NoopStream;
namespace lvl = anch::log::lvl;

// Helpers +
namespace {

  /*! Writer which keeps messages with their logger and level */
  class StringWriter: public anch::log::Writer {
  public:
    std::vector<std::string> messages;
    std::vector<std::string> loggers;
    std::vector<Level> levels;

    StringWriter(): anch::log::Writer(anch::conf::Section()) {
    }

    void
    write(const anch::log::Record& record) override {
      messages.emplace_back(record.message);
      loggers.emplace_back(record.logger);
      levels.push_back(record.level);
    }
  };

  /*! Writer which always fails */
  class ThrowingWriter: public anch::log::Writer {
  public:
    ThrowingWriter(): anch::log::Writer(anch::conf::Section()) {
    }

    void
    write(const anch::log::Record&) override {
      throw std::runtime_error("write error");
    }
  };

  /*! Type whose formatting fails */
  struct Unformattable {};

  std::ostream&
  operator<<(std::ostream&, const Unformattable&) {
    throw std::runtime_error("format error");
  }

  /*! Type whose formatting logs a message */
  struct Nested {
    const Logger& logger;
  };

  std::ostream&
  operator<<(std::ostream& out, const Nested& nested) {
    nested.logger.fatal("inner ", 1);
    return out << "nested";
  }

  int calls = 0;

  int
  count() {
    return ++calls;
  }

}
// Helpers -

// Messages which must be written use FATAL level: it is never removed at compile time, whatever ANCH_LOG_MIN_LEVEL is

void
testRuntimeLevel() {
  StringWriter writer;
  Logger logger("stream", Level::FATAL, {&writer});
  logger << lvl::error << "filtered";
  anch::ut::assertThat(writer.messages.empty(), "ERROR message must be filtered, {} message(s) written", writer.messages.size());
  logger << lvl::fatal << "value=" << 42 << ' ' << 1.5;
  logger << lvl::fatal << "last";
  anch::ut::assertThat(writer.messages == std::vector<std::string>({"value=42 1.5", "last"}), "Unexpected messages: {}", writer.messages.size());
  anch::ut::assertTrue(writer.levels == std::vector<Level>({Level::FATAL, Level::FATAL}), "Unexpected levels");
  anch::ut::assertTrue(writer.loggers == std::vector<std::string>({"stream", "stream"}), "Unexpected logger names");
  anch::ut::assertTrue(!MDC.get().contains("level") && !MDC.get().contains("logger"), "Level and logger must not be put in the MDC");
}

void
testManipulators() {
  StringWriter writer;
  Logger logger("stream", Level::TRACE, {&writer});
  logger << lvl::fatal << std::hex << 255 << std::endl;
  logger << lvl::fatal << 255;
  anch::ut::assertThat(writer.messages == std::vector<std::string>({"ff\n", "255"}), "Unexpected messages: {}", writer.messages.size());
}

void
testFormatError() {
  StringWriter writer;
  Logger logger("stream", Level::TRACE, {&writer});
  logger << lvl::fatal << "before " << Unformattable{} << " after";
  anch::ut::assertThat(writer.messages.empty(), "Failed message must be dropped");
  logger << lvl::fatal << "next";
  anch::ut::assertThat(writer.messages == std::vector<std::string>({"next"}), "Next message must be written");
}

void
testWriterError() {
  StringWriter writer;
  ThrowingWriter throwing;
  Logger logger("stream", Level::TRACE, {&throwing, &writer});
  logger << lvl::fatal << "message";
  anch::ut::assertThat(writer.messages == std::vector<std::string>({"message"}), "A writer error must not prevent other writers to log");
}

void
testEvaluation() {
  StringWriter writer;
  Logger logger("stream", Level::FATAL, {&writer});
  calls = 0;
  logger << lvl::error << count();
  anch::ut::assertThat(writer.messages.empty(), "ERROR message must be filtered");
  anch::ut::assertThat(calls == 1, "Values are evaluated even when level is disabled: {} call(s)", calls);
}

template<Level L>
void
expectLine(std::vector<std::string>& expected, const std::string& message) {
  using Line = decltype(std::declval<const Logger&>() << anch::log::LevelTag<L>{});
  if constexpr (L < anch::log::MIN_LEVEL) {
    static_assert(std::is_same_v<Line, NoopStream>);
  } else {
    static_assert(std::is_same_v<Line, LogLine>);
    expected.push_back(message);
  }
}

void
testCompileLevel() {
  std::vector<std::string> expected;
  expectLine<Level::TRACE>(expected, "trace");
  expectLine<Level::DEBUG>(expected, "debug");
  expectLine<Level::INFO>(expected, "info");
  expectLine<Level::WARN>(expected, "warn");
  expectLine<Level::ERROR>(expected, "error");
  expectLine<Level::FATAL>(expected, "fatal");
  StringWriter writer;
  Logger logger("stream", Level::TRACE, {&writer});
  logger << lvl::trace << "trace";
  logger << lvl::debug << "debug";
  logger << lvl::info << "info";
  logger << lvl::warn << "warn";
  logger << lvl::error << "error";
  logger << lvl::fatal << "fatal";
  anch::ut::assertThat(writer.messages == expected, "Messages lower than ANCH_LOG_MIN_LEVEL must be removed: {} written, {} expected",
		       writer.messages.size(), expected.size());
}

template<Level L>
void
expectMessage(std::vector<std::string>& expected, const std::string& message) {
  if constexpr (L >= anch::log::MIN_LEVEL) {
    expected.push_back(message);
  }
}

void
testVariadicCompileLevel() {
  std::vector<std::string> expected;
  expectMessage<Level::TRACE>(expected, "trace 1");
  expectMessage<Level::DEBUG>(expected, "debug 2");
  expectMessage<Level::INFO>(expected, "info 3");
  expectMessage<Level::WARN>(expected, "warn 4");
  expectMessage<Level::ERROR>(expected, "error 5");
  expectMessage<Level::FATAL>(expected, "fatal 6");
  StringWriter writer;
  Logger logger("variadic", Level::TRACE, {&writer});
  calls = 0;
  logger.trace("trace ", count());
  logger.debug("debug ", count());
  logger.info("info ", count());
  logger.warn("warn ", count());
  logger.error("error ", count());
  logger.fatal("fatal ", count());
  anch::ut::assertThat(writer.messages == expected, "Messages lower than ANCH_LOG_MIN_LEVEL must be removed: {} written, {} expected",
		       writer.messages.size(), expected.size());
  anch::ut::assertThat(calls == 6, "Values are evaluated even when level is removed: {} call(s)", calls);
}

void
testVariadicReset() {
  // The thread stream is reused: its buffer and its formatting state are reset after each message
  StringWriter writer;
  Logger logger("variadic", Level::TRACE, {&writer});
  const std::string longMessage(100, 'x');
  logger.fatal(longMessage);
  logger.fatal(std::hex, 255, ' ', std::setprecision(2), 1.2345, ' ', std::setfill('0'), std::setw(4), 7);
  logger.fatal(255, ' ', 1.2345, ' ', std::setw(4), 7);
  logger.fatal("short");
  const std::vector<std::string> expected = {longMessage, "ff 1.2 0007", "255 1.2345    7", "short"};
  anch::ut::assertTrue(writer.messages == expected, "Messages are not independent");
}

void
testVariadicNested() {
  // A value whose formatting logs: the inner message gets its own stream
  StringWriter writer;
  Logger logger("variadic", Level::TRACE, {&writer});
  logger.fatal("outer ", Nested{logger}, ' ', 2);
  logger.fatal("next");
  const std::vector<std::string> expected = {"inner 1", "outer nested 2", "next"};
  anch::ut::assertThat(writer.messages == expected, "Unexpected messages: {}", writer.messages.size());
}

void
testVariadicFormatError() {
  StringWriter writer;
  Logger logger("variadic", Level::TRACE, {&writer});
  logger.fatal("before ", Unformattable{}, " after");
  anch::ut::assertThat(writer.messages.empty(), "Failed message must be dropped");
  logger.fatal("next");
  anch::ut::assertThat(writer.messages == std::vector<std::string>({"next"}), "Next message must be written");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH log stream unit tests")
    .description("Test AnCH logger stream API")
    .add("runtime-level", testRuntimeLevel)
    .add("manipulators", testManipulators)
    .add("format-error", testFormatError)
    .add("writer-error", testWriterError)
    .add("evaluation", testEvaluation)
    .add("compile-level", testCompileLevel)
    .add("variadic-compile-level", testVariadicCompileLevel)
    .add("variadic-reset", testVariadicReset)
    .add("variadic-nested", testVariadicNested)
    .add("variadic-format-error", testVariadicFormatError)
    ;
}
