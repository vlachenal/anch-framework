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
#include "log/fileWriter.hpp"
#include "log/lowPriorityWriter.hpp"
#include "log/threadSafeWriter.hpp"
#include "log/writerRegistry.hpp"
#include "log/mdc.hpp"
#include "log/levels.hpp"
#include "log/record.hpp"
#include "log/termWriter.hpp"
#include "log/fmt/messageFormatter.hpp"

#include "date/rfc3339.hpp"
#include "json/value.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "ut/unit.hpp"
#include "ut/assert.hpp"
#include "ut/threadErrors.hpp"

using anch::conf::Section;
using anch::log::FileWriter;
using anch::log::Level;
using anch::log::LowPriorityWriter;
using anch::log::MDC;
using anch::log::fmt::MessageFormatter;

namespace fs = std::filesystem;

// Helpers +
Section
makeSection(const std::map<std::string,std::string>& values) {
  Section section;
  for(const auto& [key, value] : values) {
    section.putValue(key, value);
  }
  return section;
}

// Remove log file and its archives
void
clean(const std::string& path) {
  fs::remove(path);
  for(int i = 0 ; i < 10 ; ++i) {
    fs::remove(path + "." + std::to_string(i));
  }
}

std::vector<std::string>
readLines(const std::string& path) {
  std::vector<std::string> lines;
  std::ifstream input(path);
  std::string line;
  while(std::getline(input, line)) {
    lines.push_back(line);
  }
  return lines;
}

// Lines from first to last (included) formatted on 9 digits (10 bytes with end of line)
std::vector<std::string>
numbers(int first, int last) {
  std::vector<std::string> lines;
  for(int i = first ; i <= last ; ++i) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%09d", i);
    lines.push_back(buf);
  }
  return lines;
}

void
writeNumbers(anch::log::Writer& writer, int first, int last) {
  for(const std::string& line : numbers(first, last)) {
    writer.write(anch::log::Record{"test", Level::INFO, line});
  }
}
// Helpers -

// L8: the default pattern did not write the message
void
testDefaultPattern() {
  clean("default-pattern.log");
  {
    FileWriter writer(makeSection({{"path", "./default-pattern.log"}}));
    writer.write(anch::log::Record{"test", Level::INFO, "hello"});
  }
  std::vector<std::string> lines = readLines("default-pattern.log");
  anch::ut::assertTrue(lines == std::vector<std::string>{"hello"}, "Default pattern does not write the message");
}

void
testFormatter() {
  MessageFormatter formatter("$c|$p|$m|price $5|$x");
  std::string res = formatter.formatMessage("cat", anch::log::Level::INFO, "msg");
  anch::ut::assertThat(res == "cat|INFO|msg|price $5|$x", "Formatted message is '{}'", res);
  MessageFormatter percent("%m");
  res = percent.formatMessage("cat", anch::log::Level::INFO, "msg");
  anch::ut::assertThat(res == "%m", "'%m' is not a constant: '{}'", res);
  // format appends to the line
  std::string line = "line: ";
  formatter.format(anch::log::Record{"cat", Level::ERROR, "msg"}, line);
  anch::ut::assertThat(line == "line: cat|ERROR|msg|price $5|$x", "Appended message is '{}'", line);
}

void
testMDCFormatter() {
  MDC.put("user", "alice");
  MessageFormatter formatter("$C{user}/$C{none}");
  std::string res = formatter.formatMessage("cat", anch::log::Level::INFO, "msg");
  anch::ut::assertThat(res == "alice/undefined", "Formatted message is '{}'", res);
  MDC.remove("user");
}

// L2: max-size parsing
void
testInvalidMaxSize() {
  for(const std::string size : {"2X", "", "12KB", "K", "-1", "99999999999999T"}) {
    try {
      FileWriter writer(makeSection({{"path", "./invalid.log"}, {"max-size", size}}));
      anch::ut::fail("Max size '" + size + "' has been accepted");
    } catch(const std::invalid_argument&) {
      // expected
    }
  }
  clean("invalid.log");
}

