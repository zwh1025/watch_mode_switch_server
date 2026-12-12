#include <exception>
#include <iostream>
#include <string>

#include "watch/config.h"
#include "watch/epoll_server.h"
#include "watch/logger.h"
#include "watch/version.h"

int main(int argc, char** argv) {
    watch::ServerConfig config;
    try {
        config = watch::parse_command_line(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "argument error: " << error.what() << "\n\n";
        watch::print_usage(argv[0]);
        return 2;
    }

    if (config.show_help) {
        watch::print_usage(argv[0]);
        return 0;
    }

    watch::Logger logger(config.log_path, watch::LogLevel::Info);
    watch::EpollServer server(config, logger);

    std::string error;
    if (!server.start(error)) {
        logger.error("failed to start server: " + error);
        return 1;
    }

    logger.info("watch_server " + std::string(WATCH_VERSION) + " listening on " +
                config.bind_address + ":" + std::to_string(server.port()));
    server.run();
    logger.info("watch_server stopped");
    return 0;
}
