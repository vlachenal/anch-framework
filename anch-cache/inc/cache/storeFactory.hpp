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

#include "anch-cache-export.hpp"

#include "cache/store.hpp"
#include "conf/section.hpp"

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace anch::cache {

  /*! Driver: store constructor */
  using Driver = std::function<std::shared_ptr<anch::cache::Store>(const anch::cache::StoreConfiguration&)>;

  /*!
   * \brief Stores of the \c anch::cache configuration section
   *
   * Each sub-section with a \c driver key is a store (\c [anch::cache.sessions] , see \ref page_cache "anch-cache"),
   * the other keys are the driver parameters. Drivers:
   * - \c memory : in-process store (tests, development), shared by the stores with the same \c instance parameter
   *   (\c default by default) ;
   * - other drivers are registered by \ref registerDriver or loaded with \c dlopen("libanch-cache-<driver>.so") ,
   *   which exports \c anch_cache_create_store .
   *
   * \author Vincent Lachenal
   *
   * \since 0.3
   */
  class ANCH_CACHE_EXPORT StoreFactory {

    // Attributes +
  private:
    /*! Stores configurations by name */
    std::map<std::string, anch::cache::StoreConfiguration, std::less<>> _configurations;
    /*! Stores created by \ref store */
    std::map<std::string, std::shared_ptr<anch::cache::Store>, std::less<>> _stores;
    /*! Stores mutex */
    std::unique_ptr<std::mutex> _mutex;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref StoreFactory constructor without configuration
     */
    StoreFactory();

    /*!
     * \ref StoreFactory constructor
     *
     * \param section the \c anch::cache configuration section: each sub-section with a \c driver key is a store
     */
    explicit StoreFactory(const anch::conf::Section& section);
    // Constructors -

    // Methods +
  public:
    /*!
     * Factory of the \c anch::cache section of the application configuration (\c anch::conf::Configuration )
     *
     * \return the factory
     */
    static StoreFactory fromConfiguration();

    /*!
     * Add or replace a store configuration
     *
     * \param configuration the configuration
     */
    void add(anch::cache::StoreConfiguration configuration);

    /*!
     * Get a store configuration
     *
     * \param name the store name
     *
     * \return the configuration
     *
     * \throw anch::cache::CacheException when it does not exist
     */
    const anch::cache::StoreConfiguration& configuration(std::string_view name) const;

    /*!
     * Get a store: created at the first call, then shared
     *
     * \param name the store name
     *
     * \return the store
     *
     * \throw anch::cache::CacheException when the configuration does not exist, when the driver is not found or when
     *        the configuration is invalid
     */
    std::shared_ptr<anch::cache::Store> store(std::string_view name);

    /*!
     * Create a store
     *
     * \param configuration the store configuration
     *
     * \return the store
     *
     * \throw anch::cache::CacheException when the driver is not found or when the configuration is invalid
     */
    static std::shared_ptr<anch::cache::Store> create(const anch::cache::StoreConfiguration& configuration);

    /*!
     * Register a driver (name case is ignored), instead of its library
     *
     * \param name the driver name
     * \param driver the driver
     */
    static void registerDriver(std::string_view name, anch::cache::Driver driver);
    // Methods -

  };

}  // anch::cache

/*!
 * Store constructor of driver libraries (\c libanch-cache-<driver>.so )
 *
 * \param configuration the store configuration
 *
 * \return a new store, deleted by the factory
 */
extern "C" [[gnu::visibility("default")]] anch::cache::Store*
anch_cache_create_store(const anch::cache::StoreConfiguration& configuration);
