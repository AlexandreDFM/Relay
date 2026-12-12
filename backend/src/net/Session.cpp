#include "relay/net/Session.hpp"

#include "relay/Config.hpp"
#include "relay/Log.hpp"
#include "relay/Protocol.hpp"
#include "relay/net/SessionRegistry.hpp"

#include <algorithm>
#include <chrono>

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace net = boost::asio;
using tcp = net::ip::tcp;

namespace relay {

namespace {
    std::string presenceEvent(Id userId, bool online)
    {
        return formatEvent("presence.updated", { { "userId", userId }, { "online", online } });
    }

    std::string_view trim(std::string_view text)
    {
        while (!text.empty() && text.front() == ' ')
            text.remove_prefix(1);
        while (!text.empty() && text.back() == ' ')
            text.remove_suffix(1);
        return text;
    }
} // namespace

// ---- Session ----

Session::Session(tcp::socket&& socket, Context& context)
    : _ws(std::move(socket))
    , _context(context)
{
    beast::error_code ec;
    auto endpoint = beast::get_lowest_layer(_ws).socket().remote_endpoint(ec);
    _state.remoteAddress = ec ? "unknown" : endpoint.address().to_string();
    _remote = ec ? "unknown" : _state.remoteAddress + ":" + std::to_string(endpoint.port());
}

void Session::run()
{
    // Read the HTTP upgrade request first, to check its Origin header.
    net::dispatch(_ws.get_executor(), [self = shared_from_this()] {
        beast::get_lowest_layer(self->_ws).expires_after(std::chrono::seconds(30));
        http::async_read(self->_ws.next_layer(), self->_buffer, self->_request,
            beast::bind_front_handler(&Session::onRequest, self));
    });
}

bool Session::originAllowed() const
{
    const auto& allowed = _context.config.allowedOrigins;
    if (allowed.empty())
        return true;
    auto origin = _request[http::field::origin];
    // Native mobile clients send no Origin header.
    if (origin.empty())
        return true;
    return std::find(allowed.begin(), allowed.end(), std::string_view(origin.data(), origin.size())) != allowed.end();
}

void Session::onRequest(beast::error_code ec, std::size_t /*bytes*/)
{
    if (ec || !websocket::is_upgrade(_request) || !originAllowed()) {
        if (!ec)
            log::warn("rejected connection from {} (not a WebSocket upgrade or origin not allowed)", _remote);
        beast::error_code ignored;
        beast::get_lowest_layer(_ws).socket().shutdown(tcp::socket::shutdown_both, ignored);
        return;
    }

    // Behind a reverse proxy, the client address is the last entry the proxy appended.
    if (_context.config.trustProxy) {
        auto forwarded = _request["X-Forwarded-For"];
        std::string_view list(forwarded.data(), forwarded.size());
        if (auto last = trim(list.substr(list.rfind(',') == std::string_view::npos ? 0 : list.rfind(',') + 1));
            !last.empty())
            _state.remoteAddress = std::string(last);
    }

    beast::get_lowest_layer(_ws).expires_never();
    _ws.set_option(websocket::stream_base::timeout::suggested(beast::role_type::server));
    _ws.set_option(websocket::stream_base::decorator(
        [](websocket::response_type& response) { response.set(http::field::server, "relay"); }));
    _ws.read_message_max(limits::maxFrame);
    _ws.async_accept(_request, beast::bind_front_handler(&Session::onAccept, shared_from_this()));
}

void Session::onAccept(beast::error_code ec)
{
    if (ec) {
        log::debug("handshake with {} failed: {}", _remote, ec.message());
        return;
    }
    _open = true;
    _context.registry.add(shared_from_this());
    log::info("client connected: {}", _remote);
    if (!_queue.empty())
        doWrite();
    doRead();
}

void Session::doRead()
{
    _ws.async_read(_buffer, beast::bind_front_handler(&Session::onRead, shared_from_this()));
}

void Session::onRead(beast::error_code ec, std::size_t /*bytes*/)
{
    if (ec) {
        if (ec != websocket::error::closed)
            log::debug("read from {} ended: {}", _remote, ec.message());
        finish();
        return;
    }

    if (!_ws.got_text()) {
        _buffer.consume(_buffer.size());
        send(formatError({}, ErrorCode::BadRequest, "binary frames are not supported"));
        doRead();
        return;
    }

    std::string frame = beast::buffers_to_string(_buffer.data());
    _buffer.consume(_buffer.size());

    // Authentication requests may hash a password: they run on the authentication workers, and the
    // connection reads nothing else meanwhile, so its state is never touched by two threads at once.
    // A false match (a message quoting "auth.) only takes the same detour.
    if (frame.find("\"auth.") != std::string::npos) {
        net::post(_context.authWorkers, [self = shared_from_this(), frame = std::move(frame)] {
            RouteResult result = self->_context.router.handle(self->_state, frame);
            net::post(self->_ws.get_executor(),
                [self, result = std::move(result)]() mutable { self->onHandled(std::move(result)); });
        });
        return;
    }
    onHandled(_context.router.handle(_state, frame));
}

void Session::onHandled(RouteResult result)
{
    send(std::move(result.reply));
    updatePresence();
    for (const auto& event : result.events) {
        if (event.broadcast)
            _context.registry.sendToAuthenticated(event.frame, this);
        else
            _context.registry.sendToUsers(event.recipients, event.frame, this);
    }

    doRead();
}

std::string Session::tokenHash() const
{
    std::lock_guard lock(_tokenMutex);
    return _tokenHash;
}

void Session::updatePresence()
{
    {
        std::lock_guard lock(_tokenMutex);
        _tokenHash = _state.tokenHash;
    }

    const Id userId = _state.userId.value_or(-1);
    const Id previous = _userId.exchange(userId);
    if (previous == userId)
        return;
    if (previous >= 0 && !_context.registry.isOnline(previous))
        _context.registry.sendToAuthenticated(presenceEvent(previous, false));
    if (userId >= 0 && !_context.registry.isOnline(userId, this))
        _context.registry.sendToAuthenticated(presenceEvent(userId, true), this);
}

void Session::send(std::string frame)
{
    net::post(_ws.get_executor(), [self = shared_from_this(), frame = std::move(frame)]() mutable {
        if (self->_finished || self->_closing)
            return;
        self->_queue.push_back(std::move(frame));
        if (self->_open && self->_queue.size() == 1)
            self->doWrite();
    });
}

void Session::doWrite()
{
    _ws.text(true);
    _ws.async_write(net::buffer(_queue.front()), beast::bind_front_handler(&Session::onWrite, shared_from_this()));
}

void Session::onWrite(beast::error_code ec, std::size_t /*bytes*/)
{
    if (ec) {
        log::debug("write to {} failed: {}", _remote, ec.message());
        finish();
        return;
    }
    _queue.pop_front();
    if (!_queue.empty() && _open)
        doWrite();
    else if (_queue.empty() && _closing)
        doClose();
}

void Session::close()
{
    net::post(_ws.get_executor(), [self = shared_from_this()] {
        if (!self->_open || self->_closing)
            return;
        self->_closing = true;
        // A close must not overlap a pending write: wait for the queue to drain.
        if (self->_queue.empty())
            self->doClose();
    });
}

void Session::doClose()
{
    _open = false;
    _ws.async_close(
        websocket::close_code::going_away, [self = shared_from_this()](beast::error_code) { self->finish(); });
}

void Session::finish()
{
    if (_finished)
        return;
    _finished = true;
    _open = false;
    _queue.clear();

    const Id userId = _userId.load();
    const bool wentOffline = _context.registry.remove(this);
    if (wentOffline)
        _context.registry.sendToAuthenticated(presenceEvent(userId, false));
    log::info("client disconnected: {}", _remote);
}

} // namespace relay
