#pragma once

#include "relay/Model.hpp"

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace relay {

class Session;

/// Tracks the open sessions and routes events to users (one user may have several sessions).
class SessionRegistry {
public:
    void add(const std::shared_ptr<Session>& session);
    /// Removes a session. Returns true when its user has no other open session.
    bool remove(const Session* session);

    /// Ids of the users that have at least one authenticated session.
    std::set<Id> onlineUsers() const;
    bool isOnline(Id userId, const Session* except = nullptr) const;

    /// Sends a frame to every session of the given users, except one session.
    void sendToUsers(const std::vector<Id>& userIds, const std::string& frame, const Session* except = nullptr) const;
    /// Sends a frame to every authenticated session, except one session.
    void sendToAuthenticated(const std::string& frame, const Session* except = nullptr) const;

    /// Closes the open sessions of a user that use one of these tokens (revoked tokens): their
    /// clients reconnect and find the session revoked.
    void closeSessions(Id userId, const std::vector<std::string>& tokenHashes) const;

    std::size_t size() const;
    void closeAll() const;

private:
    std::vector<std::shared_ptr<Session>> snapshot() const;

    mutable std::mutex _mutex;
    std::map<const Session*, std::weak_ptr<Session>> _sessions;
};

} // namespace relay
