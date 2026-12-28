// Who gets a place in a game: joiners have to answer the host's challenge, one person's wrong
// passwords don't keep others out, and players who drop out get back in.
#include "adapter/engine_adapter.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "net/psynet.h"
#include "net/security_utils.h"
#include "net/serializer.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

#ifdef __linux__
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

struct Game final : EngineAdapter {
    PlayerState state{};
    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return "CAMA"; }
    PlayerState read_local_player_state() const override { return state; }
    SavedProgression read_local_saved_progression() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void warp_to_level(const std::string&) override {}
    bool execute_game_lua(const std::string&) override { return true; }
    std::vector<WorldEvent> applied;
    void apply_remote_world_event(const WorldEvent& ev) override { applied.push_back(ev); }
};

std::vector<std::uint8_t> hello(const std::string& name, std::uint32_t number, const std::string& challenge = "",
                                const std::string& password = "", const std::string& token = "", const std::string& token_key = "") {
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::HandshakeHello, 0, 0});
    w.write_string(name);
    w.write_string("CAMA");
    w.write_u16(0);
    w.write_string(challenge.empty() ? "" : challenge_proof("password", challenge, hash_lobby_password(password)));
    w.write_u32(number);
    w.write_u8(0);
    w.write_u16(kProtocolVersion);
    w.write_string(challenge.empty() ? std::string(32, '0') : challenge);
    w.write_string(challenge.empty() ? "" : challenge_proof("seat", challenge, token));
    w.write_string(challenge.empty() ? "" : token_key);
    w.finalize_header();
    return w.bytes();
}

struct Host {
    CoopNetworkManager net;
    Game game;
    GameModeManager modes;

    explicit Host(const std::string& password = "") {
        net.set_lan_broadcast_enabled(false);
        net.configure_lobby_options("Camp", password);
        REQUIRE(net.start_host(0, "Host"));
    }
    ~Host() { net.stop(); }
    Endpoint address() const { return {"127.0.0.1", net.local_port()}; }
    void run(int ticks, float dt = 0.035f) {
        for (int i = 0; i < ticks; ++i) {
            net.tick(game, dt);
            modes.tick(net, dt, &game);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    int guests() const {
        int n = 0;
        for (std::size_t i = 1; i < kMaxPlayers; ++i) n += net.session().network_players()[i].connected ? 1 : 0;
        return n;
    }
};

// A joiner made of plain packets
struct Joiner {
    UdpTransport socket;
    std::string challenge, token, refused;
    PsyNet::TokenKey key = PsyNet::new_token_key();
    std::vector<std::uint8_t> welcome;
    int slot = 0;
    std::size_t received = 0;

    Joiner() { REQUIRE(socket.bind(0)); }
    void read(Host& host) {
        for (int i = 0; i < 10; ++i) {
            host.run(1, 0.005f);
            ReceivedDatagram d;
            while (socket.poll_receive(d)) {
                received += d.payload.size();
                PacketReader r(d.payload.data(), d.payload.size());
                const PacketType type = r.read_header().type;
                if (type == PacketType::HandshakeReject) refused = r.read_string();
                if (type == PacketType::HandshakeChallenge) {
                    (void)r.read_u32();
                    challenge = r.read_string();
                    REQUIRE(challenge.size() == 32);
                }
                if (type == PacketType::HandshakeWelcome) {
                    slot = r.read_u8();
                    welcome = d.payload;
                    // The answer is 48 bytes in hex, or empty for someone who has a token already
                    if (d.payload.size() > 96) {
                        const std::string got = PsyNet::read_token(key, std::string(d.payload.end() - 96, d.payload.end()));
                        if (!got.empty()) token = got;
                    }
                }
            }
        }
    }
    void join(Host& host, const std::string& name, const std::string& password = "", const std::string& old_token = "") {
        challenge.clear();
        refused.clear();
        slot = 0;
        token = old_token;
        const std::uint32_t number = socket.local_port();
        socket.send_to(host.address(), hello(name, number));
        read(host);
        REQUIRE(!challenge.empty() && slot == 0);
        socket.send_to(host.address(), hello(name, number, challenge, password, old_token, key.open));
        read(host);
    }
};

void test_challenge() {
    Host host("secret");
    Joiner a, b;
    // Asking gets a small answer and no place, however often
    const auto ask = hello("Lili", a.socket.local_port());
    for (int i = 0; i < 20; ++i) a.socket.send_to(host.address(), ask);
    a.read(host);
    REQUIRE(host.guests() == 0 && a.slot == 0 && !a.challenge.empty() && a.received <= 20 * ask.size());

    // Someone else can't use what they saw, with their own request or a copy of this one
    const auto right = hello("Lili", a.socket.local_port(), a.challenge, "secret");
    b.socket.send_to(host.address(), right);
    b.read(host);
    REQUIRE(host.guests() == 0 && b.slot == 0 && b.refused.empty() && b.challenge != a.challenge);

    // The password itself, as it was once sent, is no answer
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::HandshakeHello, 0, 0});
    w.write_string("Lili");
    w.write_string("CAMA");
    w.write_u16(0);
    w.write_string(hash_lobby_password("secret"));
    w.write_u32(a.socket.local_port());
    w.write_u8(0);
    w.write_u16(kProtocolVersion);
    w.write_string(a.challenge);
    w.write_string("");
    w.finalize_header();
    a.socket.send_to(host.address(), w.bytes());
    a.read(host);
    REQUIRE(host.guests() == 0 && a.refused.find("Incorrect") == 0);

