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
#include "msg/memoryBroker.hpp"

#include "msg/msgException.hpp"
#include "msg/receiver.hpp"
#include "msg/session.hpp"

#include <array>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>

using anch::msg::MemoryBroker;
using anch::msg::Capability;
using anch::msg::MsgException;


namespace anch::msg::detail {

  /*! Memory provider clock (delays and expirations) */
  using Clock = std::chrono::steady_clock;

  /*!
   * Queued message
   */
  struct MemoryEntry {
    /*! The message */
    anch::msg::Message message;
    /*! Priority (0 to 9) */
    uint8_t priority;
    /*! Number of deliveries already done */
    uint32_t deliveries;
    /*! Expiration instant */
    std::optional<Clock::time_point> expiration;
  };

  /*!
   * Messages of a queue or a subscription: ready messages by priority, then delayed messages
   */
  struct MemoryQueue {
    /*! Ready messages, by priority */
    std::array<std::deque<anch::msg::detail::MemoryEntry>, 10> ready;
    /*! Delayed messages, by delivery instant */
    std::multimap<Clock::time_point, anch::msg::detail::MemoryEntry> delayed;

    /*!
     * Add a ready message
     *
     * \param entry the message
     * \param front \c true to deliver it first in its priority (message delivered again)
     */
    void push(anch::msg::detail::MemoryEntry entry, bool front = false) {
      std::deque<anch::msg::detail::MemoryEntry>& messages = ready[entry.priority];
      if(front) {
	messages.push_front(std::move(entry));
      } else {
	messages.push_back(std::move(entry));
      }
    }

    /*!
     * Take the next message: delayed messages which are due become ready, expired messages are dropped
     *
     * \param now the current instant
     *
     * \return the message with the highest priority, if any
     */
    std::optional<anch::msg::detail::MemoryEntry> pop(Clock::time_point now) {
      while(!delayed.empty() && delayed.begin()->first <= now) {
	push(std::move(delayed.begin()->second));
	delayed.erase(delayed.begin());
      }
      for(std::size_t priority = ready.size() ; priority > 0 ; --priority) {
	std::deque<anch::msg::detail::MemoryEntry>& messages = ready[priority - 1];
	while(!messages.empty()) {
	  anch::msg::detail::MemoryEntry entry = std::move(messages.front());
	  messages.pop_front();
	  if(entry.expiration && *entry.expiration <= now) {
	    continue;
	  }
	  return entry;
	}
      }
      return std::nullopt;
    }

    /*!
     * Next delayed message instant
     *
     * \return the instant, if there is a delayed message
     */
    std::optional<Clock::time_point> nextDelayed() const {
      if(delayed.empty()) {
	return std::nullopt;
      }
      return delayed.begin()->first;
    }
  };

  /*!
   * Subscription of a topic
   */
  struct MemorySubscription {
    /*! Subscription messages */
    std::shared_ptr<anch::msg::detail::MemoryQueue> queue;
    /*! \c true when shared */
    bool shared;
    /*! Number of open receivers */
    uint32_t receivers;
  };

  /*!
   * Topic: named subscriptions and temporary subscriptions
   */
  struct MemoryTopic {
    /*! Named subscriptions */
    std::map<std::string, anch::msg::detail::MemorySubscription, std::less<>> subscriptions;
    /*! Temporary subscriptions, by identifier */
    std::map<uint64_t, std::shared_ptr<anch::msg::detail::MemoryQueue>> temporaries;
  };

  /*!
   * Broker state, shared by the broker and its connections
   */
  struct MemoryState {
    /*! State mutex */
    std::mutex mutex;
    /*! Notified when messages are added */
    std::condition_variable cond;
    /*! Queues */
    std::map<std::string, std::shared_ptr<anch::msg::detail::MemoryQueue>, std::less<>> queues;
    /*! Topics */
    std::map<std::string, anch::msg::detail::MemoryTopic, std::less<>> topics;
    /*! Last identifier (temporary subscriptions and deliveries) */
    uint64_t lastId = 0;

