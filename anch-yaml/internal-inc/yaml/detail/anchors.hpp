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

// Anchored nodes of a YAML document (internal to anch-yaml)

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory_resource>
#include <string_view>
#include <vector>

#include "yaml/detail/schema.hpp"

namespace anch::yaml::detail {

  /*!
   * \brief Anchored nodes of a document
   *
   * The events of the anchored collections are recorded once, whatever the number of anchors around them. Aliases are
   * recorded as references, they are replaced when the events are read: the size of the record is the one of the
   * document.
   */
  class Anchors {
  public:
    /*!
     * \brief Recorded event, or reference to an anchored collection
     *
     * Objects and arrays of a document can have millions of events: type and size are in the same word.
     */
    class Entry {

      // Attributes +
    private:
      /*! Number of bits of the type */
      static constexpr unsigned TYPE_BITS = 4;
      /*! Text of the event, \c nullptr for a collection */
      const char* _data;
      /*! Size of the text (or index of the collection), and type of the event */
      uint64_t _packed;
      // Attributes -

      // Constructors +
    public:
      /*!
       * Event
       *
       * \param type the type of the event
       * \param text its text
       */
      Entry(anch::yaml::EventType type, std::string_view text) noexcept:
	_data(text.data() == nullptr ? "" : text.data()),
	_packed((uint64_t{text.size()} << TYPE_BITS) | static_cast<uint64_t>(type)) {
	// Nothing to do
      }

      /*!
       * Anchored collection
       *
       * \param collection the index of the collection
       */
      explicit Entry(std::size_t collection) noexcept: _data(nullptr), _packed(uint64_t{collection} << TYPE_BITS) {
	// Nothing to do
      }
      // Constructors -

      // Accessors +
    public:
      /*!
       * Check if the entry is a collection
       *
       * \return \c true for a collection, \c false for an event
       */
      bool isCollection() const noexcept { return _data == nullptr; }

      /*!
       * Collection getter
       *
       * \return the index of the collection
       */
      std::size_t collection() const noexcept { return static_cast<std::size_t>(_packed >> TYPE_BITS); }

      /*!
       * Event type getter
       *
       * \return the type
       */
      anch::yaml::EventType type() const noexcept {
	return static_cast<anch::yaml::EventType>(_packed & ((1U << TYPE_BITS) - 1));
      }

      /*!
       * Event text getter
       *
       * \return the text
       */
      std::string_view text() const noexcept {
	return std::string_view(_data, static_cast<std::size_t>(_packed >> TYPE_BITS));
      }
      // Accessors -

    };

  private:
    /*!
     * \brief Events of a collection in the record: the anchored one, or the part which has not been replayed yet
     */
    struct Range {
      /*! First event */
      std::size_t begin;
      /*! After the last event, \c 0 until the end of the collection */
      std::size_t end;
    };

    // Attributes +
  private:
    /*! Texts of the document which have been decoded */
    std::pmr::monotonic_buffer_resource _memory;
    /*! Anchored nodes by name: scalar, or collection */
    std::map<std::string_view, anch::yaml::detail::Anchors::Entry> _nodes;
    /*! Anchored collections */
    std::vector<Range> _collections;
    /*! Events of the anchored collections (a deque is not copied when it grows) */
    std::deque<anch::yaml::detail::Anchors::Entry> _events;
    /*! Number of anchored collections which are being read */
    std::size_t _open;
    /*! Collections which are being replayed: each one is in the previous one */
    std::vector<Range> _replays;
    // Attributes -

    // Constructors +
  public:
    /*!
     * \ref Anchors constructor
     */
    Anchors();

    Anchors(const Anchors&) = delete;
    // Constructors -

    // Methods +
  public:
    /*!
     * Forget the nodes and the texts (end of the document)
     */
    void clear() noexcept;

    /*!
     * Copy a text which is in a buffer
     *
     * \param text the text
     *
     * \return its copy, valid until the end of the document
     */
    std::string_view keep(std::string_view text);

    /*!
     * Add an anchored scalar. The last node which has a name replaces the previous one.
     *
     * \param name the name of the anchor
     * \param type the type of the value
     * \param text the text of the value (valid until the end of the document)
     */
    void add(std::string_view name, anch::yaml::EventType type, std::string_view text);

    /*!
     * Begin an anchored collection: the next events are recorded until \ref end
     *
     * \param name the name of the anchor
     *
     * \return the index of the collection
     */
    std::size_t begin(std::string_view name);

    /*!
     * End an anchored collection: its last event has been recorded
     *
     * \param collection the index of the collection
     */
    void end(std::size_t collection) noexcept;

    /*!
     * Check if events have to be recorded
     *
     * \return \c true in an anchored collection
     */
    bool isRecording() const noexcept { return _open != 0; }

    /*!
     * Record an event, or an alias of a collection
     *
     * \param entry the event (its text is valid until the end of the document), or the collection
     */
    void record(const anch::yaml::detail::Anchors::Entry& entry) { _events.push_back(entry); }

    /*!
     * Find an anchored node
     *
     * \param name the name of the anchor
     *
     * \return the node, \c nullptr when it does not exist
     */
    const anch::yaml::detail::Anchors::Entry* find(std::string_view name) const;

    /*!
     * Check if the end of a collection has been read
     *
     * \param collection the index of the collection
     *
     * \return \c false when the collection is being read
     */
    bool isComplete(std::size_t collection) const noexcept { return _collections[collection].end != 0; }

    /*!
     * Replay the events of a collection
     *
     * \param collection the index of the collection
     */
    void replay(std::size_t collection);

    /*!
     * Check if a collection is being replayed
     *
     * \return \c true when \ref next has to be called
     */
    bool isReplaying() const noexcept { return !_replays.empty(); }

    /*!
     * Next event of the collection which is being replayed
     *
     * \return the event
     */
    const anch::yaml::detail::Anchors::Entry& next();
    // Methods -

  };

}  // anch::yaml::detail
