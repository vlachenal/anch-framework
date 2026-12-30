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

// Events of a YAML text (internal to anch-yaml)

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "yaml/detail/anchors.hpp"
#include "yaml/detail/directives.hpp"
#include "yaml/detail/fieldNames.hpp"
#include "yaml/detail/scalarReader.hpp"
#include "yaml/detail/scanner.hpp"
#include "yaml/detail/schema.hpp"
#include "yaml/mappingError.hpp"
#include "yaml/mappingOptions.hpp"
#include "yaml/readerContext.hpp"

namespace anch::yaml::detail {

  /*!
   * \brief Parser of a YAML text: each call of \ref next reads one event
   *
   * Open collections are in a stack ( \ref Level ): there is no recursion. The text is read once, without going back: a
   * scalar is read before knowing if it is a value or the name of the first field of an object.
   *
   * Sources: \c parser.cpp (documents, events), \c parserNodes.cpp (beginning of the nodes), \c parserBlock.cpp and
   * \c parserFlow.cpp (collections).
   */
  class Parser {

    /*! No anchor */
    static constexpr std::size_t NONE = std::numeric_limits<std::size_t>::max();

    /*!
     * \brief Kind of a collection
     */
    enum class Kind : uint8_t {
      BLOCK_SEQUENCE,
      BLOCK_MAPPING,
      FLOW_SEQUENCE,
      FLOW_MAPPING,
      /*! Object of one field, without braces, in a flow sequence: <tt>[a: b]</tt> */
      FLOW_PAIR
    };

    /*!
     * Check if a collection is an array
     *
     * \param kind the kind of the collection
     *
     * \return \c true for an array, \c false for an object
     */
    static constexpr bool isSequence(Kind kind) noexcept {
      return kind == Kind::BLOCK_SEQUENCE || kind == Kind::FLOW_SEQUENCE;
    }

    /*!
     * Check if a collection is a flow one
     *
     * \param kind the kind of the collection
     *
     * \return \c true for a flow collection, \c false for a block one
     */
    static constexpr bool isFlow(Kind kind) noexcept {
      return kind != Kind::BLOCK_SEQUENCE && kind != Kind::BLOCK_MAPPING;
    }

    /*!
     * \brief What has to be read in a collection
     */
    enum class State : uint8_t {
      /*! First entry of a flow collection, there is no separator before it */
      FIRST,
      /*! Next entry */
      NEXT,
      /*! Event of the first field, whose name has already been read */
      FIELD,
      /*! Value of a field */
      VALUE,
      /*! End of a flow pair */
      END
    };

    /*!
     * \brief Open collection
     */
    struct Level {
      /*! Kind of the collection */
      Kind kind = Kind::BLOCK_SEQUENCE;
      /*! What has to be read */
      State state = State::NEXT;
      /*! The current field begins with \c ? : its value is after \c : on another line */
      bool explicitKey = false;
      /*! The name of the current field is quoted (flow collections): \c : has not to be separated from the value */
      bool quotedKey = false;
      /*! Column of the entries of a block collection, column of the parent block collection for a flow collection */
      std::ptrdiff_t indent = 0;
      /*! Offset of the collection */
      std::size_t offset = 0;
      /*! First name of the object */
      std::size_t names = 0;
      /*! Anchored collection, \ref NONE without anchor */
      std::size_t anchor = NONE;
    };

    /*!
     * \brief Properties of a node: anchor and tag
     */
    struct Properties {
      /*! Name of the anchor, empty when there is none */
      std::string_view anchor = {};
      /*! Tag */
      anch::yaml::detail::Tag tag = anch::yaml::detail::Tag::NONE;
      /*! Offset of the first property */
      std::size_t offset = 0;

      /*!
       * Check if there are properties
       *
       * \return \c true when there is an anchor or a tag
       */
      bool any() const noexcept { return !anchor.empty() || tag != anch::yaml::detail::Tag::NONE; }
    };

