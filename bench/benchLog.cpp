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
#include "bench.hpp"

#include <filesystem>
#include <map>
#include <string>

#include "log/logger.hpp"
#include "log/lowPriorityWriter.hpp"
#include "log/stream.hpp"
#include "log/threadSafeWriter.hpp"
#include "log/writer.hpp"

#include "conf/section.hpp"

using anch::log::Level;
using anch::log::Logger;

namespace {

  /*! Pattern of the benchmarks: date with milliseconds, thread, level, logger and message */
  const std::string PATTERN = "$D{%Y-%m-%d %H:%M:%S.%s} [$t] $p $c - $m";

  /*!
   * \brief Writer which formats messages without writing them: cost of logging without output
   *
   * The line is reused between messages, as in the file and console writers.
   */
  class FormatWriter: public anch::log::Writer {
  private:
    std::string _line;

  public:
    explicit FormatWriter(const anch::conf::Section& conf): anch::log::Writer(conf), _line() {
    }

    void
    write(const anch::log::Record& record) override {
      _line.clear();
      format(record, _line);
      anch::bench::keep(_line);
    }
  };

  anch::conf::Section
  section(const std::map<std::string, std::string>& values) {
    anch::conf::Section res;
    for(const auto& [key, value] : values) {
      res.putValue(key, value);
    }
    return res;
  }

}

int
main(int argc, char** argv) {
  anch::bench::Runner runner("anch-log", argc, argv);
  const std::string id = "2f1d3a6e-6b5c-4d2a-9e1f-0a1b2c3d4e5f";

  // Formatting only +
  {
    FormatWriter writer(section({{"pattern", PATTERN}}));
    Logger logger("anch::bench::customers", Level::INFO, {&writer});
    runner.run("logger/disabled-level", [&logger, &id]() {
      logger.debug("Customer ", id, " found in ", 42, " us");
    });
    runner.run("logger/variadic-format", [&logger, &id]() {
      logger.info("Customer ", id, " found in ", 42, " us");
    });
    runner.run("logger/stream-format", [&logger, &id]() {
      logger << anch::log::lvl::info << "Customer " << id << " found in " << 42 << " us";
    });
    FormatWriter messageWriter(section({{"pattern", "$m"}}));
    Logger messageLogger("anch::bench::customers", Level::INFO, {&messageWriter});
    runner.run("logger/variadic-message-pattern", [&messageLogger, &id]() {
      messageLogger.info("Customer ", id, " found in ", 42, " us");
    });
  }
  {
    FormatWriter writer(section({{"format", "logstash"}}));
    Logger logger("anch::bench::customers", Level::INFO, {&writer});
    runner.run("logger/variadic-logstash", [&logger, &id]() {
      logger.info("Customer ", id, " found in ", 42, " us");
    });
  }
  // Formatting only -

  // Files +
  const std::string path = "./anch-bench-log.log";
  {
    anch::log::ThreadSafeWriter writer(section({{"path", path}, {"pattern", PATTERN}, {"max-size", "64M"}, {"max-rotate-files", "0"}}));
    Logger logger("anch::bench::customers", Level::INFO, {&writer});
    runner.run("logger/file", [&logger, &id]() {
      logger.info("Customer ", id, " found in ", 42, " us");
    });
    runner.runThreads("logger/file-4-threads", 4, 20'000, [&logger, &id]() {
      logger.info("Customer ", id, " found in ", 42, " us");
    });
  }
  {
    anch::log::LowPriorityWriter writer(section({{"path", path}, {"pattern", PATTERN}, {"max-size", "64M"}, {"max-rotate-files", "0"}}));
    Logger logger("anch::bench::customers", Level::INFO, {&writer});
    runner.run("logger/low-priority-file", [&logger, &id]() {
      logger.info("Customer ", id, " found in ", 42, " us");
    });
    runner.runThreads("logger/low-priority-file-4-threads", 4, 20'000, [&logger, &id]() {
      logger.info("Customer ", id, " found in ", 42, " us");
    });
  }
  std::filesystem::remove(path);
  // Files -

  return runner.finish();
}
