// Bundled, reliable delivery: ordering under loss, datagram counts, a real session over a bad
// connection, and versions that don't support it.
#include "adapter/engine_adapter.h"
#include "direct_link.h"
#include "net/network_manager.h"
#include "net/peer_channel.h"
#include "net/serializer.h"

#include <chrono>
#include <cstdio>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace psycoop;
#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

using Bytes = PeerChannel::Bytes;

Bytes message(PacketType type, std::uint8_t sender, std::uint32_t n, std::size_t size = 40) {
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, kPacketFormat, type, sender, 0});
    w.write_u32(n);
    while (w.bytes().size() < size) w.write_u8(0);
    w.finalize_header();
    return w.bytes();
}

std::uint32_t number(const Bytes& m) { return m[7] | (m[8] << 8) | (m[9] << 16) | (std::uint32_t(m[10]) << 24); }

void test_order_under_loss() {
    std::mt19937 rng(7);
    PeerChannel a, b;
    a.reset(99);
    b.reset(99);
    constexpr std::uint32_t kCount = 2000;
    for (std::uint32_t i = 0; i < kCount; ++i) a.queue(message(PacketType::WorldEvent, 0, i));
    std::uint32_t next = 0;
    std::vector<Bytes> late;
    double now = 0.0;
    for (int tick = 0; tick < 20000 && (next < kCount || a.unacknowledged()); ++tick, now += 1.0 / 30.0) {
        auto carry = [&](PeerChannel& from, PeerChannel& to, bool counting) {
            for (int n = 0; n < 4; ++n) {
                Bytes d = from.build(now, 0, 0.05);
                if (d.empty()) break;
                REQUIRE(d.size() <= PeerChannel::kMaxBundleBytes);
                if (rng() % 100 < 30) continue;                         // lost
                const int copies = rng() % 10 == 0 ? 2 : 1;             // or delivered twice
                for (int c = 0; c < copies; ++c) {
                    for (auto& m : to.receive(d.data() + 7, d.size() - 7)) {
                        if (counting) REQUIRE(number(m) == next++);
                    }
                }
                if (counting && rng() % 10 == 0) late.push_back(d);     // or again, much later
            }
        };
        carry(a, b, true);
        carry(b, a, false);
        if (late.size() > 20) {
            for (auto& d : late) {
                for (auto& m : b.receive(d.data() + 7, d.size() - 7)) REQUIRE(number(m) == next++);
            }
            late.clear();
        }
    }
    REQUIRE(next == kCount && a.unacknowledged() == 0);
}

// A peer can't confirm messages that were never sent to it
void test_false_ack() {
    PeerChannel c;
    c.reset(5);
    c.queue(message(PacketType::WorldEvent, 0, 1));
    c.queue(message(PacketType::WorldEvent, 0, 2));
    REQUIRE(!c.build(0.0, 0, 0.05).empty());
    const auto ack = [&](std::uint32_t upto) {
        Bytes d{5, 0, 0, 0, 2};
        for (int i = 0; i < 4; ++i) d.push_back(static_cast<std::uint8_t>(upto >> (8 * i)));
        d.resize(d.size() + 16);
        c.receive(d.data(), d.size());
        return c.unacknowledged();
    };
    REQUIRE(ack(3) == 2 && ack(0xFFFFFFFFu) == 2);
    REQUIRE(ack(1) == 1 && ack(2) == 0);
}

