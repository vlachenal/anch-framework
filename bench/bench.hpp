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
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "cli/args.hpp"
#include "cli/utils.hpp"

/*!
 * \brief Micro-benchmarks of AnCH framework libraries
 *
 * Each benchmark executable runs its benchmarks in rounds and prints, per operation, the median wall time, the
 * median CPU time of the measuring thread and the number of allocations (operator new calls of the measuring
 * thread, counted by allocations.cpp). Results can be appended to a CSV file and compared with a previous one.
 */
namespace anch::bench {

  /*!
   * Number of allocations made by the current thread since its start
   *
   * \return the number of operator new calls
   */
  std::uint64_t allocations() noexcept;

  /*!
   * Make the compiler consider the value as used: its computation can not be removed
   *
   * \param value the value
   */
  template<typename T>
  inline void
  keep(const T& value) noexcept {
    asm volatile("" : : "g"(&value) : "memory");
  }

  /*!
   * \brief Benchmark result
   */
  struct Result {
    /*! Wall time per operation (median of rounds) in nanoseconds */
    double wall;
    /*! CPU time of the measuring thread per operation (median of rounds) in nanoseconds */
    double cpu;
    /*! Allocations per operation */
    double allocations;
  };

  /*!
   * \brief Benchmarks runner
   *
   * Options: \c -f filter (benchmarks whose name contains the filter), \c -r rounds, \c -t round time in milliseconds,
   * \c -o CSV output file (appended), \c -b CSV baseline file (relative change of the wall time), \c -q quick run
   * (one short round: smoke test).
   */
  class Runner {

    // Attributes +
  private:
    /*! Suite name */
    std::string _suite;

    /*! Name filter */
    std::string _filter;

    /*! Number of measured rounds */
    uint32_t _rounds = 7;

    /*! Target duration of a round in milliseconds */
    uint32_t _roundTime = 100;

    /*! Quick run */
    bool _quick = false;

    /*! Processor has been warmed up */
    bool _warm = false;

    /*! CSV output */
    std::string _output;

    /*! CSV baseline */
    std::string _baselinePath;

    /*! Baseline wall times by benchmark name */
    std::map<std::string, double, std::less<>> _baseline;

    /*! Results */
    std::vector<std::pair<std::string, anch::bench::Result>> _results;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \c Runner constructor: parse command line
     *
     * \param suite the suite name
     * \param argc the number of arguments
     * \param argv the arguments
     */
    Runner(std::string_view suite, int argc, char** argv): _suite(suite) {
      anch::cli::App application = {
	.name = _suite,
	.version = "1.0.0",
	.author = "Vincent Lachenal",
	.copyright = "Copyright (C) 2026 Vincent Lachenal",
	.licence = "LGPL 3.0",
	.banner = "AnCH framework micro-benchmarks"
      };
      anch::cli::ArgHandler handler(application, {
	  {.handler = anch::cli::bindStr(_filter), .sopt = 'f', .lopt = "filter", .value = true, .name = "TEXT",
	   .description = "Run benchmarks whose name contains TEXT"},
	  {.handler = anch::cli::bindNum(_rounds), .sopt = 'r', .lopt = "rounds", .value = true, .name = "COUNT",
	   .description = "Number of measured rounds (7 by default)"},
	  {.handler = anch::cli::bindNum(_roundTime), .sopt = 't', .lopt = "round-time", .value = true, .name = "MS",
	   .description = "Duration of a round in milliseconds (100 by default)"},
	  {.handler = anch::cli::bindStr(_output), .sopt = 'o', .lopt = "output", .value = true, .name = "CSV",
	   .description = "Append results to CSV file"},
	  {.handler = anch::cli::bindStr(_baselinePath), .sopt = 'b', .lopt = "baseline", .value = true, .name = "CSV",
	   .description = "Compare wall times with CSV file results"},
	  {.handler = anch::cli::bindTrue(_quick), .sopt = 'q', .lopt = "quick", .description = "One short round (smoke test)"}
	});
      handler.handle(argc, argv);
      if(_quick) {
	_rounds = 1;
	_roundTime = 1;
      }
      _rounds = std::max<uint32_t>(_rounds, 1);
      _roundTime = std::max<uint32_t>(_roundTime, 1);
      loadBaseline();
      std::cout << std::format("{} ({} rounds of {} ms)\n", _suite, _rounds, _roundTime);
      std::cout << std::format("{:<48} {:>12} {:>12} {:>10}{}\n", "benchmark", "wall ns/op", "cpu ns/op", "allocs/op",
			       _baseline.empty() ? "" : "   vs baseline");
    }
    // Constructors -

