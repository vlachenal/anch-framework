# anch-framework
AnCH Framework - Another C++ Hack "Framework"

AnCH framework is a set of small and independent C++ libraries for common programming needs (command line, configuration, logging, events, JSON, SQL, REST, cryptography, UUID, network, dates, unit tests, ...). Features are implemented to be used as simply as possible.

This framework is also a playground for new C++ standards: version 0.2 targets C++23 (GCC 13 or later, CMake 3.25 or later). Only POSIX systems are supported.

```sh
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Builds are run by `make` (CMake "Unix Makefiles" generator): GCC compiles one source file per process, parallel builds come from `make` jobs. To use every processor:

```sh
cmake --build --preset release -j "$(nproc)"          # make -j<n>
cmake --build --preset release -- -j12 -l12           # make options after '--' (-l: load limit, not supported by CMake)
export CMAKE_BUILD_PARALLEL_LEVEL="$(nproc)"          # in a shell profile: every 'cmake --build' is parallel
```

Test presets already run tests in parallel (`"jobs": 0`: parallelism without limit ; `ctest --preset release -j "$(nproc)"` limits it to the number of processors).

Doxygen documentation can be found on [project home page](https://vlachenal.github.io/anch-framework/).

## AI assisted development

Since version 0.2, part of the work (analyses, bug fixes, rewrites, tests, CI and documentation) has been done with [Claude Code](https://claude.com/claude-code), Anthropic's AI assistant. Design decisions remain the maintainer's. Commits written with the assistant carry a `Co-Authored-By: Claude` trailer.

## License

LGPL v3 (see [COPYING.LESSER](COPYING.LESSER)).