    a.socket.send_to(host.address(), right);
    a.read(host);
    REQUIRE(host.guests() == 1 && a.slot == 1);

    // The same request sent again doesn't bring them back after they left
    REQUIRE(host.net.kick_player("Lili", "", host.game));
    a.slot = 0;
    a.socket.send_to(host.address(), right);
    a.read(host);
    REQUIRE(host.guests() == 0 && a.slot == 0);

    // A challenge doesn't last
    b.join(host, "Dogen", "wrong");
    host.run(70, 1.0f);
    b.refused.clear();
    b.socket.send_to(host.address(), hello("Dogen", b.socket.local_port(), b.challenge, "secret"));
    b.read(host);
    REQUIRE(b.slot == 0 && b.refused.empty());
    b.join(host, "Dogen", "secret");
    REQUIRE(b.slot > 0);
}

void test_wrong_passwords() {
#ifdef __linux__   // one computer with many addresses, which others don't have by default
    Host host("secret");
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(host.net.local_port());
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int limited = 0;
    std::map<int, in_port_t> ports;   // each address asks again from the port it had
    const auto guess = [&](int address) {
        const int s = ::socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
        sockaddr_in from{};
        from.sin_family = AF_INET;
        from.sin_addr.s_addr = htonl(0x7F000100u + static_cast<unsigned>(address));
        from.sin_port = ports[address];
        socklen_t size = sizeof from;
        REQUIRE(::bind(s, reinterpret_cast<sockaddr*>(&from), sizeof from) == 0 &&
                ::getsockname(s, reinterpret_cast<sockaddr*>(&from), &size) == 0);
        ports[address] = from.sin_port;
        std::string challenge;
        for (int round = 0; round < 2; ++round) {
            const auto bytes = hello("Guesser", 7, challenge, "wrong");
            (void)!::sendto(s, bytes.data(), bytes.size(), 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            host.net.tick(host.game, 0.001f);
            std::uint8_t buffer[2048];
            const auto got = ::recv(s, buffer, sizeof buffer, 0);
            if (got <= 0) continue;
            PacketReader r(buffer, static_cast<std::size_t>(got));
            const PacketType type = r.read_header().type;
            if (type == PacketType::HandshakeChallenge) {
                (void)r.read_u32();
                challenge = r.read_string();
            } else if (type == PacketType::HandshakeReject) {
                limited += r.read_string().find("Too many") == 0 ? 1 : 0;
            }
        }
        ::close(s);
    };
    for (int i = 0; i < 70; ++i) guess(1 + i);
    for (int i = 0; i < 20; ++i) guess(1 + i);
    REQUIRE(limited >= 20 && host.guests() == 0);   // those who had a wrong one don't get another

    // A friend with the right password still gets in while it goes on
    CoopNetworkManager friend_net;
    Game friend_game;
    friend_net.configure_lobby_options("", "secret");
    REQUIRE(friend_net.start_client("127.0.0.1", host.net.local_port(), "Lili"));
    for (int i = 0; i < 200 && !friend_net.is_connected(); ++i) {
        guess(100 + i % 100);
        host.net.tick(host.game, 0.035f);
        friend_net.tick(friend_game, 0.035f);
    }
    REQUIRE(friend_net.is_connected());
    friend_net.stop();

    // Two people behind one router: one's typo doesn't keep the other out
    Joiner careless, careful;
    host.run(1, 1.0f);
    careless.join(host, "Dogen", "sercet");
    REQUIRE(careless.slot == 0 && careless.refused.find("Incorrect") == 0);
    careful.join(host, "Milka", "secret");
    REQUIRE(careful.slot > 0);
    careless.join(host, "Dogen", "sercet");
    REQUIRE(careless.refused.find("Too many") == 0);
#endif
}

void test_coming_back() {
    Host host;
    CoopNetworkManager guest;
    Game guest_game;
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            host.run(1);
            guest.tick(guest_game, 0.035f);
        }
    };
    const auto connect = [&](const std::string& name) {
        REQUIRE(guest.start_client("127.0.0.1", host.net.local_port(), name));
        for (int i = 0; i < 100 && !guest.is_connected() && guest.role() != NetworkRole::Disconnected; ++i) run(1);
        return guest.is_connected();
    };
    const auto wins = [&](std::uint8_t i) {
        const auto v = host.net.session().player_sync_table(i).get("wins");
        return v && std::holds_alternative<std::int64_t>(*v) ? std::get<std::int64_t>(*v) : 0;
    };
    REQUIRE(connect("Raz"));
    run(5);
    REQUIRE(guest.local_global_index() == 1);
    host.net.session().player_sync_table(1).set("wins", std::int64_t{3});
    host.net.set_lobby_locked(true, nullptr);
    run(5);

    // The connection drops for long enough that the host gives up on it
    for (int i = 0; i < 12; ++i) host.run(1, 1.0f);
    REQUIRE(host.guests() == 0);
    for (int i = 0; i < 12; ++i) guest.tick(guest_game, 1.0f);
    for (int i = 0; i < 200 && !guest.is_connected(); ++i) run(1);
    run(5);
    REQUIRE(guest.is_connected() && host.guests() == 1 && guest.local_global_index() == 1 && wins(1) == 3);

    // Under a new name, too
    guest.stop();
    host.run(10);
    REQUIRE(host.guests() == 0 && connect("Lili"));
    run(5);
    REQUIRE(wins(1) == 3 && host.net.session().network_players()[1].display_name == "Lili");

    // Someone new stays out while it's locked
    Joiner stranger;
    stranger.join(host, "Raz");
    REQUIRE(stranger.slot == 0 && stranger.refused.find("locked") != std::string::npos);
    stranger.join(host, "Raz", "", std::string(32, 'a'));
    REQUIRE(stranger.slot == 0);

    // Not after a kick
    REQUIRE(host.net.kick_player("Lili", "", host.game));
    run(10);
    REQUIRE(!connect("Lili") && host.guests() == 0);
    guest.stop();

    // Nor much later
    host.net.set_lobby_locked(false, nullptr);
    REQUIRE(connect("Dogen"));
    run(5);
    guest.stop();
    host.run(10);
    host.net.set_lobby_locked(true, nullptr);
    host.run(310, 1.0f);
    REQUIRE(!connect("Dogen"));
    guest.stop();
}

