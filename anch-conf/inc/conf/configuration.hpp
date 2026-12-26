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

#include "anch-conf-export.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>
#include <filesystem>

#include "conf/section.hpp"
#include "conf/confError.hpp"

namespace anch::conf {

  /*!
   * \brief Application configuration
   *
   * Load and manage configuration for an application.\n
   * It provides profiles inspired by Spring framework.
   *
   * \since 0.1
   *
   * \author Vincent Lachenal
   */
  class ANCH_CONF_EXPORT Configuration {

    // Attributes +
  private:
    /*! Configuration has been loaded flag */
    bool _loaded;

    /*! Configuration file base name without profile suffix and without extension */
    std::string _name;

    /*! Profiles' list. Default: ANCH_PROFILES environment variable */
    std::vector<std::string> _profiles;

    /*! Files to include */
    std::vector<std::string> _includes;

    /*! Files to include */
    std::vector<std::string> _folders;

    /*! Root section */
    anch::conf::Section _root;
    // Attributes -

    // Constructors +
  private:
    /*!
     * \ref Configuration private constructor
     */
    Configuration();

  public:
    /*!
     * Forbids \ref Configuration copy constructor
     *
     * \param conf the \ref Configuration not to copy
     */
    Configuration(const Configuration& conf) = delete;

    /*!
     * Forbids \ref Configuration move constructor
     *
     * \param conf the \ref Configuration not to move
     */
    Configuration(Configuration&& conf) = delete;
    // Constructors -

    // Destructor +
  private:
    /*!
     * \ref Configuration destructor
     */
    virtual ~Configuration();
    // Destructor -

    // Methods +
  public:
    /*!
     * Get \ref Configuration unique instance
     *
     * \return the reference of the \ref Configuration
     *
     * \throw anch::conf::ConfError when configuration has not been loaded (code: NOT_LOADED)
     */
    static const Configuration& inst();

    /*!
     * Initialize \ref Configuration
     *
     * \return the reference of the new \ref Configuration
     */
    static Configuration& loader() noexcept;

    /*!
     * Folders' setter
     *
     * \param folders the folders to inspect
     *
     * \return \c this
     */
    Configuration& folders(const std::vector<std::filesystem::path>& folders) noexcept;

    /*!
     * Configuration base name setter
     *
     * \param name the name to set
     *
     * \return \c this
     */
    Configuration& name(const std::string& name) noexcept;

    /*!
     * Configuration profiles setter
     *
     * \param profiles the profiles to set
     *
     * \return \c this
     */
    Configuration& profiles(const std::vector<std::string>& profiles) noexcept;

    /*!
     * Parse \ref Configuration from base name.\n
     * Configuration will load configuration files in this order:
     *  - look for \<name\> file (default name to application) in folders, with registered extensions in
     *    alphabetical order: ini, conf, cnf and properties (INI files), yaml and yml (YAML files, when anch-conf is
     *    built with anch-yaml), and the ones of the application (see \ref Parsers )
     *  - raise error when file is not found
     *  - load the first file found, which can not be a directory (others will be ignored)
     *  - load included files (\c anch::conf.includes , comma separated list in main file): an included
     *    file which is not found is an error
     *  - active profiles are the profiles set with \ref profiles , or \c ANCH_PROFILES environment
     *    variable, or \c anch::conf.default-profiles (comma separated lists)
     *  - for each active profile, in order, load \<name\>-\<profile\> then \<include\>-\<profile\> files when
     *    they exist: later files override previous values
     *  - resolve placeholders (see \ref Placeholders )
     *
     * \return the \ref Configuration
     *
     * \throw anch::conf::ConfError on file open, YAML file parsing or resolution error (codes: CONF_NOT_FOUND,
     *        NOT_READABLE, PARSING_ERROR, RES_NOT_FOUND, NOT_RES, CYCLE)
     * \throw anch::ini::ParserError INI file parser error
     */
    Configuration& load();

    /*!
     * Get section
     *
     * \param path the section's path (dotted path, \c . for root section)
     *
     * \return the section when found, \c NULL otherwise.
     */
    const anch::conf::Section* section(const std::string& path) const noexcept;

    /*!
     * Get value
     *
     * \param path the value's path (dotted path)
     *
     * \return the optional result
     */
    std::optional<std::string> value(const std::string& path) const noexcept;

  private:
    /*!
     * Load profile's configuration files.\n
     * Do not raise error when configuration has not been found.\n
     * This will override any previously defined value.
     *
     * \param profile the profile to load
     */
    void loadProfile(const std::string& profile);
    // Methods -

  };

}

#include "conf/impl/configuration.hpp"