// L2: max-size without unit was ignored ("100") ; L3: archives names ; L4: number of archives
void
testRotation() {
  clean("rotation.log");
  {
    FileWriter writer(makeSection({{"path", "./rotation.log"}, {"max-size", "100"}, {"max-rotate-files", "3"}}));
    writeNumbers(writer, 0, 49); // 10 lines per file: 5 rotations
  }
  anch::ut::assertTrue(readLines("rotation.log.0") == numbers(40, 49), "Unexpected archive 0 content");
  anch::ut::assertTrue(readLines("rotation.log.1") == numbers(30, 39), "Unexpected archive 1 content");
  anch::ut::assertTrue(readLines("rotation.log.2") == numbers(20, 29), "Unexpected archive 2 content");
  anch::ut::assertFalse(fs::exists("rotation.log.3"), "More than 3 archives have been kept");
  anch::ut::assertTrue(readLines("rotation.log").empty(), "Current file is not empty");
  for(const auto& entry : fs::directory_iterator(".")) {
    std::string name = entry.path().filename().string();
    if(name.starts_with("rotation.log")) {
      anch::ut::assertThat(name == "rotation.log" || name.size() == std::string("rotation.log.0").size(), "Unexpected archive name {}", name);
    }
  }
}

// L2: '1K' was read as 1 byte and '1G' as 1 byte
void
testMaxSizeUnits() {
  clean("units-k.log");
  clean("units-g.log");
  {
    FileWriter writerK(makeSection({{"path", "./units-k.log"}, {"max-size", "1K"}}));
    FileWriter writerG(makeSection({{"path", "./units-g.log"}, {"max-size", "1G"}}));
    writeNumbers(writerK, 0, 102); // 1030 bytes: one rotation after 1024 bytes
    writeNumbers(writerG, 0, 102);
  }
  anch::ut::assertTrue(readLines("units-k.log.0") == numbers(0, 102), "1K: unexpected archive content");
  anch::ut::assertFalse(fs::exists("units-g.log.0"), "1G: file has been rotated");
  anch::ut::assertThat(readLines("units-g.log").size() == 103, "1G: {} lines instead of 103", readLines("units-g.log").size());
}

void
testNoArchive() {
  clean("no-archive.log");
  {
    FileWriter writer(makeSection({{"path", "./no-archive.log"}, {"max-size", "100"}, {"max-rotate-files", "0"}}));
    writeNumbers(writer, 0, 24);
  }
  anch::ut::assertFalse(fs::exists("no-archive.log.0"), "Archive has been created");
  anch::ut::assertTrue(readLines("no-archive.log") == numbers(20, 24), "Unexpected file content");
}

void
testDefaultArchives() {
  clean("default-archive.log");
  {
    FileWriter writer(makeSection({{"path", "./default-archive.log"}, {"max-size", "100"}}));
    writeNumbers(writer, 0, 34);
  }
  anch::ut::assertTrue(readLines("default-archive.log.0") == numbers(20, 29), "Unexpected archive content");
  anch::ut::assertFalse(fs::exists("default-archive.log.1"), "More than 1 archive has been kept");
  anch::ut::assertTrue(readLines("default-archive.log") == numbers(30, 34), "Unexpected file content");
}

// L1: low priority writer never wrote and crashed on destruction
void
testLowPriority() {
  clean("low-priority.log");
  {
    LowPriorityWriter writer(makeSection({{"path", "./low-priority.log"}}));
    std::thread other([&writer]() { writeNumbers(writer, 1000, 1999); });
    writeNumbers(writer, 0, 999);
    other.join();
  } // queued messages are written on destruction
  std::vector<std::string> lines = readLines("low-priority.log");
  anch::ut::assertThat(lines.size() == 2000, "{} lines instead of 2000", lines.size());
  for(const std::string& line : lines) {
    anch::ut::assertThat(line.size() == 9, "Malformed line '{}'", line);
  }
}

// L9: add, remove, reset and copy only applied to constants
void
testMDC() {
  anch::log::MDC_CONST["app"] = "anch";
  anch::ut::ThreadErrors errors; // failed assertions are raised again in test thread
  std::thread thread(errors.wrap([]() { // MDC is thread local: new context with constants
    MDC.add("user", "alice");
    MDC.add("user", "bob"); // add does not overwrite
    MDC.add("app", "other"); // constants can not be added
    anch::ut::assertThat(MDC.get().at("user") == "alice", "user is {}", MDC.get().at("user"));
    anch::ut::assertThat(MDC.get().at("app") == "anch", "app is {}", MDC.get().at("app"));
    MDC.remove("app"); // constants can not be removed
    anch::ut::assertTrue(MDC.get().contains("app"), "Constant has been removed");
    MDC.remove("user");
    anch::ut::assertFalse(MDC.get().contains("user"), "user has not been removed");
    MDC.put("a", "1");
    MDC.put("b", "2");
    MDC.put("c", "3");
    MDC.reset();
    anch::ut::assertThat(MDC.get().size() == 2, "{} entries after reset instead of 2", MDC.get().size());
    anch::ut::assertTrue(MDC.get().contains(anch::log::MDC_THREAD_ID) && MDC.get().contains("app"), "reset has removed thread id or constants");
    anch::log::MapDiagnosticContext other;
    other.put("x", "1");
    other.put(anch::log::MDC_THREAD_ID, "other thread");
    MDC.copy(other);
    anch::ut::assertTrue(MDC.get().at("x") == "1", "x has not been copied");
    anch::ut::assertTrue(MDC.get().at(anch::log::MDC_THREAD_ID) != "other thread", "thread id has been copied");
  }));
  thread.join();
  anch::log::MDC_CONST.erase("app");
  errors.rethrow();
}

