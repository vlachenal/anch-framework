# anch-framework
AnCH Framework - Another C++ Hack "Framework"

AnCH framework is a set of small and independent C++ libraries for common programming needs (command line, configuration, logging, events, JSON, SQL, REST, cryptography, UUID, network, dates, unit tests, ...). Features are implemented to be used as simply as possible.

This framework is also a playground for new C++ standards: version 0.4 targets C++23 (GCC 13 or later, CMake 3.25 or later). Only POSIX systems are supported.

```sh
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Presets use the Ninja generator (`ninja` package, `ninja-build` on Debian and Ubuntu): builds use every processor by default. Build directories configured with another generator (`build/<preset>`) have to be removed before. To limit parallelism:

```sh
cmake --build --preset release -j 4                   # ninja -j4
cmake --build --preset release -- -l12                # ninja options after '--' (-l: load limit, not supported by CMake)
```

Test presets already run tests in parallel (`"jobs": 0`: parallelism without limit ; `ctest --preset release -j "$(nproc)"` limits it to the number of processors).

Doxygen documentation can be found on [project home page](https://vlachenal.github.io/anch-framework/).

## Benchmark

[webservices-bench-cpp](https://github.com/vlachenal/webservices-bench-cpp) (server, nginx module) and [webservices-bench-client-cpp](https://github.com/vlachenal/webservices-bench-client-cpp) (client) implement the [webservices-bench](https://github.com/vlachenal/webservices-bench) API with AnCH libraries (REST, JSON, Protocol Buffers, Thrift, SQL). Their comparison with the Java implementation on PostgreSQL, with what AnCH could improve, is in [results-java-vs-cpp.md](https://github.com/vlachenal/webservices-bench/blob/master/results-java-vs-cpp.md).

Against the Java implementation (Spring Boot), on the same desktop (AMD Ryzen 7 7800X3D) and PostgreSQL database, with AnCH after its performance work (3003 calls per test suite, medians of 3 runs, [details](https://github.com/vlachenal/webservices-bench/blob/master/results-java-vs-cpp-desktop-full.md)):

| Calls/s (C++ / Java) | 1 simultaneous call | 8 simultaneous calls | 16 simultaneous calls | 64 simultaneous calls |
|---|---:|---:|---:|---:|
| REST (JSON) | 2 069 / 1 404 (×1.47) | 12 054 / 6 309 (×1.91) | 18 232 / 6 965 (×2.62) | 17 760 / 7 012 (×2.53) |
| Thrift | 1 809 / 1 590 (×1.14) | 11 178 / 7 177 (×1.56) | 16 083 / 8 564 (×1.88) | 16 923 / 9 025 (×1.88) |
| Protocol Buffers | 1 859 / 1 516 (×1.23) | 10 959 / 6 506 (×1.68) | 16 081 / 7 375 (×2.18) | 15 636 / 7 522 (×2.08) |

Java figures are those of the best server mapping (manual or MapStruct). The C++ server's peak memory is 40 to 42 MB, against 995 to 1 003 MB for the Java server. It uses 140 to 217 ms of CPU per 1000 calls, against 201 to 289 ms for the Java server. The C++ client uses 86 to 250 ms per 1000 calls, against 436 to 1 476 ms for the Java client. With pools of 80 SQL connections, the C++ stack reaches 20 277 calls/s in REST with 64 simultaneous calls (×2.94, [details](https://github.com/vlachenal/webservices-bench/blob/master/results-java-vs-cpp-desktop-pool80.md)).

## AI assisted development

Since version 0.2, part of the work (analyses, bug fixes, rewrites, tests, CI and documentation) has been done with [Claude Code](https://claude.com/claude-code), Anthropic's AI assistant. Design decisions remain the maintainer's. Commits written with the assistant carry a `Co-Authored-By: Claude` trailer.

## License

LGPL v3 (see [COPYING.LESSER](COPYING.LESSER)).
