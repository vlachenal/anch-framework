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

Against the Java implementation (Spring Boot), on the same machine and PostgreSQL database (3003 calls per test suite, medians of 3 runs):

| Calls/s (C++ / Java) | 1 simultaneous call | 4 simultaneous calls | 8 simultaneous calls |
|---|---:|---:|---:|
| REST (JSON) | 1 302 / 1 102 (×1.18) | 4 843 / 3 192 (×1.52) | 7 206 / 3 919 (×1.84) |
| Thrift | 1 246 / 1 320 (×0.94) | 4 304 / 3 920 (×1.10) | 6 722 / 4 811 (×1.40) |
| Protocol Buffers | 1 279 / 1 208 (×1.06) | 4 397 / 3 317 (×1.33) | 6 609 / 4 173 (×1.58) |

Java figures are those of the best server mapping (manual or MapStruct). The C++ server's peak memory is 35 to 36 MB, against 751 to 762 MB for the Java server. It uses 253 to 451 ms of CPU per 1000 calls, against 278 to 481 ms for the Java server. The C++ client uses 190 to 295 ms per 1000 calls, against 551 to 1 561 ms for the Java client.

## AI assisted development

Since version 0.2, part of the work (analyses, bug fixes, rewrites, tests, CI and documentation) has been done with [Claude Code](https://claude.com/claude-code), Anthropic's AI assistant. Design decisions remain the maintainer's. Commits written with the assistant carry a `Co-Authored-By: Claude` trailer.

## License

LGPL v3 (see [COPYING.LESSER](COPYING.LESSER)).