/*!
 * Class of the file writer created according to the global options and to the ones of the writer
 *
 * \param threadSafe the global \c thread-safe option
 * \param lowPriority the global \c low-priority option
 * \param options the options of the writer
 *
 * \return \c low-priority , \c thread-safe or \c file
 */
std::string
createdWriter(bool threadSafe, bool lowPriority, std::map<std::string, std::string> options) {
  static int number = 0; // the registry returns the same writer for the same name
  options["module"] = "file";
  options["path"] = "./created-writer.log";
  anch::log::Writer* writer = anch::log::WriterRegistry::getInstance().create("created-" + std::to_string(number++),
									      threadSafe, lowPriority,
									      makeSection(options));
  if(dynamic_cast<LowPriorityWriter*>(writer) != nullptr) {
    return "low-priority";
  }
  return dynamic_cast<anch::log::ThreadSafeWriter*>(writer) != nullptr ? "thread-safe" : "file";
}

// The options of a writer were combined with the global ones: they could not disable them
void
testOptions() {
  const auto check = [](const std::string& created, const std::string& expected, std::string_view test) {
    anch::ut::assertThat(created == expected, "{}: {} instead of {}", test, created, expected);
  };
  check(createdWriter(true, false, {}), "thread-safe", "default values");
  check(createdWriter(false, false, {}), "file", "global thread-safe=false");
  check(createdWriter(false, true, {}), "low-priority", "global low-priority=true");
  check(createdWriter(true, false, {{"thread-safe", "false"}}), "file", "thread-safe=false in the writer");
  check(createdWriter(false, false, {{"thread-safe", "true"}}), "thread-safe", "thread-safe=true in the writer");
  check(createdWriter(true, true, {{"low-priority", "false"}}), "thread-safe", "low-priority=false in the writer");
  check(createdWriter(true, false, {{"low-priority", "true"}}), "low-priority", "low-priority=true in the writer");
  clean("created-writer.log");
}

// Logstash +
/*!
 * Text of a field
 *
 * \param line the line
 * \param name the field name
 *
 * \return the text
 */
std::string
textOf(const std::string& line, std::string_view name) {
  const anch::json::Value object = anch::json::parse(line);
  const anch::json::Value* field = object.find(name);
  anch::ut::assertThat(field != nullptr && field->text() != nullptr, "No text {} in {}", name, line);
  return *field->text();
}

/*!
 * Write a message in a file with the \c logstash format
 *
 * \tparam W the writer class
 *
 * \param record the message
 *
 * \return the written lines
 */
template<typename W>
std::vector<std::string>
writeLogstash(const anch::log::Record& record) {
  clean("logstash.log");
  {
    W writer(makeSection({{"path", "./logstash.log"}, {"format", "logstash"}, {"pattern", "ignored $m"}}));
    writer.write(record);
  }
  return readLines("logstash.log");
}

void
testLogstash() {
  MDC.reset();
  const auto lines = writeLogstash<FileWriter>({"org::myapp::Main", Level::INFO, "Application started"});
  anch::ut::assertThat(lines.size() == 1, "{} lines instead of 1", lines.size());
  const std::string date = textOf(lines[0], "@timestamp");
  const auto age = std::chrono::system_clock::now()
    - static_cast<std::chrono::system_clock::time_point>(anch::date::rfc3339::parseDateTime(date));
  anch::ut::assertThat(date.size() == 24 && date[19] == '.' && date.back() == 'Z', "Date {}", date);
  anch::ut::assertThat(age >= std::chrono::seconds(0) && age < std::chrono::minutes(1), "Date {} is not now", date);
  const std::string expected = R"({"@timestamp":")" + date
    + R"(","@version":"1","level":"INFO","level_value":20000,"logger_name":"org::myapp::Main","thread_name":")"
    + MDC.get().at(anch::log::MDC_THREAD_ID) + R"(","message":"Application started"})";
  anch::ut::assertThat(lines[0] == expected, "{} instead of {}", lines[0], expected);
  // Same line with the low priority writer
  const auto low = writeLogstash<LowPriorityWriter>({"org::myapp::Main", Level::INFO, "Application started"});
  anch::ut::assertThat(low.size() == 1 && low[0].substr(date.size() + 15) == expected.substr(date.size() + 15),
		       "Low priority: {}", low.empty() ? "nothing" : low[0]);
}

