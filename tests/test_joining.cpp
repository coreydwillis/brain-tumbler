// Who gets a place in a game: joiners have to answer the host's challenge, one person's wrong
// passwords don't keep others out, and players who drop out get back in.
#include "adapter/engine_adapter.h"
#include "direct_link.h"
#include "mods/gamemode_manager.h"
#include "net/network_manager.h"
#include "net/psynet.h"
#include "net/security_utils.h"
#include "net/serializer.h"

#include <hydrogen.h>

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
    std::vector<std::string> hud, logs;
    void show_hud_message(const std::string& text) override { hud.push_back(text); }
    void write_hud_log(const std::string& text) override { logs.push_back(text); }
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

std::vector<std::uint8_t> hello(const std::string& name, std::uint32_t number, const std::string& challenge = "", const std::string& host_key = "",
                                const std::string& password = "", const std::string& token = "", const std::string& token_key = "",
                                const PlayerProof& who = {}) {
    const std::string asked = challenge + "|" + host_key;
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::HandshakeHello, 0, 0});
    w.write_string(name);
    w.write_string("CAMA");
    w.write_u16(0);
    w.write_string(challenge.empty() ? "" : challenge_proof("password", asked, hash_lobby_password(password)));
    w.write_u32(number);
    w.write_u8(0);
    w.write_u16(kProtocolVersion);
    w.write_string(challenge.empty() ? std::string(32, '0') : challenge);
    w.write_string(challenge.empty() ? "" : challenge_proof("seat", asked, token));
    w.write_string(challenge.empty() ? "" : token_key);
    w.write_string(who.key);
    w.write_string(who.signature);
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

// A joiner made of hand-made packets
struct Joiner {
    DirectLink link;
    std::string challenge, token, refused, room, room_proof;
    PsyNet::TokenKey key = PsyNet::new_token_key();
    std::vector<std::uint8_t> welcome;
    int slot = 0;
    std::size_t received = 0;

