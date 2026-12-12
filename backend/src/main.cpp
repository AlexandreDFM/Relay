#include "relay/Config.hpp"
#include "relay/Log.hpp"
#include "relay/Router.hpp"
#include "relay/db/Database.hpp"
#include "relay/db/LegacyImport.hpp"
#include "relay/db/Migrations.hpp"
#include "relay/net/Session.hpp"
#include "relay/net/SessionRegistry.hpp"
#include "relay/security/RateLimiter.hpp"
#include "relay/services/AuthService.hpp"
#include "relay/services/ChatService.hpp"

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

        relay::db::Database database(config.dbPath);
        const int schema = relay::db::migrate(database);
        relay::log::info("database {} (schema version {})", config.dbPath.string(), schema);
        relay::db::importOnFirstStart(database, config.dataDir, config.seedDir);

        relay::AuthService auth(database, {}, std::chrono::hours(24 * config.sessionTtlDays));
        relay::ChatService chat(database);
        relay::SessionRegistry registry;
        // 10 authentication attempts per client address, then one every 6 seconds.
        relay::RateLimiter authLimiter(10, 1.0 / 6.0);
        relay::Services services { auth, chat, registry, authLimiter };
        relay::Router router = relay::makeRouter(services);
        net::io_context ioc(static_cast<int>(config.threads));
        // Declared after the io_context: joined before it is destroyed.
        net::thread_pool authWorkers(config.authThreads);
        relay::Context context { config, router, registry, authWorkers };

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

        relay::log::info("Relay server (protocol v{}) listening on ws://{}:{} ({} thread(s))", relay::protocolVersion,
            config.host, config.port, config.threads);

        std::vector<std::thread> workers;
        for (unsigned i = 1; i < config.threads; ++i)
            workers.emplace_back([&ioc] { ioc.run(); });
        ioc.run();
        for (auto& worker : workers)
            worker.join();
        authWorkers.join();

        relay::log::info("server stopped");
        return 0;
    } catch (const std::exception& error) {
        relay::log::error("fatal: {}", error.what());
        return 1;
    }
}
