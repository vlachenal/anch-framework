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

## AI assisted development

Since version 0.2, part of the work (analyses, bug fixes, rewrites, tests, CI and documentation) has been done with [Claude Code](https://claude.com/claude-code), Anthropic's AI assistant. Design decisions remain the maintainer's. Commits written with the assistant carry a `Co-Authored-By: Claude` trailer.

## License

LGPL v3 (see [COPYING.LESSER](COPYING.LESSER)).