    // Methods +
  public:
    /*!
     * Check if a benchmark is selected by the filter
     *
     * \param name the benchmark name
     *
     * \return \c true when the benchmark has to be run
     */
    bool
    selected(std::string_view name) const noexcept {
      return _filter.empty() || name.find(_filter) != std::string_view::npos;
    }

    /*!
     * Run a benchmark: the number of operations of a round is computed from a calibration run
     *
     * \param name the benchmark name
     * \param operation the operation
     */
    template<typename F>
    void
    run(std::string_view name, F&& operation) {
      if(!selected(name)) {
	return;
      }
      warmUp();
      // Calibration (and warm up): at least 1/10 of the round time
      const double roundNs = static_cast<double>(_roundTime) * 1e6;
      std::uint64_t count = 1;
      while(true) {
	const auto start = std::chrono::steady_clock::now();
	for(std::uint64_t i = 0 ; i < count ; ++i) {
	  operation();
	}
	const double elapsed = static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
	if(elapsed * 10 >= roundNs || count >= (std::uint64_t{1} << 40)) {
	  count = std::max<std::uint64_t>(1, static_cast<std::uint64_t>(static_cast<double>(count) * roundNs / std::max(elapsed, 1.0)));
	  break;
	}
	count *= 2;
      }
      // Measured rounds
      std::vector<double> walls;
      std::vector<double> cpus;
      double allocs = 0;
      for(uint32_t round = 0 ; round < _rounds ; ++round) {
	const std::uint64_t allocStart = anch::bench::allocations();
	const double cpuStart = threadCpuNs();
	const auto start = std::chrono::steady_clock::now();
	for(std::uint64_t i = 0 ; i < count ; ++i) {
	  operation();
	}
	const auto end = std::chrono::steady_clock::now();
	const double cpuEnd = threadCpuNs();
	const std::uint64_t allocEnd = anch::bench::allocations();
	const double ops = static_cast<double>(count);
	walls.push_back(static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()) / ops);
	cpus.push_back((cpuEnd - cpuStart) / ops);
	allocs = static_cast<double>(allocEnd - allocStart) / ops;
      }
      record(name, Result{median(walls), median(cpus), allocs});
    }

