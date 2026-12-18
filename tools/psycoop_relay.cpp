#include "net/relay_server.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

namespace {

std::atomic<bool> g_keep_running{true};

void handle_signal(int) {
    g_keep_running.store(false);
}

} // namespace

int main(int argc, char** argv) {
    std::uint16_t port = psycoop::PsyCoopRelayServer::kDefaultPort;
    std::string blocklist_path;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if ((arg == "--port" || arg == "-p") && i + 1 < argc) {
            const int parsed = std::atoi(argv[++i]);
            if (parsed >= 1 && parsed <= 65535) {
                port = static_cast<std::uint16_t>(parsed);
            }
        } else if ((arg == "--blocklist" || arg == "-b") && i + 1 < argc) {
            blocklist_path = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "psycoop-relay - MIT UDP Matchmaking & NAT Hole-Punching Server\n"
                      << "Usage: psycoop_relay [port] [--port 27779] [--blocklist /path/to/external_wordlist.txt]\n";
            return 0;
        } else if (!arg.empty() && arg[0] >= '0' && arg[0] <= '9') {
            const int parsed = std::atoi(arg.c_str());
            if (parsed >= 1 && parsed <= 65535) {
                port = static_cast<std::uint16_t>(parsed);
            }
        }
    }

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    psycoop::PsyCoopRelayServer server;
    if (!blocklist_path.empty()) {
        if (server.load_blocklist_file(blocklist_path)) {
            std::cout << "[psycoop-relay] Loaded " << server.blocklist_size()
                      << " external word-filter entries from " << blocklist_path << "\n";
        } else {
            std::cerr << "[psycoop-relay] Warning: could not open blocklist file " << blocklist_path << "\n";
        }
    }
    if (!server.start(port)) {
        std::cerr << "[psycoop-relay] Failed to bind UDP port " << port << "\n";
        return 1;
    }

    std::cout << "[psycoop-relay] Listening on UDP " << server.local_port()
              << " (Ctrl+C to stop)\n";

    std::size_t last_rooms = 0;
    while (g_keep_running.load()) {
        server.poll_once();
        const std::size_t rooms = server.active_room_count();
        if (rooms != last_rooms) {
            last_rooms = rooms;
            std::cout << "[psycoop-relay] Active rooms: " << rooms << "\n";
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    server.stop();
    std::cout << "[psycoop-relay] Shutdown complete.\n";
    return 0;
}
