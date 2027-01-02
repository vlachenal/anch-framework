# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Overview

AnCH Framework ("Another C++ Hack") is a set of small, independent C++ libraries (CLI, configuration, logging, events, JSON, YAML, XML / XSD, CSV, codecs, REST, messaging, cache, SQL, crypto / TLS, UUID, network, dates, ...). It is also a playground for new C++ standards: **C++23, GCC >= 13 and Clang**. POSIX only (`ANCH_POSIX`; `ANCH_WINDOWS` paths are not maintained). License: LGPLv3, each source file starts with the LGPL header.

Module details (design, options, drivers, limits) are in each module's `anch-<name>.dox` page, its `*.todo` design notes and its `CMakeLists.txt`: read them before working on a module.

## Build

Single CMake project (CMake >= 3.25): the root `CMakeLists.txt` adds every module in dependency order; modules depend on each other through targets (`anch::utils`, `anch::conf`, ...). Presets (`CMakePresets.json`, build dirs `build/<preset>`): `release`, `debug`, `no-db`, `asan` (GCC Debug), `asan-clang` (Clang `-O2`), `tsan` (suppressions: `cmake/sanitizers/tsan.supp`), `clang`, `coverage` (`cmake/coverage-report.sh`), `fuzz` (libFuzzer targets of `fuzz/`), `bench` (micro-benchmarks of `bench/`, method and results in `performance.todo`).

```sh
cmake --preset debug                                    # configure
cmake --build --preset debug                            # build everything
cmake --build --preset debug --target anch-conf-parse   # build one target
ctest --preset debug -j "$(nproc)"                      # run all tests
ctest --preset debug -L conf                            # one module (label = module name without 'anch-')
ctest --preset debug -R anch-conf-pattern               # tests by name
```

