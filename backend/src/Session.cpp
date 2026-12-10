#include "relay/Session.hpp"

#include "relay/Commands.hpp"
#include "relay/Config.hpp"
#include "relay/Log.hpp"
#include "relay/Protocol.hpp"
#include "relay/SessionRegistry.hpp"

#include <algorithm>
#include <chrono>

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace net = boost::asio;
using tcp = net::ip::tcp;

namespace relay {

namespace {
    std::string presenceEvent(std::string_view type, int userId)
    {
        return formatEvent({ { "event", type }, { "userId", userId } });
    }
} // namespace

// ---- Session ----

Session::Session(tcp::socket&& socket, Context& context)
    : _ws(std::move(socket))
    , _context(context)
{
    beast::error_code ec;
    auto endpoint = beast::get_lowest_layer(_ws).socket().remote_endpoint(ec);
    _remote = ec ? "unknown" : endpoint.address().to_string() + ":" + std::to_string(endpoint.port());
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

void Session::onRequest(beast::error_code ec, std::size_t)
{
    if (ec || !websocket::is_upgrade(_request) || !originAllowed()) {
        if (!ec)
            log::warn("rejected connection from {} (not a WebSocket upgrade or origin not allowed)", _remote);
        beast::error_code ignored;
        beast::get_lowest_layer(_ws).socket().shutdown(tcp::socket::shutdown_both, ignored);
        return;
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

void Session::onRead(beast::error_code ec, std::size_t)
{
    if (ec) {
        if (ec != websocket::error::closed)
            log::debug("read from {} ended: {}", _remote, ec.message());
        finish();
        return;
    }

    std::string frame = beast::buffers_to_string(_buffer.data());
    _buffer.consume(_buffer.size());

    CommandResult result = _context.commands.handle(_userId.load(), frame);
    if (result.userId)
        setUser(*result.userId);

    send(std::move(result.reply));
    for (const auto& event : result.events)
        _context.registry.sendToUsers(event.recipients, event.frame, this);

    doRead();
}

void Session::setUser(int userId)
{
    int previous = _userId.exchange(userId);
    if (previous == userId)
        return;
    if (previous >= 0 && !_context.registry.isOnline(previous))
        _context.registry.sendToAuthenticated(presenceEvent("user.offline", previous));
    if (userId >= 0 && !_context.registry.isOnline(userId, this))
        _context.registry.sendToAuthenticated(presenceEvent("user.online", userId), this);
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

void Session::onWrite(beast::error_code ec, std::size_t)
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

    int userId = _userId.load();
    bool wentOffline = _context.registry.remove(this);
    if (wentOffline)
        _context.registry.sendToAuthenticated(presenceEvent("user.offline", userId));
    log::info("client disconnected: {}", _remote);
}

// ---- Listener ----

Listener::Listener(net::io_context& ioc, const tcp::endpoint& endpoint, Context& context)
    : _ioc(ioc)
    , _acceptor(net::make_strand(ioc))
    , _context(context)
{
    _acceptor.open(endpoint.protocol());
    _acceptor.set_option(net::socket_base::reuse_address(true));
    _acceptor.bind(endpoint);
    _acceptor.listen(net::socket_base::max_listen_connections);
}

void Listener::run()
{
    doAccept();
}

void Listener::stop()
{
    net::post(_acceptor.get_executor(), [self = shared_from_this()] {
        beast::error_code ignored;
        self->_acceptor.close(ignored);
    });
}

void Listener::doAccept()
{
    _acceptor.async_accept(net::make_strand(_ioc), beast::bind_front_handler(&Listener::onAccept, shared_from_this()));
}

void Listener::onAccept(beast::error_code ec, tcp::socket socket)
{
    if (ec) {
        if (ec != net::error::operation_aborted)
            log::warn("accept failed: {}", ec.message());
        if (!_acceptor.is_open())
            return;
    } else {
        std::make_shared<Session>(std::move(socket), _context)->run();
    }
    doAccept();
}

} // namespace relay