void test_bundles() {
    // Everyone else's position in a full lobby goes to one player in two datagrams, not fifteen.
    PeerChannel c;
    c.reset(5);
    for (std::uint8_t i = 0; i < 15; ++i) c.queue(message(PacketType::PlayerSnapshot, i, 1, 98));
    for (std::uint8_t i = 0; i < 15; ++i) c.queue(message(PacketType::PlayerSnapshot, i, 2, 98));  // newer
    int datagrams = 0, got = 0;
    PeerChannel d;
    d.reset(5);
    for (Bytes b = c.build(0, 0, 0); !b.empty(); b = c.build(0, 0, 0)) {
        ++datagrams;
        for (auto& m : d.receive(b.data() + 7, b.size() - 7)) {
            REQUIRE(number(m) == 2);
            ++got;
        }
    }
    REQUIRE(datagrams == 2 && got == 15);

    // Leftovers from another connection, junk and nested bundles are all ignored
    c.queue(message(PacketType::ChatMessage, 0, 3));
    Bytes b = c.build(0, 0, 0);
    PeerChannel other;
    other.reset(6);
    REQUIRE(other.receive(b.data() + 7, b.size() - 7).empty());
    for (std::size_t cut = 0; cut < b.size() - 7; ++cut) {
        PeerChannel fresh;
        fresh.reset(5);
        REQUIRE(fresh.receive(b.data() + 7, cut).empty());
    }
    c.queue(b);
    b = c.build(1, 0, 0);
    for (auto& m : d.receive(b.data() + 7, b.size() - 7)) REQUIRE(m[3] != static_cast<std::uint8_t>(PacketType::Bundle));

    // A peer that never acknowledges can't use endless memory
    PeerChannel stuck;
    stuck.reset(1);
    for (std::size_t i = 0; i <= PeerChannel::kMaxQueued; ++i) stuck.queue(message(PacketType::ChatMessage, 0, 0));
    REQUIRE(stuck.overflowed() && stuck.unacknowledged() == PeerChannel::kMaxQueued);
}

class Adapter final : public EngineAdapter {
public:
    std::string level = "CASA";
    std::vector<WorldEvent> applied;
    PlayerState state{};
    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return level; }
    PlayerState read_local_player_state() const override { return state; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    bool execute_game_lua(const std::string&) override { return true; }
    void apply_remote_world_event(const WorldEvent& ev) override { applied.push_back(ev); }
};

// Sits between a client and the host and loses packets.
struct BadConnection {
    UdpTransport to_client, to_host;
    Endpoint client, host;
    std::mt19937 rng{11};
    unsigned loss_pct = 0;
    int dropped = 0;

    void pump() {
        ReceivedDatagram d;
        while (to_client.poll_receive(d)) {
            client = d.from;
            if (rng() % 100 < loss_pct) ++dropped;
            else to_host.send_to(host, d.payload);
        }
        while (to_host.poll_receive(d)) {
            if (rng() % 100 < loss_pct) ++dropped;
            else to_client.send_to(client, d.payload);
        }
    }
};

