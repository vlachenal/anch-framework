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
#include "log/writerRegistry.hpp"

#include <dlfcn.h>

#include "log/termWriter.hpp"
#include "log/fileWriter.hpp"
#include "log/threadSafeWriter.hpp"
#include "log/lowPriorityWriter.hpp"
#include "log/constants.hpp"

using anch::log::WriterRegistry;

WriterRegistry::WriterRegistry(): _registry(), _writers() {
  // Console writer +
  _registry["console"] = [](bool, bool, const anch::conf::Section& section) {
    return new anch::log::ConsoleWriter(section);
  };
  // Console writer -
  // File writer +
  _registry["file"] = [](bool threadSafe, bool lowPriority, const anch::conf::Section& section) {
    // The options of the writer override the global ones
    anch::log::Writer* writer = nullptr;
    if(section.getValue<bool>(anch::log::LOW_PRIORITY, lowPriority)) {
      writer = new anch::log::LowPriorityWriter(section);
    } else if(section.getValue<bool>(anch::log::THREAD_SAFE, threadSafe)) {
      writer = new anch::log::ThreadSafeWriter(section);
    } else {
      writer = new anch::log::FileWriter(section);
    }
    return writer;
  };
  // File writer -
}

WriterRegistry::~WriterRegistry() {
  for(auto iter = _writers.begin() ; iter != _writers.end() ; ++iter) {
    delete iter->second;
  }
  _writers.clear();
}

void
WriterRegistry::registerWriter(const std::string& name, const anch::log::CreateWriter& writerBuilder) {
  if(_registry.contains(name)) {
    std::ostringstream oss;
    oss << "Writer module " << name << " has already been registered";
    throw std::invalid_argument(oss.str());
  }
  _registry[name] = writerBuilder;
}

void
WriterRegistry::load(const std::string& name) {
  if(_registry.contains(name)) {
    return;
  }
  const std::string library = "libanch-log-" + name + ".so";
  void* const handle = dlopen(library.data(), RTLD_NOW); // never closed: the writers use its code
  if(handle == nullptr) {
    throw std::invalid_argument("Writer module " + name + " has not been registered and can not be loaded: "
				+ dlerror());
  }
  using Create = anch::log::Writer* (*)(const anch::conf::Section&);
  const Create create = reinterpret_cast<Create>(dlsym(handle, "anch_log_create_writer"));
  if(create == nullptr) {
    dlclose(handle);
    throw std::invalid_argument(library + " is not an AnCH log module (anch_log_create_writer not found)");
  }
  _registry[name] = [create](bool, bool, const anch::conf::Section& section) {
    return create(section);
  };
}

anch::log::Writer*
WriterRegistry::create(const std::string& name,
		       bool threadSafe,
		       bool lowPriority,
		       const anch::conf::Section& section) {
  if(_writers.contains(name)) {
    return _writers[name];
  }
  auto mod = section.getValue<std::string>(anch::log::MODULE);
  if(!mod.has_value()) {
    std::ostringstream oss;
    oss << "Writer module has not been defined in writer " << name << " section";
    throw std::invalid_argument(oss.str());
  }
  load(mod.value());
  _writers[name] = _registry[mod.value()](threadSafe, lowPriority, section);
  return _writers[name];
}