    /*!
     * \brief Beginning of a node, before its events
     */
    struct Node {
      /*!
       * \brief Type of a node
       */
      enum class Type : uint8_t {
	/*! Scalar, or alias of a scalar */
	SCALAR,
	/*! Alias of a collection */
	ALIAS,
	/*! Block sequence: its first \c - is the next token */
	SEQUENCE,
	/*! Block mapping: \c ? of its first field is the next token */
	MAPPING,
	/*! Block mapping: the name of its first field has been read */
	FIELD,
	/*! Flow sequence: its opening bracket has been read */
	FLOW_SEQUENCE,
	/*! Flow mapping: its opening brace has been read */
	FLOW_MAPPING
      };

      /*! Type */
      Type type = Type::SCALAR;
      /*! Offset of the node, without its properties */
      std::size_t offset = 0;
      /*! Value of a scalar */
      anch::yaml::detail::Value value = {};
      /*! The scalar is between quotes */
      bool quoted = false;
      /*! The scalar is on several lines */
      bool multiline = false;
      /*! Index of an aliased collection */
      std::size_t collection = 0;
      /*! Indentation of a collection ( \ref Level::indent ) */
      std::ptrdiff_t indent = 0;
      /*! Properties of a collection */
      Properties properties = {};
    };

    /*!
     * \brief Place of a block node in its parent collection
     */
    struct Place {
      /*! Column of the parent collection, \c -1 for the root node */
      std::ptrdiff_t indent;
      /*! A block collection can begin on the current line: after \c - , \c ? and the \c : of an explicit field */
      bool compact;
      /*! The node is the value of a field: a block sequence can have the indentation of the parent collection */
      bool field;
    };

    /*!
     * \brief Beginning of a block node, before its first token
     */
    struct Start {
      /*! Properties of the node */
      Properties node = {};
      /*! Properties on the line of the first token: the ones of the first field if the node is a mapping, the ones of
       * the node otherwise */
      Properties token = {};
      /*! A block collection can begin here */
      bool block = false;
      /*! Offset of the first token, its properties included */
      std::size_t offset = 0;
      /*! Column of the first token, its properties included */
      std::ptrdiff_t column = 0;
    };

    // Attributes +
  private:
    /*! Options */
    const anch::yaml::MappingOptions& _options;
    /*! Text */
    anch::yaml::detail::Scanner _scanner;
    /*! Directives of the document */
    anch::yaml::detail::Directives _directives;
    /*! Scalars */
    anch::yaml::detail::ScalarReader _scalars;
    /*! Anchored nodes of the document */
    anch::yaml::detail::Anchors _anchors;
    /*! Names of the fields of the open objects */
    anch::yaml::detail::FieldNames _names;
    /*! Open collections */
    std::vector<Level> _levels;
    /*! The root node of the document has been read */
    bool _document;
    /*! Last node */
    Node _node;
    /*! Buffer of the converted numbers */
    std::string _number;
    /*! Buffer of the converted names */
    std::string _name;
    /*! First field of a collection, whose event has not been given yet */
    anch::yaml::detail::FieldNames::Name _field;
    /*! Number of events and characters given by aliases */
    std::size_t _expansion;
    /*! Number of open collections which are replayed */
    std::size_t _replayed;
    /*! Current event */
    anch::yaml::EventType _event;
    /*! Text of the current event */
    std::string_view _text;
    /*! Offset of the current event */
    std::size_t _offset;
    /*! Last position asked */
    anch::yaml::detail::Position _position;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Parser constructor
     *
     * \param options the options, which must exist as long as the parser
     */
    explicit Parser(const anch::yaml::MappingOptions& options);

