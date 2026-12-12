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
#pragma once

#include <algorithm>
#include <format>
#include <tuple>
#include <utility>
#include <vector>


namespace anch::val {

  template<anch::val::Collection V>
  bool
  MinItems::check(const V& items, std::string& message) const {
    std::size_t size = std::ranges::size(items);
    if(size < value) {
      message = std::format("Item count {} is lower than minItems {}", size, value);
      return false;
    }
    return true;
  }

  template<anch::val::Collection V>
  bool
  MaxItems::check(const V& items, std::string& message) const {
    std::size_t size = std::ranges::size(items);
    if(size > value) {
      message = std::format("Item count {} is greater than maxItems {}", size, value);
      return false;
    }
    return true;
  }

  template<anch::val::MapLike V>
  bool
  MinProperties::check(const V& map, std::string& message) const {
    std::size_t size = std::ranges::size(map);
    if(size < value) {
      message = std::format("Property count {} is lower than minProperties {}", size, value);
      return false;
    }
    return true;
  }

  template<anch::val::MapLike V>
  bool
  MaxProperties::check(const V& map, std::string& message) const {
    std::size_t size = std::ranges::size(map);
    if(size > value) {
      message = std::format("Property count {} is greater than maxProperties {}", size, value);
      return false;
    }
    return true;
  }

  template<anch::val::Collection V>
  requires std::equality_comparable<std::ranges::range_value_t<V>>
  bool
  UniqueItems::check(const V& items, std::string& message) const {
    using E = std::ranges::range_value_t<V>;
    static_assert(std::is_lvalue_reference_v<std::ranges::range_reference_t<const V>>,
		  "uniqueItems needs references to items (std::vector<bool> is not supported)");
    std::vector<std::pair<const E*, std::size_t>> refs;
    refs.reserve(std::ranges::size(items));
    std::size_t index = 0;
    for(const E& item : items) {
      refs.emplace_back(&item, index++);
    }
    auto duplicate = [&message](std::size_t first, std::size_t second) -> bool {
      message = std::format("Items {} and {} are equal (uniqueItems)", std::min(first, second), std::max(first, second));
      return false;
    };
    if constexpr (std::totally_ordered<E>) {
      std::ranges::stable_sort(refs, [](const auto& a, const auto& b) -> bool { return *a.first < *b.first; });
      for(std::size_t i = 1 ; i < refs.size() ; ++i) {
	if(*refs[i - 1].first == *refs[i].first) {
	  return duplicate(refs[i - 1].second, refs[i].second);
	}
      }
    } else {
      for(std::size_t i = 0 ; i < refs.size() ; ++i) {
	for(std::size_t j = i + 1 ; j < refs.size() ; ++j) {
	  if(*refs[i].first == *refs[j].first) {
	    return duplicate(i, j);
	  }
	}
      }
    }
    return true;
  }

  template<typename... C>
  template<typename V, typename X>
  void
  Items<C...>::apply(const V& items, X& context) const {
    auto check = [this, &context](const auto& item) -> void {
      std::apply([&item, &context](const auto&... cts) -> void {
	(anch::val::detail::applyConstraint(cts, item, context), ...);
      }, constraints);
    };
    if constexpr (anch::val::MapLike<V>) {
      static_assert(anch::val::StringLike<typename V::key_type>, "Map keys have to be strings");
      for(const auto& [key, item] : items) {
	anch::val::CheckContext<X>::item(context, std::string_view(key), [&check, &item]() { check(item); });
      }
    } else {
      std::size_t index = 0;
      for(const auto& item : items) {
	anch::val::CheckContext<X>::item(context, index++, [&check, &item]() { check(item); });
      }
    }
  }

  // Constraints factories +

  constexpr anch::val::MinItems
  minItems(std::size_t count) {
    return anch::val::MinItems{count};
  }

  constexpr anch::val::MaxItems
  maxItems(std::size_t count) {
    return anch::val::MaxItems{count};
  }

  constexpr anch::val::MinProperties
  minProperties(std::size_t count) {
    return anch::val::MinProperties{count};
  }

  constexpr anch::val::MaxProperties
  maxProperties(std::size_t count) {
    return anch::val::MaxProperties{count};
  }

  template<typename... C>
  anch::val::Items<std::decay_t<C>...>
  items(C&&... constraints) {
    return anch::val::Items<std::decay_t<C>...>{std::tuple<std::decay_t<C>...>(std::forward<C>(constraints)...)};
  }

  // Constraints factories -

}  // anch::val
