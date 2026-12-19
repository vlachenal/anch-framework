# Micro-benchmarks (bench preset: Release with ANCH_BUILD_BENCH)
#   cmake --preset bench && cmake --build --preset bench
#   build/bench/bin/anch-bench-json [-f filter] [-r rounds] [-t round time in ms] [-o results.csv] [-b baseline.csv]
# Each benchmark prints the median wall time and CPU time per operation and the allocations per operation. With
# ANCH_BUILD_TESTS, each executable is also a CTest test with one short round (label 'bench').
# anch-bench-sql measures PostgreSQL when ANCH_BENCH_POSTGRESQL is set: user:password@host:port/database

# anch_add_bench(<name> SOURCES <files>... LIBS <targets>...) +
function(anch_add_bench name)
  cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "SOURCES;LIBS")
  anch_add_executable(anch-bench-${name} SOURCES ${ARG_SOURCES} allocations.cpp LIBS ${ARG_LIBS} anch::cli)
  target_include_directories(anch-bench-${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  if(ANCH_BUILD_TESTS)
    add_test(NAME bench-${name} COMMAND anch-bench-${name} -q)
    set_tests_properties(bench-${name} PROPERTIES LABELS bench)
  endif()
endfunction()
# anch_add_bench(<name> SOURCES <files>... LIBS <targets>...) -

anch_add_bench(utils SOURCES benchUtils.cpp LIBS anch::utils Threads::Threads)
anch_add_bench(log SOURCES benchLog.cpp LIBS anch::log)
anch_add_bench(date SOURCES benchDate.cpp LIBS anch::date)
anch_add_bench(uuid SOURCES benchUuid.cpp LIBS anch::uuid)
anch_add_bench(json SOURCES benchJson.cpp LIBS anch::json)
if(ANCH_BUILD_REST OR ANCH_BUILD_MSG OR ANCH_BUILD_CACHE)
  anch_add_bench(codec SOURCES benchCodec.cpp LIBS anch::codec)
endif()
if(ANCH_BUILD_SQL)
  # Drivers are loaded with dlopen: built with the benchmark, measured when they are enabled
  anch_add_bench(sql SOURCES benchSql.cpp LIBS anch::sql)
  if(ANCH_SQL_SQLITE3)
    target_compile_definitions(anch-bench-sql PRIVATE ANCH_SQL_SQLITE3)
    add_dependencies(anch-bench-sql anch-sqlite)
  endif()
  if(ANCH_SQL_POSTGRESQL)
    target_compile_definitions(anch-bench-sql PRIVATE ANCH_SQL_POSTGRESQL)
    add_dependencies(anch-bench-sql anch-postgresql)
  endif()
endif()
if(ANCH_BUILD_REST AND ANCH_REST_SERVER_LIB)
  set(rest_libs anch::rest-server anch::codec-json)
  if(ANCH_REST_NGINX)
    list(APPEND rest_libs anch::rest-nginx)
  endif()
  anch_add_bench(rest SOURCES benchRest.cpp LIBS ${rest_libs})
  if(ANCH_REST_NGINX)
    target_compile_definitions(anch-bench-rest PRIVATE ANCH_BENCH_NGINX)
  endif()
endif()