- **Helpers** (`cmake/AnchHelpers.cmake`): `anch_add_library()` (target `anch-<name>`, alias `anch::<name>`, include dir `inc/`, sources `src/*.cpp`, install rules), `anch_add_executable()`, `anch_copy_test_files()`, `anch_add_example()`. A module's `CMakeLists.txt` only lists dependencies and definitions; tests are in `<module>/test/CMakeLists.txt`.
- **Options** are declared once, with their description, in the root `CMakeLists.txt`: optional modules (`ANCH_BUILD_<MODULE>`, `ANCH_JSON_JWT`; all ON except APP), drivers and plugins (`ANCH_SQL_*`, `ANCH_MSG_*`, `ANCH_CACHE_*`, `ANCH_CODEC_*`, `ANCH_REST_*`: skipped with a status message when their packages are missing, tests use the `*_ENABLED` variables), features (`ANCH_UUID`, `ANCH_DATE`, `ANCH_CPU_*`, ...). `ANCH_CRYPTO_EXPERIMENTAL` is ON in `debug` and its children only; `ANCH_NATIVE_ARCH` stays OFF (ccache is shared between CI runners with different CPUs).
- **Internal libraries** (object libraries compiled in their consumers, neither installed nor exported): `anch-codegen/` (C++ names, literals, Doxygen comments of the anch-oas and anch-xsd generators), `anch-redis/` (Redis client of the anch-msg and anch-cache Redis drivers). All their headers are in `internal-inc/`.
- **Drivers** are loaded with `dlopen("libanch-<module>-<driver>.so")`: anch-sql (`libanch-<driver>.so`), anch-msg (`ConnectionFactory`), anch-cache (`StoreFactory`), anch-log (`WriterRegistry`). Tests set `LD_LIBRARY_PATH` to the build `lib/`.
- Warnings are errors (`-Wconversion`, `-Wsign-conversion`, ...): implicit narrowing / sign conversions break the build. Hardening options are in `ANCH_HARDENING`; no `-ftrapv` (too slow): signed overflows are checked by UBSan in `asan`, `asan-clang` and `fuzz`.
- Definitions used by public headers (`ANCH_POSIX`, `ANCH_UUID`, `ANCH_DATE`, `ANCH_SQL_*`, ...) are PUBLIC target definitions, never `add_definitions()`.
- Non-template functions defined in headers (`impl/` files) must be `inline`.
- Hidden symbols visibility (`CXX_VISIBILITY_PRESET hidden`): public classes, free functions and `extern` variables of `inc/` are marked with the module export macro (`class ANCH_CONF_EXPORT Configuration`) from the generated `"anch-<target>-export.hpp"` (also in `PREDEFINED` of the `Doxyfile`). Explicitly instantiated class templates and templates holding static state are marked too; header-only singletons use `[[gnu::visibility("default")]]`. `cmake/check-exports.sh build/<preset>/lib` checks that nothing is exported outside `anch`.
- OpenSSL is used only by anch-crypto (cryptography backends, TLS provider): other modules use the anch-crypto APIs (`crypto/tls.hpp`), never OpenSSL types. TLS tests use certificates of `cmake/tls-certificates.sh` (CTest fixtures, skipped without the `openssl` command).
- GCC and Clang: Clang refuses explicit instantiations through a `using` name (qualify the template) and reports lambda captures unused by some `if constexpr` branches (`static_cast<void>(this);`).
- `cmake --install` installs headers in `include/anch` and a CMake package (`find_package(Anch)`, `anch::conf`, ...), relative RPATH (`ANCH_INSTALL_RPATH`). `cmake/install-test/run-install-test.sh <work dir> [CMake options]` builds a consumer project with the installed framework.
- **Tests with external servers**: MySQL and PostgreSQL tests always need local servers (databases created as in `.github/scripts/start-databases.sh`), RabbitMQ and STOMP ones a local RabbitMQ (`rabbitmq_stomp` plugin). Other brokers and caches tests are registered when their `ANCH_TEST_*` variables (CMake or environment) are set at configuration time: see `anch-msg/test/CMakeLists.txt`, `anch-cache/test/CMakeLists.txt` and the values used by `.github/workflows/build.yml`. Labels: `rabbitmq`, `stomp`, `kafka` (not with TSan), `redis`, `memcached` (`-LE rabbitmq` without broker).
- CI (`.github/workflows`): `build` (GCC and Clang on Arch Linux with every server, global names and exports checks, GCC 13 on Ubuntu 24.04 with MySQL's own client library and server, installation test), `sanitizers`, `coverage`, `fuzz` (60 s per target, 10 min weekly), `docs` (Doxygen, warnings are errors, deployed to GitHub Pages from `master`), `nginx` (`anch-rest/nginx/test/run-nginx-test.sh`, also with TSan).

## Tests (anch-ut)

Tests use the framework's own library `anch-ut` (target `anch::ut`, `libanch-unit.so`), which provides `main()`; a test file implements `anch::ut::setup`:

```cpp
#include "ut/assert.hpp"
#include "ut/unit.hpp"

void anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("...")
    .description("...")
    .initialize(startup)       // also: uninitialize, beforeTest, afterTest
    .add("single", parseSingle);
}
```

- Assertions: `anch::ut::assertTrue(cond, msg)` and `anch::ut::assertThat(cond, "fmt {} {}", args...)` (`std::format`: literal format string checked at compile time, literal braces `{{` / `}}`). `anch::ut::assert` is deprecated (conflicts with `<cassert>`).
- Assertions in threads go through `anch::ut::ThreadErrors` (`ut/threadErrors.hpp`: `wrap()` the thread function, `rethrow()` after `join()`).
- Tests run in registration order. Each test case is registered twice: `.add(...)` in the test and `add_test(NAME <ctest-name> COMMAND <exe> -t <test-name>)` in `<module>/test/CMakeLists.txt`.
- Fixture files are copied with `anch_copy_test_files()` into the test binary directory (`build/<preset>/anch-<module>/test`), the tests working directory: `cd build/debug/anch-conf/test && ../../bin/anch-conf-placeholders-test -l` (list) or `-t single` (run one).

## Code layout and conventions

- Per module: public headers in `inc/<name>/` (included as `"conf/configuration.hpp"`), internal headers in `internal-inc/<name>/`, sources in `src/<name>/` (no header there), tests in `test/`, examples in `examples/`. Namespace `anch::<name>`. Some modules are header-only (`anch-utils`, `anch-events`).
- Everything in `inc/` is installed and is part of the API. Headers shared only by the sources of a library go in `internal-inc/`, beside its `inc/` (drivers too: `anch-msg/kafka/internal-inc/`): `anch_add_library()` finds this directory, only the sources of the library see it and it is never installed. Their path has `detail` (`"oas/detail/model.hpp"`, `"msg/kafka/detail.hpp"`), so that an `#include` shows what is internal.
- Inline / template implementations go in `inc/<name>/impl/<file>.hpp`, included at the **end** of the public header; declarations with Doxygen comments stay in the public header.
- Nested namespace definitions: `namespace anch::sql {`, never `namespace anch { namespace sql {`; a sub-namespace gets its own block.
- No class, function or variable in the global namespace, except the C interfaces (`extern "C"` entry points of the drivers, nginx): operators are in the namespace of their class (they are found by their arguments), what is internal to a source (tools too) is in an anonymous namespace or `static`. No `using` declaration or directive at the global level of a header (internal ones too): they go in the sources which need them. C entry points have the prefix `anch_`. Checked by `cmake/check-global-names.sh` (CI, no build needed).
- Objects are described once for every format by an `anch::Mapping<T>` specialization (anch-utils `mapping.hpp`) declared just after `T` (ODR); formats refuse undescribed objects at compile time; anch-val refuses classes neither described nor scalars (`anch::val::IsScalar`).
- `#pragma once`. Classes are sectioned with paired markers `// Attributes +` / `// Attributes -`, `// Constructors +` / `-`, `// Methods +` / `-` (CMake files too). Members are prefixed with `_`. Return type on its own line before function definitions.
- Everything public is documented with Doxygen (`/*! ... */`, `\brief`, `\param`, `\return`, `\author`, `\since`); each module has an `anch-<name>.dox` page. `mkdir -p build && doxygen Doxyfile` generates `build/docs` (https://vlachenal.github.io/anch-framework/).
- Documentation examples are real files in `<module>/examples/` (`anch_add_example(<name> SOURCES ... LIBS ... [RUN [ARGS ...]])`), included with `\snippet{trimleft} <module>/examples/<file>.cpp <marker>` (code between two `//! [marker]` lines), never inline `\code{.cpp}` (except anch-app). `RUN` examples are CTest tests (labels: module and `examples`), only those needing no database or network service.
- Versions, `CHANGELOG.md` (Keep a Changelog, also a Doxygen page) and deprecation policy are in `index.dox` (Versions): before 1.0.0, breaking changes are made directly and listed in "Breaking changes"; from 1.0.0, `[[deprecated("removed in X, use Y")]]` + `\deprecated`. Record user visible changes in `[Unreleased]`.
- `*.todo` files hold design notes (partly in French) of work in progress.