    /*!
     * Run a benchmark in several threads: wall time is the duration of a round divided by the number of operations
     * of every thread, CPU time and allocations are the ones of the first thread
     *
     * \param name the benchmark name
     * \param threads the number of threads
     * \param operations the number of operations of each thread in a round
     * \param operation the operation
     */
    template<typename F>
    void
    runThreads(std::string_view name, uint32_t threads, std::uint64_t operations, F&& operation) {
      if(!selected(name)) {
	return;
      }
      warmUp();
      if(_quick) {
	operations = std::max<std::uint64_t>(1, operations / 100);
      }
      std::vector<double> walls;
      std::vector<double> cpus;
      double allocs = 0;
      for(uint32_t round = 0 ; round <= _rounds ; ++round) { // first round: warm up
	double cpu = 0;
	std::uint64_t allocCount = 0;
	const auto start = std::chrono::steady_clock::now();
	{
	  std::vector<std::jthread> workers;
	  for(uint32_t t = 0 ; t < threads ; ++t) {
	    workers.emplace_back([&operation, &cpu, &allocCount, operations, t]() {
	      const std::uint64_t allocStart = anch::bench::allocations();
	      const double cpuStart = threadCpuNs();
	      for(std::uint64_t i = 0 ; i < operations ; ++i) {
		operation();
	      }
	      if(t == 0) {
		cpu = threadCpuNs() - cpuStart;
		allocCount = anch::bench::allocations() - allocStart;
	      }
	    });
	  }
	}
	const auto end = std::chrono::steady_clock::now();
	if(round == 0) {
	  continue;
	}
	const double ops = static_cast<double>(operations);
	walls.push_back(static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count()) / (ops * threads));
	cpus.push_back(cpu / ops);
	allocs = static_cast<double>(allocCount) / ops;
      }
      record(name, Result{median(walls), median(cpus), allocs});
    }

    /*!
     * Print a note (benchmark skipped, configuration, ...)
     *
     * \param message the message
     */
    void
    note(std::string_view message) const {
      std::cout << "  " << message << std::endl;
    }

    /*!
     * Write results in CSV output
     *
     * \return the process exit code
     */
    int
    finish() {
      if(_output.empty()) {
	return 0;
      }
      const bool header = !std::filesystem::exists(_output) || std::filesystem::file_size(_output) == 0;
      std::ofstream out(_output, std::ios_base::app);
      if(header) {
	out << "suite,benchmark,wall_ns,cpu_ns,allocations\n";
      }
      for(const auto& [name, result] : _results) {
	out << std::format("{},{},{:.1f},{:.1f},{:.2f}\n", _suite, name, result.wall, result.cpu, result.allocations);
      }
      return out ? 0 : 1;
    }
    // Methods -

    // Functions +
  private:
    /*!
     * Keep the processor busy before the first benchmark (frequency scaling), except in quick runs
     */
    void
    warmUp() {
      if(_warm || _quick) {
	return;
      }
      _warm = true;
      const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(3 * _roundTime);
      std::uint64_t value = 0;
      while(std::chrono::steady_clock::now() < end) {
	anch::bench::keep(++value);
      }
    }

    /*!
     * CPU time of the current thread
     *
     * \return the CPU time in nanoseconds
     */
    static double
    threadCpuNs() noexcept {
      std::timespec spec{};
      ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &spec);
      return static_cast<double>(spec.tv_sec) * 1e9 + static_cast<double>(spec.tv_nsec);
    }

    /*!
     * Median of values
     *
     * \param values the values (sorted by this function)
     *
     * \return the median
     */
    static double
    median(std::vector<double>& values) {
      std::sort(values.begin(), values.end());
      const std::size_t middle = values.size() / 2;
      return (values.size() % 2 == 1) ? values[middle] : (values[middle - 1] + values[middle]) / 2;
    }

    /*!
     * Record and print a result
     *
     * \param name the benchmark name
     * \param result the result
     */
    void
    record(std::string_view name, const anch::bench::Result& result) {
      std::string comparison;
      auto base = _baseline.find(name);
      if(base != _baseline.end() && base->second > 0) {
	comparison = std::format("   {:+.1f} %", (result.wall - base->second) * 100 / base->second);
      }
      std::cout << std::format("{:<48} {:>12.1f} {:>12.1f} {:>10.2f}{}", name, result.wall, result.cpu, result.allocations,
			       comparison) << std::endl;
      _results.emplace_back(std::string(name), result);
    }

    /*!
     * Load baseline wall times of the suite
     */
    void
    loadBaseline() {
      if(_baselinePath.empty()) {
	return;
      }
      std::ifstream input(_baselinePath);
      if(!input) {
	std::cerr << "Unable to read baseline " << _baselinePath << std::endl;
	return;
      }
      std::string line;
      while(std::getline(input, line)) {
	// suite,benchmark,wall_ns,cpu_ns,allocations
	std::vector<std::string_view> fields;
	std::string_view rest(line);
	while(true) {
	  const std::size_t comma = rest.find(',');
	  fields.push_back(rest.substr(0, comma));
	  if(comma == std::string_view::npos) {
	    break;
	  }
	  rest.remove_prefix(comma + 1);
	}
	if(fields.size() < 3 || fields[0] != _suite) {
	  continue;
	}
	try {
	  _baseline[std::string(fields[1])] = std::stod(std::string(fields[2])); // last result of a benchmark wins
	} catch(const std::exception&) {
	  // Header or invalid line
	}
      }
    }
    // Functions -

  };

}