    std::uint32_t number() const { return link.socket.local_port(); }
    std::string host_key() const { return link.link.fingerprint(); }
    void send(Host& host, const std::vector<std::uint8_t>& bytes) {
        REQUIRE(link.open(host.address(), [&] { host.run(1, 0.005f); }));
        link.send(bytes);
    }
    void read(Host& host) {
        for (int i = 0; i < 10; ++i) {
            host.run(1, 0.005f);
            ReceivedDatagram d;
            while (link.poll(d)) {
                received += d.payload.size();
                PacketReader r(d.payload.data(), d.payload.size());
                const PacketType type = r.read_header().type;
                if (type == PacketType::HandshakeReject) refused = r.read_string();
                if (type == PacketType::HandshakeChallenge) {
                    (void)r.read_u32();
                    challenge = r.read_string();
                    REQUIRE(challenge.size() == 32);
                    room = r.read_string();
                    room_proof = r.read_string();
                    REQUIRE(r.ok() && check_room(room, room_proof, host_key()));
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
        send(host, hello(name, number()));
        read(host);
        REQUIRE(!challenge.empty() && slot == 0);
        send(host, hello(name, number(), challenge, host_key(), password, old_token, key.open));
        read(host);
    }
};

void test_challenge() {
    Host host("secret");
    Joiner a, b;
    // Asking gets a challenge and no place, however often
    const auto ask = hello("Lili", a.number());
    for (int i = 0; i < 20; ++i) a.send(host, ask);
    a.read(host);
    REQUIRE(host.guests() == 0 && a.slot == 0 && !a.challenge.empty());

    // Someone else can't use what they saw, with their own request or a copy of this one
    const auto right = hello("Lili", a.number(), a.challenge, a.host_key(), "secret");
    b.send(host, right);
    b.read(host);
    REQUIRE(host.guests() == 0 && b.slot == 0 && b.refused.empty() && b.challenge != a.challenge);

    // The password itself, as it was once sent, is no answer
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::HandshakeHello, 0, 0});
    w.write_string("Lili");
    w.write_string("CAMA");
    w.write_u16(0);
    w.write_string(hash_lobby_password("secret"));
    w.write_u32(a.number());
    w.write_u8(0);
    w.write_u16(kProtocolVersion);
    w.write_string(a.challenge);
    w.write_string("");
    w.finalize_header();
    a.send(host, w.bytes());
    a.read(host);
    REQUIRE(host.guests() == 0 && a.refused.find("Incorrect") == 0);

    a.send(host, right);
    a.read(host);
    REQUIRE(host.guests() == 1 && a.slot == 1);

    // The same request sent again doesn't bring them back after they left
    REQUIRE(host.net.kick_player("Lili", "", host.game));
    a.slot = 0;
    a.send(host, right);
    a.read(host);
    REQUIRE(host.guests() == 0 && a.slot == 0);

    // A challenge doesn't last
    b.join(host, "Dogen", "wrong");
    host.run(70, 1.0f);
    b.refused.clear();
    b.send(host, hello("Dogen", b.number(), b.challenge, b.host_key(), "secret"));
    b.read(host);
    REQUIRE(b.slot == 0 && b.refused.empty());
    b.join(host, "Dogen", "secret");
    REQUIRE(b.slot > 0);
}

// The host keeps an ID only when the joiner proved it, for this host and this challenge
void test_player_id() {
    Host host;
    Joiner lili, bobby, copy;
    const std::string secret = new_player_secret();
    lili.send(host, hello("Lili", lili.number()));
    lili.read(host);
    const PlayerProof who = prove_player(secret, lili.room, lili.host_key(), lili.challenge);
    lili.send(host, hello("Lili", lili.number(), lili.challenge, lili.host_key(), "", "", lili.key.open, who));
    lili.read(host);
    REQUIRE(lili.slot == 1 && host.net.player_id(1) == who.key.substr(0, kPlayerIdSize));

    // Someone who saw it can't use it
    copy.send(host, hello("Copy", copy.number()));
    copy.read(host);
    copy.send(host, hello("Copy", copy.number(), copy.challenge, copy.host_key(), "", "", copy.key.open, who));
    copy.read(host);
    REQUIRE(copy.slot == 0 && !copy.refused.empty() && host.guests() == 1);
    // Each link gets only so many checks
    copy.refused.clear();
    for (int i = 0; i < 30; ++i) copy.send(host, hello("Copy", copy.number(), copy.challenge, copy.host_key(), "", "", copy.key.open, who));
    copy.read(host);
    copy.refused.clear();
    copy.send(host, hello("Copy", copy.number(), copy.challenge, copy.host_key(), "", "", copy.key.open, who));
    copy.read(host);
    REQUIRE(copy.refused.empty() && copy.slot == 0);

    // Without one they can still play
    bobby.join(host, "Bobby");
    REQUIRE(bobby.slot == 2 && host.net.player_id(2).empty());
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
        // The link's own socket has this computer's usual address, so its packets go out again through the other one
        UdpTransport front;
        DirectLink guesser;
        REQUIRE(front.bind(0));
        const auto pump = [&] {
            ReceivedDatagram d;
            while (front.poll_receive(d)) (void)!::sendto(s, d.payload.data(), d.payload.size(), 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
            host.net.tick(host.game, 0.001f);
            std::uint8_t buffer[2048];
            for (auto got = ::recv(s, buffer, sizeof buffer, 0); got > 0; got = ::recv(s, buffer, sizeof buffer, 0)) {
                front.send_to({"127.0.0.1", guesser.socket.local_port()}, {buffer, buffer + got});
            }
        };
        REQUIRE(guesser.open({"127.0.0.1", front.local_port()}, pump));
        std::string challenge;
        for (int round = 0; round < 2; ++round) {
            guesser.send(hello("Guesser", 7, challenge, guesser.link.fingerprint(), "wrong"));
            pump();
            ReceivedDatagram d;
            if (!guesser.poll(d)) continue;
            PacketReader r(d.payload.data(), d.payload.size());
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

// Everything between two games on a LAN, as someone else on it sees it
struct Between {
    UdpTransport to_guest, to_host;
    Endpoint guest, host;
    std::string seen;
    bool copy = false;       // passes on every packet twice
    int packets = 0;

    explicit Between(const Endpoint& h) : host(h) { REQUIRE(to_guest.bind(0) && to_host.bind(0)); }
    void pump() {
        ReceivedDatagram d;
        const auto pass = [&](UdpTransport& out, const Endpoint& to) {
            seen.append(d.payload.begin(), d.payload.end());
            ++packets;
            for (int n = 0; n < (copy ? 2 : 1); ++n) out.send_to(to, d.payload);
        };
        while (to_guest.poll_receive(d)) {
            guest = d.from;
            pass(to_host, host);
        }
        while (to_host.poll_receive(d)) pass(to_guest, guest);
    }
};

void test_encrypted() {
    Host host("secret");
    Between wire(host.address());
    wire.copy = true;
    CoopNetworkManager guest;
    Game guest_game;
    guest.configure_lobby_options("", "secret");
    guest.set_host_pin(host.net.host_code());
    REQUIRE(guest.start_client("127.0.0.1", wire.to_guest.local_port(), "Milkavanilla"));
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            host.run(1);
            wire.pump();
            guest.tick(guest_game, 0.035f);
            wire.pump();
        }
    };
    for (int i = 0; i < 200 && !guest.is_connected(); ++i) run(1);
    REQUIRE(guest.is_connected() && guest.host_verified() && guest.host_code() == host.net.host_code() && host.net.host_code().size() == 19);
    host.net.send_hud_status("Routine rule update");
    run(20);
    const auto has = [](const std::vector<std::string>& lines, const std::string& text) {
        for (const auto& line : lines) if (line.find(text) != std::string::npos) return true;
        return false;
    };
    REQUIRE(has(guest_game.logs, "Routine rule update") && !has(guest_game.hud, "Routine rule update"));
    guest_game.set_show_all_messages(true);
    host.net.send_hud_status("Expanded rule update");
    run(20);
    REQUIRE(has(guest_game.hud, "Expanded rule update"));
    guest.send_chat("meet at the lodge");
    host.net.send_chat("bring arrowheads");
    run(20);
    REQUIRE(host.net.chat_log().size() == 1 + 1 && guest.chat_log().size() == 1 + 1);   // once each, though all came twice
    for (const char* text : {"Milkavanilla", "Camp", "CAMA", "gamemode", "meet at the lodge", "bring arrowheads"}) {
        REQUIRE(wire.seen.find(text) == std::string::npos);
    }

    // The player's address changes, as when Wi-Fi reconnects. Nobody has to join again.
    const auto join = host.net.join_id(1);
    wire.to_host.close();
    REQUIRE(wire.to_host.bind(0));
    run(20);
    guest.send_chat("still here");
    run(10);
    REQUIRE(host.net.join_id(1) == join && host.net.chat_log().back().text == "still here");
    host.net.send_chat("good");
    run(10);
    REQUIRE(guest.chat_log().back().text == "good");
    guest.stop();
}

// Someone in between who shows each side a key of their own
void test_someone_in_between() {
    const auto attack = [](const std::string& password, bool invited) {
        Host host(password);
        UdpTransport front;
        PsyNet to_guest;
        DirectLink to_host;
        REQUIRE(front.bind(0) && to_guest.start_direct(front, {}, true));
        CoopNetworkManager guest;
        Game guest_game;
        guest.configure_lobby_options("", password);
        if (invited) guest.set_host_pin(host.net.host_code());
        REQUIRE(to_host.open(host.address(), [&] { host.run(1, 0.005f); }));
        REQUIRE(guest.start_client("127.0.0.1", front.local_port(), "Lili"));
        Endpoint victim;
        for (int i = 0; i < 150 && guest.role() != NetworkRole::Disconnected && !guest.is_connected(); ++i) {
            guest.tick(guest_game, 0.035f);
            host.run(1);
            ReceivedDatagram d;
            while (front.poll_receive(d)) to_guest.input(d.payload, d.from);
            to_guest.tick();
            while (to_guest.poll(d)) {
                victim = d.from;
                to_host.send(d.payload);
            }
            while (to_host.poll(d)) to_guest.send(victim, d.payload);
        }
        // Both see the attacker's code in place of the host's
        REQUIRE(guest.is_connected() ? guest.host_code() != host.net.host_code() : host.guests() == 0);
        const bool in = guest.is_connected();
        const std::string why = guest.last_disconnect_reason();
        guest.stop();
        return in ? std::string("in") : why;
    };
    REQUIRE(attack("", false) == "in");   // only the codes on the two screens show it
    REQUIRE(attack("", true).find("match the invite") != std::string::npos);
    REQUIRE(attack("secret", false).find("Incorrect") == 0);
}

// Before the link is open, the host keeps nothing and sends no more than it got
void test_direct_link_requests() {
    Host host;
    UdpTransport socket, other;
    REQUIRE(socket.bind(0) && other.bind(0));
    std::size_t got = 0, sent = 0;
    std::vector<std::uint8_t> answer;
    const auto packet = [](char type, char id, const std::vector<std::uint8_t>& data) {
        std::vector<std::uint8_t> p{'P', 'S', 'Y', '2', static_cast<std::uint8_t>(type), 0};
        p.insert(p.end(), 16, static_cast<std::uint8_t>(id));
        p.insert(p.end(), data.begin(), data.end());
        return p;
    };
    const auto say = [&](UdpTransport& from, const std::vector<std::uint8_t>& bytes) {
        answer.clear();
        sent += bytes.size();
        from.send_to(host.address(), bytes);
        for (int i = 0; i < 5; ++i) {
            host.run(1, 0.001f);
            ReceivedDatagram d;
            while (from.poll_receive(d)) {
                got += d.payload.size();
                answer = d.payload;
            }
        }
        return answer.size() > 4 ? static_cast<char>(answer[4]) : ' ';
    };
    REQUIRE(say(socket, packet('Q', 1, {})) == ' ');   // too short to be answered
    REQUIRE(say(socket, packet('Q', 1, std::vector<std::uint8_t>(48))) == 'K' && answer.size() == 70);
    const std::vector<std::uint8_t> cookie(answer.end() - 16, answer.end());
    std::vector<std::uint8_t> reply = cookie;
    reply.resize(64, 7);
    REQUIRE(say(other, packet('R', 1, reply)) == 'K');    // the cookie is for one address
    REQUIRE(say(socket, packet('R', 2, reply)) == 'K');   // and one link
    REQUIRE(say(socket, packet('R', 1, reply)) == ' ');   // right, but there's no key exchange in it
    for (char type : {'K', 'D', 'P', 'X'}) REQUIRE(say(socket, packet(type, 1, std::vector<std::uint8_t>(80))) == ' ');
    REQUIRE(got <= sent && host.guests() == 0);

    // Once a link is open, only the whole request gets the answer again
    REQUIRE(say(socket, packet('Q', 3, std::vector<std::uint8_t>(48))) == 'K');
    std::vector<std::uint8_t> whole(answer.end() - 16, answer.end());
    std::uint8_t exchange[hydro_kx_N_PACKET1BYTES];
    hydro_kx_session_keypair keys;
    REQUIRE(hydro_kx_n_1(&keys, exchange, nullptr, answer.data() + 22) == 0);
    whole.insert(whole.end(), exchange, exchange + sizeof exchange);
    REQUIRE(say(socket, packet('R', 3, whole)) == 'D');
    REQUIRE(say(socket, packet('R', 3, {})) == ' ' && say(socket, packet('R', 3, std::vector<std::uint8_t>(63))) == ' ');
    REQUIRE(say(socket, packet('R', 3, whole)) == 'D');
    REQUIRE(got <= sent && host.guests() == 0);

    // People who start and never finish don't keep a friend out
    std::vector<DirectLink> idle(36);
    for (auto& link : idle) REQUIRE(link.open(host.address(), [&] { host.run(1, 0.001f); }));
    Joiner late;
    late.join(host, "Lili");
    REQUIRE(late.slot == 1);
}

// Versions up to 2.1.5 ask without encryption. They're told to update and get nothing else.
void test_older_version() {
    Host host;
    UdpTransport old;
    REQUIRE(old.bind(0));
    const auto ask = [&](std::uint16_t version) {
        PacketWriter w;
        w.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::HandshakeHello, 0, 0});
        w.write_string("Lili");
        w.write_string("CAMA");
        w.write_u16(0);
        w.write_string("");
        w.write_u32(77);
        w.write_u8(kNetFeatureChannel);
        if (version > 1) w.write_u16(version);
        w.finalize_header();
        old.send_to(host.address(), w.bytes());
        std::string text;
        for (int i = 0; i < 20; ++i) {
            host.run(1);
            ReceivedDatagram d;
            while (old.poll_receive(d)) {
                PacketReader r(d.payload.data(), d.payload.size());
                REQUIRE(r.read_header().type == PacketType::HandshakeReject);
                text = r.read_string();
                REQUIRE(r.read_u32() == 77);
            }
        }
        REQUIRE(host.guests() == 0);
        return text;
    };
    REQUIRE(ask(1).find("needs a newer version") != std::string::npos);
    REQUIRE(ask(kProtocolVersion - 1).find("needs a newer version") != std::string::npos);
    REQUIRE(ask(kProtocolVersion).empty());   // nothing on this version joins without encryption
}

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
        while (who.link.poll(d)) {}
        for (int i = 0; i < 40; ++i) {   // 1.4 seconds
            who.send(host, w.bytes());
            host.run(1);
            while (who.link.poll(d)) n += d.payload[3] == static_cast<std::uint8_t>(PacketType::Dropped) ? 1 : 0;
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

} // namespace

int main() {
    test_encrypted();
    test_someone_in_between();
    test_direct_link_requests();
    test_older_version();
    test_our_own_name();
    test_told_when_dropped();
    test_challenge();
    test_player_id();
    test_wrong_passwords();
    test_coming_back();
    test_token_stays_secret();
    test_changes_made_while_away();
    test_old_connection();
    std::printf("joining: OK\n");
}
