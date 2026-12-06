set_property(DIRECTORY PROPERTY LABELS cache)

anch_add_executable(anch-cache-local-test SOURCES testLocalCache.cpp LIBS anch::cache anch::ut)

foreach(test IN ITEMS basic put-if-absent lru weight expire-after-write expire-after-access listener stats get-or-load
    single-flight invalidated-load segments concurrent)
  add_test(NAME anch-cache-local-${test} COMMAND anch-cache-local-test -t local-${test})
endforeach()
