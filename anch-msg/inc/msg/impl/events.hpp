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

#include <utility>

namespace anch::msg {

  // EventPublisher +
  template<typename T, typename C>
  requires anch::codec::Serializer<C, T>
  EventPublisher<T, C>::EventPublisher(std::shared_ptr<anch::msg::Connection> connection,
				       anch::msg::Destination destination,
				       const anch::msg::EventPublisherOptions& options):
    _sender(std::move(connection), std::move(destination), options.send),
    _forwardReceived(options.forwardReceived),
    _errorHandler(),
    _bus(nullptr),
    _observable(nullptr) {
    // Nothing to do
  }

  template<typename T, typename C>
  requires anch::codec::Serializer<C, T>
  EventPublisher<T, C>::EventPublisher(std::shared_ptr<anch::msg::Connection> connection,
				       anch::msg::Destination destination,
				       anch::events::EventBus<T>& bus,
				       const anch::msg::EventPublisherOptions& options):
    EventPublisher(std::move(connection), std::move(destination), options) {
    _bus = &bus;
    _bus->addObserver(*this);
  }

  template<typename T, typename C>
  requires anch::codec::Serializer<C, T>
  EventPublisher<T, C>::EventPublisher(std::shared_ptr<anch::msg::Connection> connection,
				       anch::msg::Destination destination,
				       anch::events::Observable<T>& observable,
				       const anch::msg::EventPublisherOptions& options):
    EventPublisher(std::move(connection), std::move(destination), options) {
    _observable = &observable;
    _observable->addObserver(*this);
  }

  template<typename T, typename C>
  requires anch::codec::Serializer<C, T>
  EventPublisher<T, C>::~EventPublisher() noexcept {
    if(_bus != nullptr) {
      _bus->removeObserver(*this);
    }
    if(_observable != nullptr) {
      _observable->removeObserver(*this);
    }
  }

  template<typename T, typename C>
  requires anch::codec::Serializer<C, T>
  void
  EventPublisher<T, C>::handle(const anch::events::Event<T>& event) noexcept {
    if(!_forwardReceived && event.headers.contains(std::string(anch::msg::EVENT_SOURCE_HEADER))) {
      return;
    }
    try {
      anch::msg::Message message = anch::msg::Message::of<C>(event.body);
      for(const auto& [name, value] : event.headers) {
	message.setProperty(name, value);
      }
      _sender.send(message);
    } catch(...) {
      _sender.logError(std::current_exception());
      if(_errorHandler) {
	try {
	  _errorHandler(event, std::current_exception());
	} catch(...) {
	  // Errors of the error handler are ignored
	}
      }
    }
  }

  template<typename T, typename C>
  requires anch::codec::Serializer<C, T>
  void
  EventPublisher<T, C>::onError(std::function<void(const anch::events::Event<T>&, std::exception_ptr)> handler) {
    _errorHandler = std::move(handler);
  }
  // EventPublisher -

  // EventSubscriber +
  template<typename T, typename... Cs>
  requires (sizeof...(Cs) > 0) && (anch::codec::Deserializer<Cs, T> && ...) && std::default_initializable<T>
  EventSubscriber<T, Cs...>::EventSubscriber(std::shared_ptr<anch::msg::Connection> connection,
					     anch::msg::Source source,
					     anch::events::EventBus<T>& bus,
					     anch::msg::ListenerOptions options):
    _listener(std::move(connection), source, [&bus, description = anch::msg::toString(source)](const anch::msg::Message& message) {
      bus.fireEvent(eventOf(message, description));
    }, options) {
    // Nothing to do
  }

  template<typename T, typename... Cs>
  requires (sizeof...(Cs) > 0) && (anch::codec::Deserializer<Cs, T> && ...) && std::default_initializable<T>
  EventSubscriber<T, Cs...>::EventSubscriber(std::shared_ptr<anch::msg::Connection> connection,
					     anch::msg::Source source,
					     anch::events::Observable<T>& observable,
					     anch::msg::ListenerOptions options):
    _listener(std::move(connection), source, [&observable, description = anch::msg::toString(source)](const anch::msg::Message& message) {
      observable.notifyObservers(eventOf(message, description));
    }, options) {
    // Nothing to do
  }

  template<typename T, typename... Cs>
  requires (sizeof...(Cs) > 0) && (anch::codec::Deserializer<Cs, T> && ...) && std::default_initializable<T>
  void
  EventSubscriber<T, Cs...>::start() {
    _listener.start();
  }

  template<typename T, typename... Cs>
  requires (sizeof...(Cs) > 0) && (anch::codec::Deserializer<Cs, T> && ...) && std::default_initializable<T>
  void
  EventSubscriber<T, Cs...>::stop() {
    _listener.stop();
  }

  template<typename T, typename... Cs>
  requires (sizeof...(Cs) > 0) && (anch::codec::Deserializer<Cs, T> && ...) && std::default_initializable<T>
  bool
  EventSubscriber<T, Cs...>::isRunning() {
    return _listener.isRunning();
  }

  template<typename T, typename... Cs>
  requires (sizeof...(Cs) > 0) && (anch::codec::Deserializer<Cs, T> && ...) && std::default_initializable<T>
  anch::events::Event<T>
  EventSubscriber<T, Cs...>::eventOf(const anch::msg::Message& message, const std::string& source) {
    anch::events::Event<T> event;
    message.body(event.body, anch::codec::Codecs<Cs...>{});
    for(const auto& [name, value] : message.getProperties()) {
      event.headers.emplace(name, value);
    }
    event.headers.insert_or_assign(std::string(anch::msg::EVENT_SOURCE_HEADER), source);
    return event;
  }
  // EventSubscriber -

}
