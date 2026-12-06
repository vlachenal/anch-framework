# AnCH cache: common cache API and local cache (header only, see anch-cache.todo)
anch_add_library(anch-cache HEADER_ONLY
  PUBLIC_DEPS Threads::Threads)

if(ANCH_BUILD_TESTS)
  add_subdirectory(test)
endif()
if(ANCH_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
