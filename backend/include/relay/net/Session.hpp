#pragma once

#include "relay/Model.hpp"
#include "relay/Router.hpp"

#include <atomic>
#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/websocket.hpp>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace relay {

struct Config;
class SessionRegistry;

/// Shared objects handed to every session.
struct Context {
    const Config& config;
    Router& router;
    SessionRegistry& registry;
    /// Runs the authentication requests, so that password hashing never blocks the network threads
    /// and its memory use stays bounded.
    boost::asio::thread_pool& authWorkers;
};

/// One WebSocket connection. Owns its stream; every handler runs on the connection strand.
class Session : public std::enable_shared_from_this<Session> {
public:
    Session(boost::asio::ip::tcp::socket&& socket, Context& context);

    void run();
    /// Queues a text frame. Thread-safe.
    void send(std::string frame);
    /// Starts a clean close. Thread-safe.
    void close();

    /// Authenticated user id, or -1.
    Id userId() const { return _userId.load(); }
    /// Hash of the session token in use, or empty. Thread-safe.
    std::string tokenHash() const;

private:
    void onRequest(boost::beast::error_code ec, std::size_t bytes);
    void onAccept(boost::beast::error_code ec);
    void doRead();
    void onRead(boost::beast::error_code ec, std::size_t bytes);
    /// Sends the reply and the events of a handled request, then reads the next one.
    void onHandled(RouteResult result);
    void doWrite();
    void onWrite(boost::beast::error_code ec, std::size_t bytes);
    void doClose();
    void finish();
    bool originAllowed() const;
    void updatePresence();

    boost::beast::websocket::stream<boost::beast::tcp_stream> _ws;
    boost::beast::flat_buffer _buffer;
    boost::beast::http::request<boost::beast::http::string_body> _request;
    std::deque<std::string> _queue;
    SessionState _state;
    std::atomic<Id> _userId { -1 };
    mutable std::mutex _tokenMutex;
    std::string _tokenHash; ///< copy of _state.tokenHash, readable from other threads
    bool _open = false;
    bool _closing = false;
    bool _finished = false;
    std::string _remote;
    Context& _context;
};

/// Accepts TCP connections and starts a Session for each one.
class Listener : public std::enable_shared_from_this<Listener> {
public:
    Listener(boost::asio::io_context& ioc, const boost::asio::ip::tcp::endpoint& endpoint, Context& context);

    void run();
    void stop();

private:
    void doAccept();
    void onAccept(boost::beast::error_code ec, boost::asio::ip::tcp::socket socket);

    boost::asio::io_context& _ioc;
    boost::asio::ip::tcp::acceptor _acceptor;
    Context& _context;
};

} // namespace relay