// Someone who only listens to a join can't take the place later
void test_token_stays_secret() {
    Host host;
    Joiner player, listener;
    player.join(host, "Lili");
    REQUIRE(player.slot == 1 && player.token.size() == 32);
    const std::string seen(player.welcome.begin(), player.welcome.end());
    REQUIRE(seen.find(player.token) == std::string::npos);
    const std::string reply = seen.substr(seen.size() - 96);
    REQUIRE(PsyNet::read_token(listener.key, reply).empty());
    host.net.set_lobby_locked(true, nullptr);
    for (const std::string& guess : {reply, reply.substr(0, 32), player.key.open}) {
        listener.join(host, "Lili", "", guess);
        REQUIRE(listener.slot == 0 && host.guests() == 1);
    }

    // Bad keys get a place without a token, and don't match each other
    host.net.set_lobby_locked(false, nullptr);
    std::string answer;
    for (const std::string& bad : {std::string(), std::string("zz"), std::string(64, 'g'), std::string(5000, 'a')}) {
        REQUIRE(PsyNet::make_token(bad, answer).empty() && answer.empty());
    }
}

// What a player does while the connection is gone reaches the others once they're back
void test_changes_made_while_away() {
    Host host;
    CoopNetworkManager guest;
    Game guest_game;
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            host.run(1);
            guest.tick(guest_game, 0.035f);
        }
    };
    const auto change = [](const std::string& key, const std::string& value) {
        return WorldEvent{WorldEventKind::SavedVar, "CA", key, value, true};
    };
    REQUIRE(guest.start_client("127.0.0.1", host.net.local_port(), "Raz"));
    for (int i = 0; i < 100 && !guest.is_connected(); ++i) run(1);
    run(10);
    REQUIRE(guest.publish_world_event(change("bDoor", "1")));
    run(5);
    REQUIRE(host.net.world_event_count() == 1);

    // Cut off: some changes come before the game notices, some after
    for (int i = 0; i < 12; ++i) host.run(1, 1.0f);
    REQUIRE(host.guests() == 0);
    for (int i = 0; i < 4; ++i) guest.tick(guest_game, 1.0f);
    REQUIRE(guest.is_connected() && guest.publish_world_event(change("bDoor", "0")));
    // The host's port is closed to this guest until it joins again, so that one is lost
    host.run(2);
    REQUIRE(host.net.world_event_count() == 1);
    for (int i = 0; i < 5; ++i) guest.tick(guest_game, 1.0f);
    REQUIRE(guest.is_reconnecting_to_host() && !guest.is_connected());
    REQUIRE(guest.publish_world_event(change("bBridge", "1")));
    guest_game.applied.clear();
    host.game.applied.clear();
    for (int i = 0; i < 200 && !guest.is_connected(); ++i) run(1);
    run(20);
    REQUIRE(guest.is_connected() && host.net.world_event_count() == 2 && guest.world_event_count() == 2);
    const auto last = [](const Game& game, const std::string& key) {
        std::string value;
        for (const auto& ev : game.applied) if (ev.key == key) value = ev.value;
        return value;
    };
    REQUIRE(last(host.game, "bDoor") == "0" && last(host.game, "bBridge") == "1");
    REQUIRE(last(guest_game, "bDoor").empty());   // the host's older value didn't undo it
    guest.stop();
}

