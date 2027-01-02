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
#include "conf/configuration.hpp"
#include "log/loggerFactory.hpp"

/*!
 * Application of the exit tests (testLogstash.cpp): it logs messages and ends at once
 *
 * \param argc the number of arguments
 * \param argv the configuration name and the number of messages
 *
 * \return \c 0
 */
int
main(int argc, char** argv) {
  if(argc != 3) {
    return 1;
  }
  anch::conf::Configuration::loader().name(argv[1]).load();
  const anch::log::Logger& logger = anch::log::LoggerFactory::getLogger("exit::test");
  const int nb = std::stoi(argv[2]);
  for(int i = 0 ; i < nb ; ++i) {
    logger.info(i);
  }
  return 0;
}