    Parser(const Parser&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Set the text, before the first event
     *
     * \param text the text, which must exist as long as the parser
     *
     * \throw anch::yaml::MappingError on text which is too large or which has an invalid character
     */
    void open(std::string_view text);

    /*!
     * Read the next event
     *
     * \return the event
     *
     * \throw anch::yaml::MappingError on invalid document or limit
     */
    anch::yaml::EventType next();

    /*!
     * Raise an error at the position of the current event
     *
     * \param code the error code
     * \param message the message
     *
     * \throw anch::yaml::MappingError always
     */
    [[noreturn]] void fail(anch::yaml::ErrorCode code, std::string_view message) const;
    // Methods -

    // Accessors +
  public:
    /*!
     * Current event getter
     *
     * \return the event
     */
    anch::yaml::EventType event() const noexcept { return _event; }

    /*!
     * Text of the current event getter
     *
     * \return the text
     */
    std::string_view text() const noexcept { return _text; }

    /*!
     * Depth of the current event getter
     *
     * \return the depth
     */
    std::size_t depth() const noexcept;

    /*!
     * Position of the current event getter. The text is read from the last position asked.
     *
     * \return the position
     */
    const anch::yaml::detail::Position& position() noexcept;
    // Accessors -

  private:
    // Documents +
    /*!
     * Read the root node of the next document, or the end of the current one
     *
     * \return the event
     */
    anch::yaml::EventType document();

    /*!
     * Read what is before the root node of a document: directives, \c ---
     *
     * \return \c false at the end of the text
     */
    bool beginDocument();

    /*!
     * Read the end of a document
     *
     * \return the offset of the marker, or of the end of the text
     */
    std::size_t endDocument();
    // Documents -

    // Events +
    /*!
     * Set the current event, and record it in an anchored collection
     *
     * \param type the type of the event
     * \param offset its offset
     * \param text its text
     * \param copied \c true when the text is in a buffer
     *
     * \return the event
     */
    anch::yaml::EventType emit(anch::yaml::EventType type, std::size_t offset, std::string_view text = "",
			       bool copied = false);

    /*!
     * First event of the last node
     *
     * \return the event
     */
    anch::yaml::EventType value();

    /*!
     * Begin a collection
     *
     * \param kind the kind of the collection
     * \param state what has to be read
     * \param offset the offset of the collection
     * \param indent its indentation
     * \param properties its properties
     *
     * \return the event
     */
    anch::yaml::EventType begin(Kind kind, State state, std::size_t offset, std::ptrdiff_t indent,
				const Properties& properties);

    /*!
     * End the current collection
     *
     * \param offset the offset of its end
     *
     * \return the event
     */
    anch::yaml::EventType end(std::size_t offset);

    /*!
     * Field of the current object
     *
     * \param name the name of the field
     *
     * \return the event
     */
    anch::yaml::EventType field(const anch::yaml::detail::FieldNames::Name& name);

    /*!
     * Next event of an aliased collection
     *
     * \return the event
     */
    anch::yaml::EventType replay();

    /*!
     * Check that a collection can be opened
     *
     * \param offset the offset of the collection
     */
    void checkDepth(std::size_t offset) const;

    /*!
     * Count an event given by an alias
     *
     * \param text the text of the event
     * \param offset the offset of the alias
     */
    void expand(std::string_view text, std::size_t offset);

    /*!
     * Raise the error of a duplicated field
     *
     * \param name the name of the field
     */
    [[noreturn]] void failDuplicated(const anch::yaml::detail::FieldNames::Name& name) const;
    // Events -

    // Nodes: they are read in _node +
    /*!
     * Read the name of an anchor or of an alias
     *
     * \return the name
     */
    std::string_view anchor();

    /*!
     * Read an anchor or a tag
     *
     * \param properties the properties of the node, completed
     */
    void property(Properties& properties);

    /*!
     * Add properties which are on another line
     *
     * \param properties the properties of the node, completed
     * \param others the properties to add
     */
    void merge(Properties& properties, const Properties& others) const;

    /*!
     * Scalar
     *
     * \param text its text
     * \param properties its properties
     */
    void scalar(const anch::yaml::detail::Text& text, const Properties& properties);

    /*!
     * Value of a scalar in the core schema
     *
     * \param text the text of the scalar
     * \param tag its tag, which the value must match ( \c Tag::NONE for a plain scalar without tag)
     */
    void typed(const anch::yaml::detail::Text& text, anch::yaml::detail::Tag tag);

    /*!
     * Node without content: null, or empty string according to the tag
     *
     * \param properties its properties
     * \param offset the offset of the node
     */
    void empty(const Properties& properties, std::size_t offset);

    /*!
     * Read an alias
     *
     * \param properties its properties, which are refused
     */
    void alias(const Properties& properties);

    /*!
     * Read the opening bracket of a flow collection
     *
     * \param indent the column of the parent block collection
     * \param properties its properties
     */
    void flowCollection(std::ptrdiff_t indent, const Properties& properties);

    /*!
     * Name of the field given by the last node
     *
     * \return the name
     */
    anch::yaml::detail::FieldNames::Name name();

    /*!
     * Check the size of the last node, which is the name of a field without \c ? : one line, 1024 characters
     *
     * \param offset the offset of the field, its properties included
     */
    void checkKey(std::size_t offset) const;

    /*!
     * Raise the error of a collection which is the name of a field
     *
     * \param offset the offset of the collection
     */
    [[noreturn]] void failCollectionKey(std::size_t offset) const;
    // Nodes: they are read in _node -

    // Block collections +
    /*!
     * Read a block node
     *
     * \param place its place in the parent collection
     */
    void blockNode(const Place& place);

    /*!
     * Read the separation and the properties which are before the first token of a block node
     *
     * \param place the place of the node in the parent collection
     * \param start the beginning of the node, completed
     *
     * \return \c false when the node is empty
     */
    bool blockStart(const Place& place, Start& start);

    /*!
     * Read a plain or quoted scalar: value of a block node, or name of its first field
     *
     * \param place the place of the node in the parent collection
     * \param start the beginning of the node, its properties are completed
     */
    void blockScalar(const Place& place, Start& start);

    /*!
     * The last node is the name of the first field of a mapping: the node becomes this mapping
     *
     * \param start the beginning of the mapping
     */
    void blockField(const Start& start);

    /*!
     * Next event of a block sequence
     *
     * \return the event
     */
    anch::yaml::EventType blockSequence();

    /*!
     * Next event of a block mapping
     *
     * \return the event
     */
    anch::yaml::EventType blockMapping();

    /*!
     * Next field of a block mapping, or its end
     *
     * \return the event
     */
    anch::yaml::EventType blockEntry();

    /*!
     * Read the name of a field of a block mapping, without \c ?
     */
    void blockKey();
    // Block collections -

    // Flow collections +
    /*!
     * Skip the separation before the next token of a flow collection, and check its indentation
     *
     * \return the next character
     */
    char skipFlow();

    /*!
     * Skip the separator before an entry of the current flow collection
     *
     * \param close the closing bracket
     *
     * \return the next character: beginning of the entry, or closing bracket
     */
    char flowEntry(char close);

    /*!
     * Read a node of the current flow collection
     */
    void flowNode();

    /*!
     * Read the value of the current field of a flow collection
     *
     * \return the event
     */
    anch::yaml::EventType flowValue();

    /*!
     * Read the closing bracket of the current flow collection
     *
     * \return the event
     */
    anch::yaml::EventType flowEnd();

    /*!
     * Next event of a flow sequence
     *
     * \return the event
     */
    anch::yaml::EventType flowSequence();

    /*!
     * Next event of a flow mapping
     *
     * \return the event
     */
    anch::yaml::EventType flowMapping();

    /*!
     * Next event of a flow pair
     *
     * \return the event
     */
    anch::yaml::EventType flowPair();
    // Flow collections -
    // Methods -

  };

}  // anch::yaml::detail