// A new connection takes the place its old one still holds, also in a full room
void test_old_connection() {
    Host host;
    std::vector<Joiner> all(15);
    for (std::size_t i = 0; i < all.size(); ++i) {
        all[i].join(host, "Player" + std::to_string(i));
        REQUIRE(all[i].slot == static_cast<int>(i) + 1);
        host.net.session().player_sync_table(static_cast<std::uint8_t>(i + 1)).set("wins", static_cast<std::int64_t>(i));
    }
    host.run(2);
    Joiner extra, back;
    extra.join(host, "Extra");
    REQUIRE(extra.slot == 0 && extra.refused.find("full") != std::string::npos);
    back.join(host, "Player4", "", all[4].token);
    REQUIRE(back.slot == 5 && back.token == all[4].token && host.guests() == 15);
    REQUIRE(host.net.session().network_players()[5].display_name == "Player4");
    const auto wins = host.net.session().player_sync_table(5).get("wins");
    REQUIRE(wins && std::get<std::int64_t>(*wins) == 4);
}

} // namespace

// Nobody's chat can look like our own "[multiplayer]" lines, also when the next name is taken
void test_our_own_name() {
    Host host;
    Joiner a, b, c;
    a.join(host, "multiplayer (2)");
    b.join(host, "multiplayer");
    c.join(host, "multiplayer");
    const auto& players = host.net.session().network_players();
    REQUIRE(a.slot > 0 && b.slot > 0 && c.slot > 0);
    REQUIRE(players[a.slot].display_name == "multiplayer (2)" && players[b.slot].display_name == "multiplayer (2) (2)" &&
            players[c.slot].display_name == "multiplayer (2) (3)");
}