void
testLogstashLevels() {
  const std::map<Level, std::string> levels = {
    {Level::TRACE, R"("level":"TRACE","level_value":5000,)"},
    {Level::DEBUG, R"("level":"DEBUG","level_value":10000,)"},
    {Level::INFO, R"("level":"INFO","level_value":20000,)"},
    {Level::WARN, R"("level":"WARN","level_value":30000,)"},
    {Level::ERROR, R"("level":"ERROR","level_value":40000,)"},
    {Level::FATAL, R"("level":"FATAL","level_value":50000,)"}
  };
  for(const auto& [level, expected] : levels) {
    const auto lines = writeLogstash<FileWriter>({"test", level, "message"});
    anch::ut::assertThat(lines.size() == 1 && lines[0].contains(expected), "No {} in the line", expected);
  }
}

void
testLogstashText() {
  const std::string message = "a \"quoted\" word, C:\\temp\nsecond line\t\u00e9\u20ac";
  auto lines = writeLogstash<FileWriter>({"test", Level::INFO, message});
  anch::ut::assertThat(lines.size() == 1, "{} lines instead of 1", lines.size());
  anch::ut::assertThat(textOf(lines[0], "message") == message, "{}", lines[0]);
  lines = writeLogstash<FileWriter>({"test", Level::INFO, "caf\xE9"}); // not UTF-8
  anch::ut::assertThat(textOf(lines.at(0), "message") == "caf\uFFFD", "{}", lines.at(0));
}

void
testLogstashMDC() {
  MDC.reset();
  MDC.put("requestId", "42");
  MDC.put("user \"name\"", "al\nice");
  MDC.put("message", "from the context"); // standard fields are not replaced
  MDC.put("level", "from the context");
  const auto lines = writeLogstash<FileWriter>({"test", Level::WARN, "text"});
  MDC.reset();
  anch::ut::assertThat(lines.size() == 1, "{} lines instead of 1", lines.size());
  anch::ut::assertThat(textOf(lines[0], "requestId") == "42", "{}", lines[0]);
  anch::ut::assertThat(textOf(lines[0], "user \"name\"") == "al\nice", "{}", lines[0]);
  anch::ut::assertThat(textOf(lines[0], "message") == "text" && textOf(lines[0], "level") == "WARN", "{}", lines[0]);
  anch::ut::assertThat(!lines[0].contains("from the context") && !lines[0].contains("threadId"), "{}", lines[0]);
}

void
testLogstashConsole() {
  std::ostringstream output;
  std::streambuf* const console = std::cout.rdbuf(output.rdbuf());
  {
    anch::log::ConsoleWriter writer(makeSection({{"format", "logstash"}, {"color", "true"}})); // color is ignored
    writer.write(anch::log::Record{"test", Level::ERROR, "message"});
  }
  std::cout.rdbuf(console);
  const std::string line = output.str();
  anch::ut::assertThat(line.starts_with("{") && line.ends_with("}\n"), "{}", line);
  anch::ut::assertThat(textOf(line.substr(0, line.size() - 1), "message") == "message", "{}", line);
}

void
testUnknownFormat() {
  try {
    FileWriter writer(makeSection({{"path", "./unknown-format.log"}, {"format", "xml"}}));
  } catch(const std::invalid_argument& e) {
    anch::ut::assertThat(std::string_view(e.what()).contains("xml"), "{}", e.what());
    return;
  }
  anch::ut::fail("Unknown format should be refused");
}
// Logstash -

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH log writers unit tests")
    .description("Test AnCH log writers, formatters and MDC")
    .add("default-pattern", testDefaultPattern)
    .add("formatter", testFormatter)
    .add("mdc-formatter", testMDCFormatter)
    .add("invalid-max-size", testInvalidMaxSize)
    .add("rotation", testRotation)
    .add("max-size-units", testMaxSizeUnits)
    .add("no-archive", testNoArchive)
    .add("default-archives", testDefaultArchives)
    .add("low-priority-writer", testLowPriority)
    .add("mdc", testMDC)
    .add("options", testOptions)
    .add("logstash", testLogstash)
    .add("logstash-levels", testLogstashLevels)
    .add("logstash-text", testLogstashText)
    .add("logstash-mdc", testLogstashMDC)
    .add("logstash-console", testLogstashConsole)
    .add("unknown-format", testUnknownFormat)
    ;
}
