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
if(ANCH_BUILD_YAML)
  anch_add_bench(yaml SOURCES benchYaml.cpp LIBS anch::yaml)
endif()
if(TARGET anch::oas)
  anch_add_bench(oas SOURCES benchOas.cpp LIBS anch::oas)
endif()
if(ANCH_BUILD_REST OR ANCH_BUILD_MSG OR ANCH_BUILD_CACHE)
  anch_add_bench(codec SOURCES benchCodec.cpp LIBS anch::codec)
  # Thrift codecs: customers generated with the templates option (written and read with the concrete protocols)
  find_program(ANCH_THRIFT_COMPILER thrift)
  if(ANCH_CODEC_THRIFT_ENABLED AND ANCH_THRIFT_COMPILER)
    set(thrift_gen ${CMAKE_CURRENT_BINARY_DIR}/thrift-gen)
    add_custom_command(
      OUTPUT ${thrift_gen}/customers_types.cpp
      BYPRODUCTS ${thrift_gen}/customers_types.h ${thrift_gen}/customers_types.tcc
      COMMAND ${CMAKE_COMMAND} -E make_directory ${thrift_gen}
      COMMAND ${ANCH_THRIFT_COMPILER} --gen cpp:templates -out ${thrift_gen} ${CMAKE_CURRENT_SOURCE_DIR}/customers.thrift
      DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/customers.thrift
      COMMENT "Generating Thrift benchmark customers")
    add_library(anch-bench-customers-thrift STATIC ${thrift_gen}/customers_types.cpp)
    anch_target_build_options(anch-bench-customers-thrift)
    target_link_libraries(anch-bench-customers-thrift PUBLIC thrift::thrift Boost::headers)
    target_include_directories(anch-bench-customers-thrift SYSTEM PUBLIC ${thrift_gen})
    anch_add_bench(thrift SOURCES benchThrift.cpp LIBS anch::codec-thrift anch-bench-customers-thrift)
  endif()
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
