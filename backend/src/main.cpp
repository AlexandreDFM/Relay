#include "relay/Commands.hpp"
#include "relay/Config.hpp"
#include "relay/Log.hpp"
#include "relay/Session.hpp"
#include "relay/SessionRegistry.hpp"
#include "relay/Store.hpp"

#include <boost/asio.hpp>
#include <chrono>
#include <csignal>
#include <exception>
#include <thread>
#include <vector>

namespace net = boost::asio;

int main()
{
    try {
        relay::Config config = relay::Config::fromEnvironment();
        relay::log::setLevel(config.logLevel);

        relay::Store::seedIfEmpty(config.dataDir, config.seedDir);
        relay::Store store(config.dataDir);
        relay::SessionRegistry registry;
        relay::Commands commands(store, registry);
        relay::Context context { config, commands, registry };

        net::io_context ioc(static_cast<int>(config.threads));
        auto endpoint = net::ip::tcp::endpoint(net::ip::make_address(config.host), config.port);
        auto listener = std::make_shared<relay::Listener>(ioc, endpoint, context);
        listener->run();

        // Graceful shutdown: stop accepting, close sessions, then stop after a short grace period.
        net::signal_set signals(ioc, SIGINT, SIGTERM);
        net::steady_timer stopTimer(ioc);
        signals.async_wait([&](const boost::system::error_code& ec, int signal) {
            if (ec)
                return;
            relay::log::info("signal {} received, shutting down", signal);
            listener->stop();
            registry.closeAll();
            stopTimer.expires_after(std::chrono::seconds(2));
            stopTimer.async_wait([&](const boost::system::error_code&) { ioc.stop(); });
        });

        relay::log::info(
            "Relay server listening on ws://{}:{} ({} thread(s))", config.host, config.port, config.threads);

        std::vector<std::thread> workers;
        for (unsigned i = 1; i < config.threads; ++i)
            workers.emplace_back([&ioc] { ioc.run(); });
        ioc.run();
        for (auto& worker : workers)
            worker.join();

        relay::log::info("server stopped");
        return 0;
    } catch (const std::exception& error) {
        relay::log::error("fatal: {}", error.what());
        return 1;
    }
}
