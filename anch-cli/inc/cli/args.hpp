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

#include "anch-cli-export.hpp"

#include <string>
#include <vector>
#include <map>
#include <ostream>
#include <memory>

#include "cli/app.hpp"
#include "cli/arg.hpp"

namespace anch::cli {

  /*! \c RegisteredArg internal class declaration */
  class RegisteredArg;

  /*!
   * \brief CLI arguments handler
   *
   * This class aims to register, parse and check arguments.\n
   * If not defined, \ref ArgHandler will add help (\c -h and/or \c --help ) and version options (\c -v and/or \c --version ).
   *
   * \since 0.1
   *
   * \author Vincent Lachenal
   */
  class ANCH_CLI_EXPORT ArgHandler {

    // Attributes +
  private:
    /*! Executable name */
    std::string _exeName;

    /*! Application inforations */
    anch::cli::App _app;

    /*! Options */
    std::vector<std::shared_ptr<anch::cli::RegisteredArg>> _options;

    /*! Options indexed by short option */
    std::map<char, std::shared_ptr<anch::cli::RegisteredArg>> _sopts;

    /*! Options indexed by long option */
    std::map<std::string, std::shared_ptr<anch::cli::RegisteredArg>> _lopts;

    /*! Positional options */
    std::vector<std::shared_ptr<anch::cli::RegisteredArg>> _positionals;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref ArgHandler constructor
     *
     * \param app the application informations
     * \param options the arguments' definition (default to empty \c std::vector )
     *
     * \throw std::invalid_argument invalid argument registering
     */
    ArgHandler(const anch::cli::App& app, const std::vector<anch::cli::Arg>& options = {});

    /*!
     * \ref ArgHandler constructor
     *
     * \param options the arguments' definition
     *
     * \throw std::invalid_argument invalid argument registering
     */
    ArgHandler(const std::vector<anch::cli::Arg>& options);
    // Constructors -

    // Destructor +
  public:
    /*!
     * \ref ArgHandler destructor
     */
    virtual ~ArgHandler();
    // Destructor -

    // Methods +
  public:
    /*!
     * Register argument
     *
     * \param arg the argument to register
     *
     * \return reference to \c this
     *
     * \throw std::invalid_argument invalid argument registering
     */
    anch::cli::ArgHandler& arg(anch::cli::Arg& arg);

    /*!
     * Parse command line arguments
     *
     * \param argc the number of arguments
     * \param argv the arguments' list
     *
     * \throw std::invalid_argument invalid argument usage
     */
    void parse(int argc, char** argv);

    /*!
     * Check that the mandatory arguments have been found. Standard input and output are given to the options which
     * accept them ( \c pipe and \c cout ) and have not been found.
     *
     * \throw std::invalid_argument missing argument
     */
    void check();

    /*!
     * Parse and check command line arguments.\n
     * The program exits after the help or the version has been printed (code 0). On error, it prints the message and
     * the help on the error output, and exits: code 1 for an invalid argument, 2 for a missing one, 3 when a handler
     * raises another exception.
     *
     * \param argc the number of arguments
     * \param argv the arguments' list
     *
     * \throw std::invalid_argument several options with \c pipe have been declared
     */
    void handle(int argc, char** argv);

    /*!
     * Print help
     *
     * \param out the output stream to print in
     */
    void printHelp(std::ostream& out);

    /*!
     * Print version, copyright, licence and author
     *
     * \param out the output stream to print in
     */
    void printVersion(std::ostream& out);

    /*!
     * Print banner: the text of the application, or else the content of its banner file
     *
     * \param out the output stream to print in
     */
    void printBanner(std::ostream& out);

  private:
    /*!
     * Register argument help (\c -h and/or \c --help ) and version (\c -v and/or \c --version ) arguments if not found.\n
     * This method will be called on \ref handleArgs
     *
     * \param arg0 the first argument (to set application name when not set)
     *
     * \return reference to \c this
     */
    void build(const std::string& arg0);

    /*!
     * Print application name and its version
     *
     * \param out the output stream to print in
     */
    void printAppVersion(std::ostream& out);

    /*!
     * Print application name and its version
     *
     * \param out the output stream to print in
     *
     * \return \c true if not postional arguments has been found, \c false otherwise
     */
    bool printUsage(std::ostream& out);

    /*!
     * Print options
     *
     * \param out the output stream to print in
     */
    void printOptions(std::ostream& out);
    // Methods -

  };

}
