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
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>

#include "cli/args.hpp"
#include "cli/utils.hpp"
#include "xml/mappingError.hpp"
#include "xsd/modelGenerator.hpp"
#include "xsd/schema.hpp"

#ifndef ANCH_XSD_VERSION
#define ANCH_XSD_VERSION "0.4"
#endif


namespace {

  /*!
   * \c anch-xsd-gen options
   *
   * \author Vincent Lachenal
   */
  struct GeneratorOptions {
    /*! Schema file (its includes and imports are relative to it) */
    std::filesystem::path input;

    /*! Schema on standard input (its includes and imports are relative to the current directory) */
    std::shared_ptr<std::istream> pipe;

    /*! Output directory */
    std::filesystem::path output = ".";

    /*! Models options */
    anch::xsd::ModelOptions models;
  };

  /*!
   * Parse command line arguments
   *
   * \param argc the number of arguments
   * \param argv the arguments
   * \param opts the options to fill
   */
  void
  parseArgs(int argc, char** argv, GeneratorOptions& opts) {
    anch::cli::App app = {
      .name = "anch-xsd-gen",
      .description = "Generate C++ models and their anch-xml descriptions from XML schemas (with their included and imported "
                     "local schemas)",
      .version = ANCH_XSD_VERSION,
      .author = "Vincent Lachenal",
      .licence = "LGPLv3"
    };
    std::vector<anch::cli::Arg> args = {
      {.handler = anch::cli::bindPath(opts.input), .sopt = 'i', .lopt = "input", .value = true, .name = "FILE",
       .pipe = anch::cli::bindPipe(opts.pipe), .description = "XML schema (default to stdin)"},
      {.handler = anch::cli::bindPath(opts.output), .sopt = 'o', .lopt = "output", .value = true, .name = "DIR",
       .description = "Output directory, created when needed (default to current directory)"},
      {.handler = anch::cli::bindStr(opts.models.ns), .sopt = 'n', .lopt = "namespace", .value = true, .name = "NS",
       .description = "Models namespace (default to model)", .example = "shop::model"},
      {.handler = anch::cli::bindStr(opts.models.name), .sopt = 'f', .lopt = "file", .value = true, .name = "NAME",
       .description = "Generated files base name: NAME.hpp and NAME.cpp (default to models)"},
      {.handler = anch::cli::bindFalse(opts.models.uuid), .lopt = "no-uuid",
       .description = "Map strings with the UUID pattern to std::string instead of anch::UUID"},
      {.handler = anch::cli::bindFalse(opts.models.date), .lopt = "no-date",
       .description = "Map xs:dateTime, xs:date and xs:time to std::string instead of anch::date::DateTime, anch::date::Date "
       "and anch::date::OffsetTime (anch::date::Time without offset)"},
      {.handler = anch::cli::bindFalse(opts.models.constraints), .lopt = "no-constraints",
       .description = "Do not generate the constraints of the facets (length, pattern, bounds, ...): required elements and "
       "attributes are still checked"},
      {.handler = anch::cli::bindTrue(opts.models.strict), .lopt = "strict",
       .description = "Fail on what is not generated exactly (xs:decimal, lists, elements without type, ...) instead of a "
       "warning"}
    };
    anch::cli::ArgHandler handler(app, args);
    handler.handle(argc, argv);
  }

  /*!
   * Write file when its content has changed (generated sources are not rebuilt when nothing has changed)
   *
   * \param path the file path
   * \param content the file content
   *
   * \throw std::runtime_error write error
   */
  void
  writeFile(const std::filesystem::path& path, const std::string& content) {
    {
      std::ifstream current(path, std::ios::binary);
      if(current && std::string(std::istreambuf_iterator<char>(current), std::istreambuf_iterator<char>()) == content) {
        return;
      }
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
    out.close();
    if(!out) {
      throw std::runtime_error("Unable to write " + path.string());
    }
  }

}

/*!
 * Generate models from XML schemas
 *
 * \param argc the number of arguments
 * \param argv the arguments
 *
 * \return \c 0 on success, \c 1 on error
 */
int
main(int argc, char** argv) {
  try {
    GeneratorOptions opts;
    parseArgs(argc, argv, opts);
    anch::xsd::SchemaSet schemas;
    if(!opts.input.empty()) {
      schemas = anch::xsd::load(opts.input.string());
    } else if(opts.pipe) {
      schemas = anch::xsd::parse(*opts.pipe, {}, anch::xsd::fileResolver());
    } else {
      std::cerr << "No XML schema: use -i or pipe it on standard input" << std::endl;
      return 1;
    }
    anch::xsd::GeneratedModels models = anch::xsd::generateModels(schemas, opts.models);
    for(const std::string& warning : models.warnings) {
      std::cerr << "warning: " << warning << std::endl;
    }
    std::filesystem::create_directories(opts.output);
    writeFile(opts.output / (opts.models.name + ".hpp"), models.header);
    writeFile(opts.output / (opts.models.name + ".cpp"), models.source);
  } catch(const anch::xsd::SchemaError& error) {
    std::cerr << "Invalid XML schema: " << error.what() << std::endl;
    return 1;
  } catch(const anch::xml::MappingError& error) {
    std::cerr << "Invalid XML schema document: " << error.what() << std::endl;
    return 1;
  } catch(const std::exception& error) {
    std::cerr << "Error: " << error.what() << std::endl;
    return 1;
  }
  return 0;
}