// A guest's computer is busy for longer than the host waits, for example while it loads a level
void test_told_when_dropped() {
    Host host;
    CoopNetworkManager guest;
    Game guest_game;
    REQUIRE(guest.start_client("127.0.0.1", host.net.local_port(), "Lili"));
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            host.run(1);
            guest.tick(guest_game, 0.035f);
        }
    };
    for (int i = 0; i < 200 && !guest.is_connected(); ++i) run(1);
    run(30);
    REQUIRE(guest.is_connected() && host.guests() == 1);
    host.run(10, 1.0f);
    REQUIRE(host.guests() == 0 && guest.is_connected());
    WorldEvent door{WorldEventKind::SavedVar, "CA", "bDoorOpen", "1", true};
    REQUIRE(guest.publish_world_event(door));   // the host doesn't take it, so it goes out again later
    run(57);   // two seconds
    REQUIRE(guest.is_connected() && host.guests() == 1 && guest.local_global_index() == 1);
    for (int i = 0; i < 200 && host.net.world_event_count() == 0; ++i) run(1);
    REQUIRE(host.net.world_event_count() == 1);
    guest.stop();
    host.run(10);

    // The host answers once a second, and only someone who had a place
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::KeepAlive, 1, 0});
    w.write_u8(0);
    w.write_u32(0);
    w.finalize_header();
    const auto answers = [&](Joiner& who) {
        int n = 0;
        ReceivedDatagram d;
        while (who.socket.poll_receive(d)) {}
        for (int i = 0; i < 40; ++i) {   // 1.4 seconds
            who.socket.send_to(host.address(), w.bytes());
            host.run(1);
            while (who.socket.poll_receive(d)) n += d.payload[3] == static_cast<std::uint8_t>(PacketType::Dropped) ? 1 : 0;
        }
        return n;
    };
    Joiner stranger, dropped, kicked;
    REQUIRE(answers(stranger) == 0);
    dropped.join(host, "Dogen");
    REQUIRE(dropped.slot == 1);
    host.run(10, 1.0f);
    REQUIRE(host.guests() == 0 && answers(dropped) == 2 && answers(stranger) == 0);
    kicked.join(host, "Milka");
    REQUIRE(host.net.kick_player("Milka", "", host.game) && answers(kicked) == 0);
    host.run(200, 1.0f);
    REQUIRE(answers(dropped) == 0);
}

int main() {
    test_our_own_name();
    test_told_when_dropped();
    test_challenge();
    test_wrong_passwords();
    test_coming_back();
    test_token_stays_secret();
    test_changes_made_while_away();
    test_old_connection();
    std::printf("joining: OK\n");
}