void test_session_over_bad_connection() {
    CoopNetworkManager host, client;
    Adapter host_ad, client_ad;
    BadConnection wire;
    REQUIRE(host.start_host(0, "Raz"));
    REQUIRE(wire.to_client.bind(0) && wire.to_host.bind(0));
    wire.host = Endpoint{"127.0.0.1", host.local_port()};
    wire.loss_pct = 30;
    REQUIRE(client.start_client("127.0.0.1", wire.to_client.local_port(), "raz"));
    auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            host.tick(host_ad, 0.035f);
            wire.pump();
            client.tick(client_ad, 0.035f);
            wire.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    for (int i = 0; i < 300 && !client.is_connected(); ++i) run(1);
    REQUIRE(client.is_connected());
    run(60);
    // A second Raz gets a name of their own
    REQUIRE(host.session().network_players()[1].display_name == "raz (2)");
    REQUIRE(client.session().network_players()[1].display_name == "raz (2)");

    constexpr int kEvents = 60;
    for (int i = 0; i < kEvents; ++i) {
        host.publish_world_event(WorldEvent{WorldEventKind::SavedVar, "CA", "hostVar" + std::to_string(i), "1", true});
        host.session().global_sync_table().set("key" + std::to_string(i), static_cast<std::int64_t>(i));
        run(1);
    }
    for (int i = 0; i < 5; ++i) client.send_chat("line " + std::to_string(i));
    // With 30% loss the resends take a varying number of frames, and a busy
    // CI runner needs more of them, so wait until the last of everything lands.
    auto last_landed = [&] {
        if (!client.session().global_sync_table().get("key" + std::to_string(kEvents - 1))) return false;
        if (host.chat_log().empty() || host.chat_log().back().text != "line 4") return false;
        for (const auto& ev : client_ad.applied)
            if (ev.key == "hostVar" + std::to_string(kEvents - 1)) return true;
        return false;
    };
    run(200);
    for (int i = 0; i < 3000 && !last_landed(); ++i) run(1);
    run(50);
    REQUIRE(wire.dropped > 50);
    int seen = 0;
    for (const auto& ev : client_ad.applied) {
        if (ev.key.rfind("hostVar", 0) == 0) {
            REQUIRE(ev.key == "hostVar" + std::to_string(seen));   // all of them, once, in order
            if (++seen == kEvents) break;
        }
    }
    REQUIRE(seen == kEvents);
    for (int i = 0; i < kEvents; ++i) {
        const auto v = client.session().global_sync_table().get("key" + std::to_string(i));
        REQUIRE(v && std::get<std::int64_t>(*v) == i);
    }
    int lines = 0;
    for (const auto& entry : host.chat_log()) {
        if (entry.text == "line " + std::to_string(lines)) ++lines;
    }
    REQUIRE(lines == 5);
    client_ad.level = "CAGP";
    run(100);
    REQUIRE(host.session().network_players()[1].level_code == "CAGP");

    // A client whose messages are never acknowledged reconnects instead of losing them quietly
    wire.loss_pct = 0;
    for (std::size_t i = 0; i <= PeerChannel::kMaxQueued; ++i) {
        client.send_chat("full");
    }
    client.tick(client_ad, 0.035f);
    REQUIRE(!client.is_connected());
    for (int i = 0; i < 300 && !client.is_connected(); ++i) run(1);
    REQUIRE(client.is_connected());
    run(40);
    REQUIRE(client.is_connected() && host.session().network_players()[1].connected);
    client.stop();
    host.stop();
}

// A client that doesn't bundle packets gets plain ones back.
void test_unbundled_client() {
    CoopNetworkManager host;
    Adapter host_ad;
    REQUIRE(host.start_host(0, "Host"));
    DirectLink old;
    REQUIRE(old.open(Endpoint{"127.0.0.1", host.local_port()}, [&] { host.tick(host_ad, 0.001f); }));
    std::string challenge;
    const auto say_hello = [&](const std::string& name) {
        PacketWriter hello;
        hello.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::HandshakeHello, 0, 0});
        hello.write_string(name);
        hello.write_string("CASA");
        hello.write_u16(0);
        hello.write_string("");
        hello.write_u32(1234);
        hello.write_u8(0);
        hello.write_u16(kProtocolVersion);
        hello.write_string(challenge.empty() ? std::string(32, '0') : challenge);
        hello.write_string("");
        hello.finalize_header();
        old.send(hello.bytes());
    };
    say_hello("Old");
    int welcome = 0, bundles = 0, sync = 0;
    for (int i = 0; i < 40; ++i) {
        host.tick(host_ad, 0.035f);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        ReceivedDatagram d;
        while (old.poll(d)) {
            const auto type = static_cast<PacketType>(d.payload[3]);
            welcome += type == PacketType::HandshakeWelcome;
            sync += type == PacketType::SyncTableDelta;
            bundles += type == PacketType::Bundle;
            if (type != PacketType::HandshakeChallenge) continue;
            PacketReader r(d.payload.data(), d.payload.size());
            (void)r.read_header();
            REQUIRE(r.read_u32() == 1234);
            challenge = r.read_string();
            say_hello("Old");
        }
    }
    REQUIRE(welcome == 1 && sync > 5 && bundles == 0);

    // A joiner whose Welcome was lost asks again; it can't use that to change its name.
    say_hello("Renamed");
    for (int i = 0; i < 10; ++i) {
        host.tick(host_ad, 0.035f);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE(host.session().network_players()[1].display_name == "Old");
    host.stop();
}

