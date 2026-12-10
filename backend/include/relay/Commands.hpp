#pragma once

#include "relay/Protocol.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace relay {

class Store;
class SessionRegistry;

/// Event to push to other sessions after a command.
struct Event {
    std::vector<int> recipients; ///< user ids
    std::string frame;
};

struct CommandResult {
    std::string reply;
    std::optional<int> userId; ///< set when the session user changes (-1 on logout)
    std::vector<Event> events;
};

/// Executes protocol requests against the store. Stateless and thread-safe.
class Commands {
public:
    Commands(Store& store, const SessionRegistry& registry);

    /// Handles one request frame for the session's current user (-1 when anonymous).
    CommandResult handle(int userId, std::string_view frame) const;

private:
    CommandResult dispatch(int userId, const Request& request) const;

    Store& _store;
    const SessionRegistry& _registry;
};

} // namespace relay
