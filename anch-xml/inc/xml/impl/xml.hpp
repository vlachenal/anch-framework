/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2012 Vincent Lachenal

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

#include <condition_variable>
#include <mutex>
#include <sstream>
#include <utility>

namespace anch::xml::detail {

  /*!
   * Reading options of the objects mapping: comments and processing instructions are not reported
   *
   * \param options the options
   *
   * \return the reading options
   */
  inline anch::xml::MappingOptions
  readOptions(const anch::xml::MappingOptions& options) {
    anch::xml::MappingOptions res = options;
    res.read_comments = false;
    return res;
  }

  /*!
   * Read the root element start and check its name
   *
   * \param reader the reader context
   * \param local the expected local name
   * \param uri the expected namespace
   */
  inline void
  readRoot(anch::xml::ReaderContext& reader, std::string_view local, std::string_view uri) {
    reader.next();
    if(reader.name().local != local || reader.name().uri != uri) {
      reader.fail(anch::xml::ErrorCode::UNEXPECTED_FIELD,
		  "root element '" + std::string(local) + "'" + (uri.empty() ? std::string() : " of namespace '"
								 + std::string(uri) + "'") + " expected");
    }
  }

  /*!
   * Read the items of the root element of a collection
   *
   * \param reader the reader context (on the root start)
   * \param add the function which adds an item
   */
  template<anch::xml::Mapped T, typename F>
  void
  readItems(anch::xml::ReaderContext& reader, F&& add) {
    anch::xml::detail::checkNoAttribute(reader);
    std::size_t index = 0;
    while(true) {
      const anch::xml::EventType event = reader.next();
      if(event == anch::xml::EventType::END_ELEMENT) {
	return;
      }
      if(event == anch::xml::EventType::TEXT) {
	if(!reader.whitespace()) {
	  reader.fail(anch::xml::ErrorCode::INVALID_FORMAT, "unexpected text");
	}
	continue;
      }
      if(event != anch::xml::EventType::START_ELEMENT) {
	continue;
      }
      if(reader.name().local != anch::xml::Element<T>::name || reader.name().uri != anch::xml::elementNamespace<T>()) {
	anch::xml::detail::unknownElement(reader);
	continue;
      }
      ++index;
      T item{};
      try {
	anch::xml::detail::readValue(item, reader);
      } catch(anch::xml::MappingError& error) {
	error.prependIndex(index);
	error.prependField(anch::xml::Element<T>::name);
	throw;
      }
      add(std::move(item));
    }
  }

  /*!
   * Start the output of a document
   *
   * \param output the output
   */
  inline void
  start(anch::xml::detail::Output& output) {
    if(output.options().serialize_declaration) {
      output.declaration();
    }
  }

  /*!
   * Write the items of a collection in the root element
   *
   * \param values the items
   * \param output the output
   */
  template<anch::xml::Mapped T, typename R>
  void
  writeItems(const R& values, anch::xml::detail::Output& output) {
    std::size_t index = 0;
    for(const T& item : values) {
      ++index;
      try {
	anch::xml::detail::writeValue(item, output, anch::xml::Element<T>::name, anch::xml::elementNamespace<T>());
      } catch(anch::xml::MappingError& error) {
	error.prependIndex(index);
	error.prependField(anch::xml::Element<T>::name);
	throw;
      }
    }
  }

}  // anch::xml::detail

namespace anch::xml {

  // Serialization +
  template<anch::xml::Mapped T>
  void
  serialize(const T& value, std::ostream& out, const anch::xml::MappingOptions& options) {
    anch::xml::detail::Output output(out, options);
    anch::xml::detail::start(output);
    try {
      anch::xml::detail::writeValue(value, output, anch::xml::Element<T>::name, anch::xml::elementNamespace<T>());
    } catch(anch::xml::MappingError& error) {
      error.prependField(anch::xml::Element<T>::name);
      throw;
    }
  }

  template<template<typename> typename C, anch::xml::Mapped T>
  void
  serialize(const C<T>& values, std::ostream& out, const anch::xml::MappingOptions& options) {
    anch::xml::detail::Output output(out, options);
    anch::xml::detail::start(output);
    output.startElement(options.collection_name, anch::xml::elementNamespace<T>());
    try {
      anch::xml::detail::writeItems<T>(values, output);
    } catch(anch::xml::MappingError& error) {
      error.prependField(options.collection_name);
      throw;
    }
    output.endElement();
  }

  template<anch::xml::Mapped T>
  void
  serialize(anch::Flux<T>& values, std::ostream& out, const anch::xml::MappingOptions& options) {
    anch::xml::detail::Output output(out, options);
    anch::xml::detail::start(output);
    output.startElement(options.collection_name, anch::xml::elementNamespace<T>());
    std::mutex mutex;
    std::condition_variable cv;
    bool finished = false;
    values.setConsumer([&output](const T& value) {
      anch::xml::detail::writeValue(value, output, anch::xml::Element<T>::name, anch::xml::elementNamespace<T>());
    });
    values.setFinalizer([&output, &finished, &cv, &mutex]() {
      output.endElement();
      // Under lock: the wake up can not be lost, and serialize can not return (and destroy cv) before notification
      std::lock_guard<std::mutex> lock(mutex);
      finished = true;
      cv.notify_one();
    });
    values.ready();
    std::unique_lock lock(mutex);
    cv.wait(lock, [&finished]() {
      return finished;
    });
  }