    /*!
     * Get or create a queue (mutex has to be locked)
     *
     * \param name the queue name
     *
     * \return the queue
     */
    std::shared_ptr<anch::msg::detail::MemoryQueue> queue(std::string_view name) {
      auto iter = queues.find(name);
      if(iter == queues.end()) {
	iter = queues.emplace(std::string(name), std::make_shared<anch::msg::detail::MemoryQueue>()).first;
      }
      return iter->second;
    }

    /*!
     * Add a message to a queue (mutex has to be locked)
     *
     * \param queue the queue
     * \param entry the message
     * \param delay the delivery delay
     */
    static void enqueue(anch::msg::detail::MemoryQueue& queue, anch::msg::detail::MemoryEntry entry,
			const std::optional<std::chrono::milliseconds>& delay) {
      if(delay && delay->count() > 0) {
	queue.delayed.emplace(Clock::now() + *delay, std::move(entry));
      } else {
	queue.push(std::move(entry));
      }
    }
  };

  /*!
   * Memory receiver
   */
  class MemoryReceiver: public anch::msg::Receiver {
  private:
    /*! Broker state */
    std::shared_ptr<anch::msg::detail::MemoryState> _state;
    /*! Received messages */
    std::shared_ptr<anch::msg::detail::MemoryQueue> _queue;
    /*! Messages which are not settled, by delivery identifier */
    std::map<uint64_t, anch::msg::detail::MemoryEntry> _pending;
    /*! Temporary subscription identifier */
    std::optional<uint64_t> _temporary;

  public:
    /*!
     * \ref MemoryReceiver constructor
     *
     * \param state the broker state
     * \param queue the received messages
     * \param temporary the temporary subscription identifier
     * \param source the source
     * \param acknowledge the acknowledgement mode
     */
    MemoryReceiver(std::shared_ptr<anch::msg::detail::MemoryState> state,
		   std::shared_ptr<anch::msg::detail::MemoryQueue> queue, std::optional<uint64_t> temporary,
		   const anch::msg::Source& source, anch::msg::Acknowledge acknowledge):
      anch::msg::Receiver(source, acknowledge, MemoryBroker::capabilities()),
      _state(std::move(state)),
      _queue(std::move(queue)),
      _pending(),
      _temporary(temporary) {
      // Nothing to do
    }

    /*!
     * \ref MemoryReceiver destructor
     */
    ~MemoryReceiver() noexcept override {
      close();
    }

  protected:
    std::optional<anch::msg::Delivery> doReceive(std::chrono::milliseconds timeout) override {
      std::unique_lock<std::mutex> lock(_state->mutex);
      const Clock::time_point deadline = Clock::now() + timeout;
      while(true) {
	const Clock::time_point now = Clock::now();
	std::optional<anch::msg::detail::MemoryEntry> entry = _queue->pop(now);
	if(entry) {
	  ++entry->deliveries;
	  const uint64_t id = ++_state->lastId;
	  anch::msg::Message message = entry->message;
	  const uint32_t count = entry->deliveries;
	  _pending.emplace(id, std::move(*entry));
	  return makeDelivery(std::move(message), count, id);
	}
	if(now >= deadline) {
	  return std::nullopt;
	}
	Clock::time_point wakeUp = deadline;
	std::optional<Clock::time_point> next = _queue->nextDelayed();
	if(next && *next < wakeUp) {
	  wakeUp = *next;
	}
	_state->cond.wait_until(lock, wakeUp);
      }
    }

    void doAcknowledge(const anch::msg::Delivery& delivery) override {
      std::lock_guard<std::mutex> lock(_state->mutex);
      _pending.erase(std::any_cast<uint64_t>(tokenOf(delivery)));
    }

