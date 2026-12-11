#include "relay/Log.hpp"
#include "relay/net/Session.hpp"

namespace beast = boost::beast;
namespace net = boost::asio;
using tcp = net::ip::tcp;

namespace relay {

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
