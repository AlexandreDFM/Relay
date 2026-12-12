#include "relay/net/SessionRegistry.hpp"

#include "relay/net/Session.hpp"

#include <algorithm>

namespace relay {

void SessionRegistry::add(const std::shared_ptr<Session>& session)
{
    std::lock_guard lock(_mutex);
    _sessions[session.get()] = session;
}

bool SessionRegistry::remove(const Session* session)
{
    const Id userId = session->userId();
    {
        std::lock_guard lock(_mutex);
        _sessions.erase(session);
    }
    return userId >= 0 && !isOnline(userId);
}

std::size_t SessionRegistry::size() const
{
    std::lock_guard lock(_mutex);
    return _sessions.size();
}

std::vector<std::shared_ptr<Session>> SessionRegistry::snapshot() const
{
    std::lock_guard lock(_mutex);
    std::vector<std::shared_ptr<Session>> sessions;
    sessions.reserve(_sessions.size());
    for (const auto& [key, weak] : _sessions)
        if (auto session = weak.lock())
            sessions.push_back(std::move(session));
    return sessions;
}

std::set<Id> SessionRegistry::onlineUsers() const
{
    std::set<Id> users;
    for (const auto& session : snapshot())
        if (const Id id = session->userId(); id >= 0)
            users.insert(id);
    return users;
}

bool SessionRegistry::isOnline(Id userId, const Session* except) const
{
    auto sessions = snapshot();
    return std::any_of(sessions.begin(), sessions.end(),
        [&](const auto& session) { return session.get() != except && session->userId() == userId; });
}

void SessionRegistry::sendToUsers(const std::vector<Id>& userIds, const std::string& frame, const Session* except) const
{
    for (const auto& session : snapshot()) {
        if (session.get() == except)
            continue;
        if (std::find(userIds.begin(), userIds.end(), session->userId()) != userIds.end())
            session->send(frame);
    }
}

void SessionRegistry::sendToAuthenticated(const std::string& frame, const Session* except) const
{
    for (const auto& session : snapshot())
        if (session.get() != except && session->userId() >= 0)
            session->send(frame);
}

void SessionRegistry::closeSessions(Id userId, const std::vector<std::string>& tokenHashes) const
{
    for (const auto& session : snapshot())
        if (session->userId() == userId
            && std::find(tokenHashes.begin(), tokenHashes.end(), session->tokenHash()) != tokenHashes.end())
            session->close();
}

void SessionRegistry::closeAll() const
{
    for (const auto& session : snapshot())
        session->close();
}

} // namespace relay