// Players on different versions are told who has to update, on whichever side notices.
void test_versions() {
    CoopNetworkManager host;
    Adapter host_ad;
    host.configure_lobby_options("Camp", "secret");
    REQUIRE(host.start_host(0, "Host"));
    DirectLink joiner;
    REQUIRE(joiner.open(Endpoint{"127.0.0.1", host.local_port()}, [&] { host.tick(host_ad, 0.001f); }));
    // What the host answers to a Hello with that version, where 1 sends none, as up to 2.0
    std::string challenge;
    const auto answer = [&](std::uint16_t version) {
        PacketWriter hello;
        hello.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::HandshakeHello, 0, 0});
        hello.write_string("Lili");
        hello.write_string("CAMA");
        hello.write_u16(0);
        hello.write_string("");
        hello.write_u32(77);
        hello.write_u8(kNetFeatureChannel);
        if (version > 1) hello.write_u16(version);
        if (version > 1) {
            hello.write_string(challenge.empty() ? std::string(32, '0') : challenge);
            hello.write_string("");
        }
        hello.finalize_header();
        joiner.send(hello.bytes());
        std::string text;
        for (int i = 0; i < 40 && text.empty(); ++i) {
            host.tick(host_ad, 0.035f);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ReceivedDatagram d;
            while (joiner.poll(d)) {
                PacketReader r(d.payload.data(), d.payload.size());
                const PacketType type = r.read_header().type;
                if (type == PacketType::HandshakeReject) text = r.read_string();
                if (type == PacketType::HandshakeChallenge && r.read_u32() == 77) challenge = r.read_string();
            }
        }
        REQUIRE(!host.session().network_players()[1].connected);
        return text;
    };
    REQUIRE(answer(1).find("needs a newer version") != std::string::npos);
    REQUIRE(answer(kProtocolVersion + 1).find("older version") != std::string::npos);
    REQUIRE(answer(kProtocolVersion).empty() && !challenge.empty());
    REQUIRE(answer(kProtocolVersion).find("Password required") != std::string::npos);
    host.stop();

    // Online, a host on 2.0 or earlier lets everyone in without a version. The client leaves by itself.
    UdpTransport old_host;
    PsyNet old_link;
    REQUIRE(old_host.bind(0) && old_link.start_direct(old_host, {}, true));
    CoopNetworkManager client;
    Adapter client_ad;
    REQUIRE(client.start_client("127.0.0.1", old_host.local_port(), "Raz"));
    bool left = false;
    for (int i = 0; i < 200 && !left; ++i) {
        client.tick(client_ad, 0.035f);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        ReceivedDatagram d;
        while (old_host.poll_receive(d)) old_link.input(d.payload, d.from);
        while (old_link.poll(d)) {
            PacketReader r(d.payload.data(), d.payload.size());
            const PacketHeader hdr = r.read_header();
            if (hdr.type == PacketType::PeerDisconnect) left = hdr.sender_global_index == 3 && r.read_u8() == 3;
            if (hdr.type != PacketType::HandshakeHello) continue;
            PacketWriter w;
            w.write_header(PacketHeader{0x5043, kPacketFormat, PacketType::HandshakeWelcome, 0, 0});
            w.write_u8(3);
            w.write_saved(SavedProgression{});
            w.write_u8(0);
            w.write_u32(0);
            w.write_u8(kNetFeatureChannel);
            w.finalize_header();
            old_link.send(d.from, w.bytes());
        }
    }
    REQUIRE(left && !client.is_connected() && client.role() == NetworkRole::Disconnected);
    REQUIRE(client.last_disconnect_reason().find("older version") != std::string::npos);
}

} // namespace

int main() {
    test_order_under_loss();
    test_false_ack();
    test_bundles();
    test_session_over_bad_connection();
    test_unbundled_client();
    test_versions();
    std::cout << "peer channel: OK\n";
}