    void doReject(const anch::msg::Delivery& delivery, bool requeue) override {
      {
	std::lock_guard<std::mutex> lock(_state->mutex);
	auto node = _pending.extract(std::any_cast<uint64_t>(tokenOf(delivery)));
	if(node.empty()) {
	  return;
	}
	anch::msg::detail::MemoryEntry& entry = node.mapped();
	if(requeue) {
	  _queue->push(std::move(entry), true);
	} else {
	  std::shared_ptr<anch::msg::detail::MemoryQueue> deadLetters = _state->queue(MemoryBroker::DEAD_LETTER_QUEUE);
	  if(deadLetters == _queue) {
	    return;
	  }
	  deadLetters->push(anch::msg::detail::MemoryEntry{std::move(entry.message), entry.priority, 0, std::nullopt});
	}
      }
      _state->cond.notify_all();
    }

    void doClose() override {
      {
	std::lock_guard<std::mutex> lock(_state->mutex);
	// Messages which are not settled are delivered again, in their reception order
	for(auto iter = _pending.rbegin() ; iter != _pending.rend() ; ++iter) {
	  _queue->push(std::move(iter->second), true);
	}
	_pending.clear();
	if(const anch::msg::Subscription* subscription = std::get_if<anch::msg::Subscription>(&getSource())) {
	  auto topic = _state->topics.find(subscription->topic.name);
	  if(topic != _state->topics.end()) {
	    if(_temporary) {
	      topic->second.temporaries.erase(*_temporary);
	    } else {
	      auto sub = topic->second.subscriptions.find(subscription->name);
	      if(sub != topic->second.subscriptions.end() && sub->second.receivers > 0) {
		--sub->second.receivers;
	      }
	    }
	  }
	}
      }
      _state->cond.notify_all();
    }
  };

  /*!
   * Memory session
   */
  class MemorySession: public anch::msg::Session {
  private:
    /*! Broker state */
    std::shared_ptr<anch::msg::detail::MemoryState> _state;

  public:
    /*!
     * \ref MemorySession constructor
     *
     * \param state the broker state
     * \param acknowledge the acknowledgement mode
     */
    MemorySession(std::shared_ptr<anch::msg::detail::MemoryState> state, anch::msg::Acknowledge acknowledge):
      anch::msg::Session(acknowledge, false, MemoryBroker::capabilities()),
      _state(std::move(state)) {
      // Nothing to do
    }

    /*!
     * \ref MemorySession destructor
     */
    ~MemorySession() noexcept override {
      close();
    }

