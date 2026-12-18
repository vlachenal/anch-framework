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
// Replacement of the global operator new which counts allocations of each thread. Defined in the executable, it is
// also used by the AnCH shared libraries.
#include <cstdint>
#include <cstdlib>
#include <new>

namespace anch::bench {

  std::uint64_t allocations() noexcept;

}

namespace {

  /*! Number of allocations of the current thread */
  thread_local std::uint64_t COUNT = 0;

}

std::uint64_t
anch::bench::allocations() noexcept {
  return COUNT;
}

void*
operator new(std::size_t size) {
  ++COUNT;
  if(size == 0) {
    size = 1;
  }
  while(true) {
    void* ptr = std::malloc(size);
    if(ptr != nullptr) {
      return ptr;
    }
    std::new_handler handler = std::get_new_handler();
    if(handler == nullptr) {
      throw std::bad_alloc();
    }
    handler();
  }
}

void
operator delete(void* ptr) noexcept {
  std::free(ptr);
}

void
operator delete(void* ptr, std::size_t) noexcept {
  std::free(ptr);
}
