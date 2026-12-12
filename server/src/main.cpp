#include <unistd.h>

#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

#include "watch/cli.h"
#include "watch/config.h"
#include "watch/epoll_server.h"
#include "watch/logger.h"
#include "watch/version.h"

int main(int argc, char** argv) {
    try {
        watch::ServerConfig config = watch::parse_command_line(argc, argv);

        if (config.show_help) {
            watch::print_usage(argv[0]);
            return 0;
        }
        if (config.check_config) {
            watch::print_config(config);
            return 0;
        }

        watch::Logger logger(config.log_path, config.log_level);
        watch::EpollServer server(std::move(config), logger);

        std::string error;
        if (!server.start(error)) {
            logger.error("failed to start server: " + error);
            return 1;
        }

        watch::CliShell cli(
            [&server](std::shared_ptr<watch::CliRequest> request) {
                server.submit_cli(std::move(request));
            });
        cli.start();

        logger.info("watch_server " + std::string(WATCH_VERSION) + " listening on " +
                    std::to_string(server.port()) + " (pid=" +
                    std::to_string(static_cast<long long>(getpid())) + ")");
        server.run();
        cli.stop();
        logger.info("watch_server stopped");
        return 0;
    } catch (const watch::ConfigError& error) {
        std::cerr << "configuration error: " << error.what() << "\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "fatal error: " << error.what() << "\n";
        return 1;
    }
}