  template<anch::xml::Mapped T>
  void
  serialize(const std::map<std::string, T>& values, std::ostream& out, const anch::xml::MappingOptions& options) {
    anch::xml::detail::Output output(out, options);
    anch::xml::detail::start(output);
    try {
      anch::xml::detail::writeValue(values, output, options.collection_name, anch::xml::elementNamespace<T>());
    } catch(anch::xml::MappingError& error) {
      error.prependField(options.collection_name);
      throw;
    }
  }

  template<anch::xml::Mapped T>
  std::string
  serialize(const T& value, const anch::xml::MappingOptions& options) {
    std::ostringstream out;
    anch::xml::serialize(value, out, options);
    return out.str();
  }

  template<template<typename> typename C, anch::xml::Mapped T>
  std::string
  serialize(const C<T>& values, const anch::xml::MappingOptions& options) {
    std::ostringstream out;
    anch::xml::serialize(values, out, options);
    return out.str();
  }

  template<anch::xml::Mapped T>
  std::string
  serialize(const std::map<std::string, T>& values, const anch::xml::MappingOptions& options) {
    std::ostringstream out;
    anch::xml::serialize(values, out, options);
    return out.str();
  }
  // Serialization -

  // Deserialization +
  template<anch::xml::Mapped T>
  void
  deserialize(T& value, std::istream& input, const anch::xml::MappingOptions& options) {
    anch::xml::ReaderContext reader(input, anch::xml::detail::readOptions(options));
    anch::xml::detail::readRoot(reader, anch::xml::Element<T>::name, anch::xml::elementNamespace<T>());
    try {
      anch::xml::detail::readValue(value, reader);
    } catch(anch::xml::MappingError& error) {
      error.prependField(anch::xml::Element<T>::name);
      throw;
    }
    reader.next(); // end of document
  }

  template<anch::xml::Mapped T>
  T
  deserialize(std::istream& input, const anch::xml::MappingOptions& options) {
    T value{};
    anch::xml::deserialize(value, input, options);
    return value;
  }

  template<template<typename> typename C, anch::xml::Mapped T>
  void
  deserialize(C<T>& values, std::istream& input, const anch::xml::MappingOptions& options) {
    anch::xml::ReaderContext reader(input, anch::xml::detail::readOptions(options));
    anch::xml::detail::readRoot(reader, options.collection_name, anch::xml::elementNamespace<T>());
    try {
      anch::xml::detail::readItems<T>(reader, [&values](T&& item) {
	anch::xml::detail::insertItem(values, std::move(item));
      });
    } catch(anch::xml::MappingError& error) {
      error.prependField(options.collection_name);
      throw;
    }
    reader.next(); // end of document
  }

  template<anch::xml::Mapped T>
  void
  deserialize(anch::Flux<T>& values, std::istream& input, const anch::xml::MappingOptions& options) {
    anch::xml::ReaderContext reader(input, anch::xml::detail::readOptions(options));
    anch::xml::detail::readRoot(reader, options.collection_name, anch::xml::elementNamespace<T>());
    try {
      anch::xml::detail::readItems<T>(reader, [&values](T&& item) {
	values.push(item);
      });
    } catch(anch::xml::MappingError& error) {
      error.prependField(options.collection_name);
      throw;
    }
    reader.next(); // end of document
  }

  template<anch::xml::Mapped T>
  void
  deserialize(std::map<std::string, T>& values, std::istream& input, const anch::xml::MappingOptions& options) {
    anch::xml::ReaderContext reader(input, anch::xml::detail::readOptions(options));
    anch::xml::detail::readRoot(reader, options.collection_name, anch::xml::elementNamespace<T>());
    try {
      anch::xml::detail::readValue(values, reader);
    } catch(anch::xml::MappingError& error) {
      error.prependField(options.collection_name);
      throw;
    }
    reader.next(); // end of document
  }
  // Deserialization -

  // XMLMapper +
  inline
  XMLMapper::XMLMapper(const anch::xml::MappingOptions& options): _options(options) {
    // Nothing to do
  }

  inline const anch::xml::MappingOptions&
  XMLMapper::options() const noexcept {
    return _options;
  }

  template<typename T>
  void
  XMLMapper::serialize(const T& value, std::ostream& out) const {
    anch::xml::serialize(value, out, _options);
  }

  template<typename T>
  void
  XMLMapper::serialize(anch::Flux<T>& values, std::ostream& out) const {
    anch::xml::serialize(values, out, _options);
  }

  template<typename T>
  std::string
  XMLMapper::serialize(const T& value) const {
    return anch::xml::serialize(value, _options);
  }

  template<typename T>
  void
  XMLMapper::deserialize(T& value, std::istream& input) const {
    anch::xml::deserialize(value, input, _options);
  }

  template<anch::xml::Mapped T>
  T
  XMLMapper::deserialize(std::istream& input) const {
    return anch::xml::deserialize<T>(input, _options);
  }
  // XMLMapper -

}  // anch::xml