  protected:
    void doSend(const anch::msg::Destination& destination, const anch::msg::Message& message,
		const anch::msg::SendOptions& options) override {
      anch::msg::detail::MemoryEntry entry{message, options.priority.value_or(4), 0, std::nullopt};
      if(options.timeToLive) {
	entry.expiration = Clock::now() + options.delay.value_or(std::chrono::milliseconds::zero())
	  + *options.timeToLive;
      }
      {
	std::lock_guard<std::mutex> lock(_state->mutex);
	if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&destination)) {
	  MemoryState::enqueue(*_state->queue(queue->name), std::move(entry), options.delay);
	} else {
	  auto topic = _state->topics.find(std::get<anch::msg::Topic>(destination).name);
	  if(topic == _state->topics.end()) {
	    return;  // No subscription
	  }
	  for(auto& [name, subscription] : topic->second.subscriptions) {
	    MemoryState::enqueue(*subscription.queue, entry, options.delay);
	  }
	  for(auto& [id, queue] : topic->second.temporaries) {
	    MemoryState::enqueue(*queue, entry, options.delay);
	  }
	}
      }
      _state->cond.notify_all();
    }

    std::unique_ptr<anch::msg::Receiver> makeReceiver(const anch::msg::Source& source) override {
      std::lock_guard<std::mutex> lock(_state->mutex);
      if(const anch::msg::Queue* queue = std::get_if<anch::msg::Queue>(&source)) {
	return std::make_unique<MemoryReceiver>(_state, _state->queue(queue->name), std::nullopt, source,
						getAcknowledge());
      }
      const anch::msg::Subscription& subscription = std::get<anch::msg::Subscription>(source);
      MemoryTopic& topic = _state->topics[subscription.topic.name];
      if(subscription.name.empty()) {
	const uint64_t id = ++_state->lastId;
	std::shared_ptr<MemoryQueue> queue = std::make_shared<MemoryQueue>();
	topic.temporaries.emplace(id, queue);
	return std::make_unique<MemoryReceiver>(_state, queue, id, source, getAcknowledge());
      }
      auto iter = topic.subscriptions.find(subscription.name);
      if(iter == topic.subscriptions.end()) {
	iter = topic.subscriptions.emplace(subscription.name,
					   MemorySubscription{std::make_shared<MemoryQueue>(), subscription.shared, 0}).first;
      } else if(iter->second.shared != subscription.shared) {
	throw MsgException("Subscription " + anch::msg::toString(source) + " is "
			   + (iter->second.shared ? "" : "not ") + "shared");
      } else if(!subscription.shared && iter->second.receivers > 0) {
	throw MsgException("Subscription " + anch::msg::toString(source)
			   + " is not shared and already has a receiver");
      }
      ++iter->second.receivers;
      return std::make_unique<MemoryReceiver>(_state, iter->second.queue, std::nullopt, source, getAcknowledge());
    }

    void doUnsubscribe(const anch::msg::Subscription& subscription) override {
      std::lock_guard<std::mutex> lock(_state->mutex);
      auto topic = _state->topics.find(subscription.topic.name);
      if(topic == _state->topics.end()) {
	return;
      }
      auto iter = topic->second.subscriptions.find(subscription.name);
      if(iter == topic->second.subscriptions.end()) {
	return;
      }
      if(iter->second.receivers > 0) {
	throw MsgException("Subscription " + anch::msg::toString(anch::msg::Source(subscription))
			   + " has receivers");
      }
      topic->second.subscriptions.erase(iter);
    }

    void doCommit() override {
      throw MsgException("Memory provider has no transaction");
    }

    void doRollback() override {
      throw MsgException("Memory provider has no transaction");
    }

    void doClose() override {
      // Nothing to do
    }
  };

  /*!
   * Memory connection
   */
  class MemoryConnection: public anch::msg::Connection {
  private:
    /*! Broker state */
    std::shared_ptr<anch::msg::detail::MemoryState> _state;

  public:
    /*!
     * \ref MemoryConnection constructor
     *
     * \param state the broker state
     */
    explicit MemoryConnection(std::shared_ptr<anch::msg::detail::MemoryState> state):
      anch::msg::Connection(MemoryBroker::capabilities()),
      _state(std::move(state)) {
      // Nothing to do
    }

    /*!
     * \ref MemoryConnection destructor
     */
    ~MemoryConnection() noexcept override {
      close();
    }

  protected:
    std::unique_ptr<anch::msg::Session> makeSession(anch::msg::Acknowledge acknowledge, bool) override {
      return std::make_unique<MemorySession>(_state, acknowledge);
    }

    bool checkConnection() const noexcept override {
      return true;
    }

    void doClose() override {
      // Nothing to do
    }
  };

}


// Constructors +
MemoryBroker::MemoryBroker(): _state(std::make_shared<anch::msg::detail::MemoryState>()) {
  // Nothing to do
}
// Constructors -

// Destructor +
MemoryBroker::~MemoryBroker() noexcept {
  // Nothing to do
}
// Destructor -

// Methods +
std::shared_ptr<anch::msg::Connection>
MemoryBroker::connect() {
  return std::make_shared<anch::msg::detail::MemoryConnection>(_state);
}

anch::msg::Capabilities
MemoryBroker::capabilities() {
  return anch::msg::Capabilities{
    Capability::QUEUES,
    Capability::TOPICS,
    Capability::DURABLE_SUBSCRIPTIONS,
    Capability::SHARED_SUBSCRIPTIONS,
    Capability::ACKNOWLEDGE,
    Capability::REQUEUE,
    Capability::DEAD_LETTER,
    Capability::DELIVERY_COUNT,
    Capability::PRIORITY,
    Capability::EXPIRATION,
    Capability::DELAY,
    Capability::PROPERTIES
  };
}
// Methods -
