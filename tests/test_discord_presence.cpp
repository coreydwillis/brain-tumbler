// Discord Rich Presence and invites: JSON, framing, invite secret, and a live fake Discord on POSIX.
#include "ui/ingame_overlay_controller.h"
#include "mods/gamemode_manager.h"
#include "net/discord_presence.h"
#include "net/invite_password.h"
#include "adapter/engine_adapter.h"
#include "net/network_manager.h"
#include "net/relay_server.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

using namespace psycoop;

namespace {

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

void test_pure_helpers() {
    assert(discord_json_escape("a\"b\\c\n\x01" "d") == "a\\\"b\\\\cd");
    // Never splits a UTF-8 character when cutting
    const std::string umlaut = "\xC3\xBC\xC3\xBC";  // two u-umlauts, 4 bytes
    assert(discord_json_escape(umlaut, 3) == "\xC3\xBC");

    assert(is_valid_discord_app_id("123456789012345678"));
    assert(!is_valid_discord_app_id(""));
    assert(!is_valid_discord_app_id("12345"));
    assert(!is_valid_discord_app_id("12345678901234567x"));

    assert(build_discord_join_secret("psynet.example.com", 27779, "CAMP-482") == "braintumbler://psynet.example.com:27779/CAMP-482");
    assert(build_discord_join_secret("203.0.113.9", 27779, "Lodge_7") == "braintumbler://203.0.113.9:27779/Lodge_7");
    assert(build_discord_join_secret("", 27779, "CAMP-482").empty());
    assert(build_discord_join_secret("bad host", 27779, "CAMP-482").empty());
    assert(build_discord_join_secret("evil.example/x", 27779, "CAMP-482").empty());
    assert(build_discord_join_secret("psynet.example.com", 27779, "1234").empty());       // all digits is a port, not a room
    assert(build_discord_join_secret("psynet.example.com", 27779, "C").empty());
    assert(build_discord_join_secret("psynet.example.com", 27779, "CAMP 482").empty());
    assert(build_discord_join_secret("psynet.example.com", 0, "CAMP-482").empty());
    assert(build_discord_join_secret("-bad.example.com", 27779, "CAMP-482").empty());
    // A valid but long host name would make an invite Discord cuts off: publish none
    const std::string long_host = std::string(60, 'a') + "." + std::string(60, 'b') + ".example.com";
    assert(build_discord_join_secret(long_host, 27779, "CAMP-482").empty());
    const std::string ok_host = std::string(60, 'a') + ".example.com";
    assert(build_discord_join_secret(ok_host, 27779, "CAMP-482").size() <= 128);

    const std::string party = build_discord_party_id();
    assert(party.size() == 36 && party.rfind("psy-", 0) == 0);
    assert(party != build_discord_party_id());   // random each session, never derived from the room

    assert(build_discord_handshake_json("123456789012345678") == "{\"v\":1,\"client_id\":\"123456789012345678\"}");
}

void test_activity_json() {
    DiscordPresenceState st;
    st.in_session = true;
    st.is_host = true;
    st.details = "Hide & Seek";
    st.state = "Whispering Rock Summer Camp";
    st.party_id = "psy-abc";
    st.party_size = 3;
    st.party_max = 16;
    st.party_public = true;
    st.join_secret = "braintumbler://psynet.example.com:27779/CAMP-482";
    st.start_unix = 1766246400;
    const std::string j = build_discord_set_activity_json(st, 4242, "7");
    assert(contains(j, "\"cmd\":\"SET_ACTIVITY\""));
    assert(contains(j, "\"pid\":4242"));
    assert(contains(j, "\"details\":\"Hide & Seek\""));
    assert(contains(j, "\"party\":{\"id\":\"psy-abc\",\"size\":[3,16],\"privacy\":1}"));
    assert(contains(j, "\"secrets\":{\"join\":\"braintumbler://psynet.example.com:27779/CAMP-482\"}"));
    assert(contains(j, "\"timestamps\":{\"start\":1766246400}"));
    assert(contains(j, "\"nonce\":\"7\""));

    // No party: no secret either, even if one was set by mistake
    DiscordPresenceState solo;
    solo.details = "Playing solo";
    solo.join_secret = "braintumbler://x.example.com:1/AB";
    const std::string s = build_discord_set_activity_json(solo, 1, "1");
    assert(!contains(s, "\"party\""));
    assert(!contains(s, "\"secrets\""));
    assert(contains(s, "\"state\":\"In the menus\""));

    // Clamps a bogus party size
    st.party_size = 99;
    assert(contains(build_discord_set_activity_json(st, 1, "1"), "\"size\":[16,16]"));

    assert(build_discord_clear_activity_json(9, "bye") == "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":9},\"nonce\":\"bye\"}");
}

void test_join_event() {
    assert(build_discord_subscribe_join_json("join") == "{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\",\"nonce\":\"join\"}");
    const auto event = [](const std::string& secret) {
        return "{\"cmd\":\"DISPATCH\",\"data\":{\"secret\":\"" + secret + "\"},\"evt\": \"ACTIVITY_JOIN\",\"nonce\":null}";
    };
    const std::string invite = "braintumbler://psynet.example.com:27779/CAMP-482#ABCDEFGHJKMNPQRS";
    assert(discord_join_invite_from_event(event(invite)) == invite);
    assert(discord_join_invite_from_event(event("braintumbler:\\/\\/a.example.com:1\\/AB")) == "braintumbler://a.example.com:1/AB");
    assert(discord_join_invite_from_event(event("https://evil.example.com")).empty());
    assert(discord_join_invite_from_event(event("braintumbler://" + std::string(200, 'a'))).empty());
    assert(discord_join_invite_from_event(event("braintumbler://a\\u0000b")).empty());
    assert(discord_join_invite_from_event("{\"cmd\":\"DISPATCH\",\"evt\":\"READY\",\"data\":{\"secret\":\"" + invite + "\"}}").empty());
    assert(discord_join_invite_from_event("{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\"}").empty());
    for (const char* bad : {"", "{", "{\"cmd\"", "{\"cmd\":\"DISPATCH\",\"evt\":\"ACTIVITY_JOIN\",\"secret\":\"braintumbler://a"}) {
        assert(discord_join_invite_from_event(bad).empty());
    }
}

// What Discord's app really answered to these, on 21 December 2026
void test_invite_window() {
    assert(build_discord_open_invite_json(9, "4") ==
           "{\"cmd\":\"OPEN_OVERLAY_ACTIVITY_INVITE\",\"args\":{\"type\":1,\"pid\":9},\"nonce\":\"4\"}");
    const auto hidden = discord_invite_result_from_reply(
        "{\"cmd\":\"OPEN_OVERLAY_ACTIVITY_INVITE\",\"data\":{\"code\":5006,\"message\":\"No eligible activity for application.\"},\"evt\":\"ERROR\"}");
    assert(hidden && *hidden == DiscordInviteResult::Hidden);
    const auto failed = discord_invite_result_from_reply("{\"cmd\":\"OPEN_OVERLAY_ACTIVITY_INVITE\",\"data\":{\"code\":4000},\"evt\":\"ERROR\"}");
    assert(failed && *failed == DiscordInviteResult::Failed);
    const auto opened = discord_invite_result_from_reply("{\"cmd\":\"OPEN_OVERLAY_ACTIVITY_INVITE\",\"data\":null,\"evt\":null}");
    assert(opened && *opened == DiscordInviteResult::Opened);
    assert(!discord_invite_result_from_reply("{\"cmd\":\"SET_ACTIVITY\",\"evt\":\"ERROR\"}"));

    for (const std::string pw : {"a", "ab", "abc", "Whispering Rock! 99", "p#w.d/@:|", "\xC3\xA9t\xC3\xA9"}) {
        const std::string text = encode_invite_password(pw);
        assert(text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos);
        const auto back = decode_invite_password(text);
        assert(back && *back == pw);
    }
    for (const std::string bad : {"", "!", "A", "AAAA", "YR"}) assert(!decode_invite_password(bad)); // control bytes, stray bits
    assert(!decode_invite_password(encode_invite_password(std::string(65, 'x'))));

    DiscordPresence off; // never connected: it fails straight away
    assert(off.link() == DiscordLink::Off);
    off.open_invite_window();
    const auto r = off.take_invite_result();
    assert(r && *r == DiscordInviteResult::Failed && !off.take_invite_result());
}

void test_framing() {
    const auto f = encode_discord_frame(DiscordOpcode::Frame, "{\"a\":1}");
    assert(f.size() == 8 + 7);
    assert(f[0] == 1 && f[1] == 0 && f[4] == 7 && f[5] == 0);

    std::vector<std::uint8_t> buf(f.begin(), f.begin() + 10);
    DiscordOpcode op{};
    std::string json;
    bool bad = false;
    assert(!decode_discord_frame(buf, op, json, bad) && !bad);   // partial
    buf.insert(buf.end(), f.begin() + 10, f.end());
    const auto g = encode_discord_frame(DiscordOpcode::Ping, "{}");
    buf.insert(buf.end(), g.begin(), g.end());
    assert(decode_discord_frame(buf, op, json, bad));
    assert(op == DiscordOpcode::Frame && json == "{\"a\":1}");
    assert(decode_discord_frame(buf, op, json, bad));
    assert(op == DiscordOpcode::Ping && json == "{}");
    assert(buf.empty());

    std::vector<std::uint8_t> huge = {1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0x7F};
    assert(!decode_discord_frame(huge, op, json, bad) && bad);
    std::vector<std::uint8_t> wrong_op = {9, 0, 0, 0, 0, 0, 0, 0};
    assert(!decode_discord_frame(wrong_op, op, json, bad) && bad);
}

void test_mode_labels() {
    assert(discord_mode_label(static_cast<std::uint8_t>(GameMode::Coop)) == "Co-op Campaign");
    assert(discord_mode_label(static_cast<std::uint8_t>(GameMode::FloorIsLava)) == "Floor Is Lava");
    assert(discord_mode_label(200) == "Co-op Campaign");
}

namespace {
class QuietAdapter final : public EngineAdapter {
public:
    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return "CASA"; }
    PlayerState read_local_player_state() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return true; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    void warp_to_level(const std::string&) override {}
    void show_hud_message(const std::string& m) override { shown = m; }
    void write_hud_log(const std::string& m) override { logged = m; }
    std::string logged;
    std::string shown;
    bool execute_game_lua(const std::string&) override { return true; }
};
}  // namespace

void test_compute_state() {
    DiscordPresenceSettings ds;
    ds.app_id = "";  // stays off: compute_state still works, and no thread starts
    ds.relay_host = "127.0.0.1";
    ds.relay_port = 27779;
    ds.public_listing = true;
    DiscordPresence dp;
    dp.configure(ds);
    assert(!dp.enabled());
    assert(!dp.due(5.0f));

    CoopNetworkManager idle;
    GameModeManager gm;
    const auto solo = dp.compute_state(idle, gm, "CASA");
    assert(!solo.in_session && solo.details == "Playing solo" && solo.join_secret.empty() && solo.party_id.empty());

    // A LAN / direct-IP host: presence only, even with relay settings left in the config
    CoopNetworkManager lan_host;
    assert(lan_host.start_host(0, "LanRaz"));
    const auto lan = dp.compute_state(lan_host, gm, "CASA");
    assert(lan.in_session && lan.join_secret.empty());
    assert(lan.party_id.size() == 36 && lan.party_size == 1 && !lan.party_public);

    RelayServer relay;
    assert(relay.start(0));
    ds.relay_port = relay.local_port();
    const std::string want_secret = "braintumbler://127.0.0.1:" + std::to_string(relay.local_port()) + "/CAMP-482";
    QuietAdapter ad;
    CoopNetworkManager host;
    host.set_lan_broadcast_enabled(false);
    host.configure_relay("127.0.0.1", relay.local_port(), "CAMP-482");
    assert(host.relay_enabled());
    assert(host.start_host(0, "HostRaz"));
    DiscordPresence online;
    online.configure(ds);
    // Not registered yet: no invite, the room might belong to someone else
    const auto early = online.compute_state(host, gm, "CASA");
    assert(early.join_secret.empty() && !early.party_public);
    assert(host.online_invite().empty());
    for (int i = 0; i < 400 && !host.relay_registered(); ++i) {
        relay.poll_once();
        host.tick(ad, 0.02f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(host.relay_registered());

    // A second host asking for the same code gets TAKEN and never shares an invite to it
    CoopNetworkManager squatter;
    squatter.set_lan_broadcast_enabled(false);
    squatter.configure_relay("127.0.0.1", relay.local_port(), "CAMP-482");
    assert(squatter.start_host(0, "OtherRaz"));
    for (int i = 0; i < 150; ++i) {
        relay.poll_once();
        host.tick(ad, 0.02f);
        squatter.tick(ad, 0.02f);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(!squatter.relay_registered() && squatter.online_invite().empty());

    // A server that never answers is named once, after three tries. One that answers isn't.
    UdpTransport silent;
    assert(silent.bind(0));
    const std::string silent_server = "PsyNet at 127.0.0.1:" + std::to_string(silent.local_port()) + " isn't answering";
    CoopNetworkManager alone;
    alone.set_lan_broadcast_enabled(false);
    alone.configure_relay("127.0.0.1", silent.local_port(), "CAMP-484");
    assert(alone.start_host(0, "AloneRaz"));
    int told = 0, warned = 0;
    for (int i = 0; i < 1500; ++i) {
        relay.poll_once();
        ad.shown.clear();
        host.tick(ad, 0.02f);
        assert(ad.shown.find("isn't answering") == std::string::npos);
        ad.shown.clear();
        ad.logged.clear();
        alone.tick(ad, 0.02f);
        assert(ad.shown.find(silent_server) == std::string::npos);
        if (ad.logged.find(silent_server) != std::string::npos) ++told;
        if (ad.shown.find("PsyNet isn't answering") != std::string::npos) ++warned;
        if (i < 500) assert(told == 0);
    }
    assert(told == 1 && warned == 1);
    alone.stop();
    DiscordPresence other;
    other.configure(ds);
    assert(other.compute_state(squatter, gm, "CASA").join_secret.empty());
    squatter.stop();

    const auto hs = online.compute_state(host, gm, "CASA");
    assert(hs.in_session && hs.is_host);
    // It carries the host's fingerprint, as /invite does, so the friend's game can check the host
    assert(host.host_fingerprint().size() == 16);
    assert(hs.join_secret == want_secret + "#" + host.host_fingerprint());
    assert(host.online_invite() == "CAMP-482@127.0.0.1:" + std::to_string(relay.local_port()) + "#" + host.host_fingerprint());
    assert(hs.party_id.size() == 36 && hs.party_size == 1 && hs.party_max == static_cast<int>(kMaxPlayers));
    assert(hs.party_public);
    assert(hs.start_unix > 0);
    // The party id stays the same for the whole session
    assert(online.compute_state(host, gm, "CASB").party_id == hs.party_id);

    // Someone who joins the room is in the same Discord party as the host
    {
        CoopNetworkManager friend_net;
        assert(friend_net.start_client_via_relay("127.0.0.1", relay.local_port(), "CAMP-482", "Lili"));
        for (int i = 0; i < 1000 && !friend_net.is_connected(); ++i) {
            relay.poll_once();
            host.tick(ad, 0.02f);
            friend_net.tick(ad, 0.02f);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(friend_net.is_connected());
        DiscordPresence theirs;
        theirs.configure(ds);
        const auto joined = theirs.compute_state(friend_net, gm, "CASA");
        assert(joined.party_id == hs.party_id && joined.join_secret == hs.join_secret);
        friend_net.stop();
        for (int i = 0; i < 100; ++i) {
            relay.poll_once();
            host.tick(ad, 0.02f);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }

    // The password goes in only when the host chose that. Then only invited people can join, and
    // /invite still doesn't show it.
    {
        host.set_invite_password("Whispering Rock! 99", false);
        assert(online.compute_state(host, gm, "CASA").join_secret == hs.join_secret && host.online_invite_with_password() == host.online_invite());
        host.set_invites_include_password(true);
        const auto with = online.compute_state(host, gm, "CASA");
        const std::string tail = "." + encode_invite_password("Whispering Rock! 99");
        assert(with.join_secret == hs.join_secret + tail && !with.party_public);
        assert(host.online_invite_with_password() == host.online_invite() + tail && !contains(host.online_invite(), "."  + tail.substr(1)));
        // Copying puts the password on the clipboard only. What's shown also goes to the log.
        InGameOverlayController overlay;
        std::string copied;
        for (const bool works : {true, false}) {
            overlay.set_clipboard_writer([&](const std::string& text) { copied = text; return works; });
            ad.shown.clear();
            overlay.copy_invite(host, ad);
            assert(copied == host.online_invite() + tail);
            assert(!ad.shown.empty() && !contains(ad.shown, tail) && !contains(ad.shown, "Whispering"));
            assert(contains(ad.shown, host.online_invite()) == !works);
        }
        // One too long for Discord is left out, so friends type it
        host.set_invite_password(std::string(64, 'x'), true);
        const auto cut = online.compute_state(host, gm, "CASA");
        assert(cut.join_secret == hs.join_secret && cut.party_public);
        host.set_invite_password("", true);
        assert(online.compute_state(host, gm, "CASA").join_secret == hs.join_secret);
    }
    assert(hs.details == "Co-op Campaign - Waiting for players");

    // Private rooms still get Invite to Join, but not the public Join button on profiles
    ds.public_listing = false;
    DiscordPresence priv;
    priv.configure(ds);
    assert(!priv.compute_state(host, gm, "CASA").party_public);

    // Invites off: the player count stays, but nobody can join and the party is private
    ds.invites = false;
    ds.public_listing = true;
    DiscordPresence quiet;
    quiet.configure(ds);
    const auto q = quiet.compute_state(host, gm, "CASA");
    assert(q.join_secret.empty() && !q.party_id.empty() && q.party_size == 1 && !q.party_public);
    const std::string qj = build_discord_set_activity_json(q, 1, "2");
    assert(contains(qj, "\"privacy\":0") && !contains(qj, "\"secrets\""));
    host.stop();
    lan_host.stop();

    // A dedicated server isn't a player: it fills no spot in the party.
    ds.invites = true;
    CoopNetworkManager server;
    server.configure_relay("127.0.0.1", 27779, "CAMP-483");
    server.set_dedicated_server(true);
    assert(server.start_host(0, "Server"));
    DiscordPresence hosted;
    hosted.configure(ds);
    assert(hosted.compute_state(server, gm, "CASA").party_max == static_cast<int>(kMaxPlayers) - 1);
    server.stop();
}

#ifdef _WIN32
// A fake Discord desktop app on its named pipe: it takes the handshake and answers with a Join. Skipped
// when the real one is running, so the test never touches the player's Discord.
void test_live_pipe() {
    for (const auto& path : discord_ipc_candidate_paths()) {
        if (WaitNamedPipeA(path.c_str(), 1) || GetLastError() != ERROR_FILE_NOT_FOUND) {
            std::cout << "test_discord_presence: Discord is running, so the live pipe check was skipped\n";
            return;
        }
    }
    const std::string path = discord_ipc_candidate_paths().front();
    HANDLE pipe = CreateNamedPipeA(path.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                   PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 4096, 4096, 0, nullptr);
    assert(pipe != INVALID_HANDLE_VALUE);
    bool subscribed = false;
    std::string activity;
    std::atomic<bool> done{false};
    std::thread fake([&] {
        struct Finish {
            std::atomic<bool>& flag;
            ~Finish() { flag = true; }
        } finish{done};
        if (!ConnectNamedPipe(pipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) return;
        const auto send_json = [&](const std::string& json) {
            const auto f = encode_discord_frame(DiscordOpcode::Frame, json);
            DWORD wrote = 0;
            WriteFile(pipe, f.data(), static_cast<DWORD>(f.size()), &wrote, nullptr);
        };
        std::vector<std::uint8_t> buf;
        std::uint8_t tmp[2048];
        DWORD got = 0;
        while (activity.empty() && ReadFile(pipe, tmp, sizeof(tmp), &got, nullptr) && got > 0) {
            buf.insert(buf.end(), tmp, tmp + got);
            DiscordOpcode op{};
            std::string json;
            bool bad = false;
            while (decode_discord_frame(buf, op, json, bad)) {
                if (op == DiscordOpcode::Handshake) send_json("{\"cmd\":\"DISPATCH\",\"evt\":\"READY\",\"data\":{\"v\":1}}");
                if (contains(json, "\"SUBSCRIBE\"")) {
                    subscribed = true;
                    send_json("{\"cmd\":\"DISPATCH\",\"data\":{\"secret\":\"braintumbler://psynet.example.com:27779/CAMP-1\"},\"evt\":\"ACTIVITY_JOIN\"}");
                }
                if (contains(json, "SET_ACTIVITY")) activity = json;
            }
        }
    });
    DiscordPresenceSettings ds;
    ds.app_id = "123456789012345678";
    DiscordPresence dp;
    dp.configure(ds);
    DiscordPresenceState st;
    st.details = "Floor Is Lava";
    dp.submit(st);
    std::optional<std::string> joined;
    for (int i = 0; i < 100 && !joined; ++i) {
        joined = dp.take_join_invite();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    // Don't wait forever for a connection or message that never comes
    for (int i = 0; i < 100 && !done; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    while (!done) {
        CancelSynchronousIo(fake.native_handle());
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    fake.join();
    dp.shutdown();
    CloseHandle(pipe);
    assert(subscribed && joined && *joined == "braintumbler://psynet.example.com:27779/CAMP-1");
    assert(contains(activity, "\"details\":\"Floor Is Lava\""));
}
#else
// A fake Discord desktop app on a Unix socket in a private XDG_RUNTIME_DIR.
void test_live_ipc() {
    char tmpl[] = "/tmp/psydiscordXXXXXX";
    const char* dir = mkdtemp(tmpl);
    assert(dir);
    setenv("XDG_RUNTIME_DIR", dir, 1);
    unsetenv("TMPDIR");
    const std::string path = std::string(dir) + "/discord-ipc-0";

    const int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    assert(srv >= 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    assert(bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    assert(listen(srv, 2) == 0);

    std::string handshake, activity;
    std::thread fake([&] {
        const int c = accept(srv, nullptr, nullptr);
        assert(c >= 0);
        std::vector<std::uint8_t> buf;
        auto read_frame = [&](DiscordOpcode& op, std::string& json) {
            for (;;) {
                bool bad = false;
                if (decode_discord_frame(buf, op, json, bad)) return true;
                if (bad) return false;
                std::uint8_t tmp[2048];
                const ssize_t n = recv(c, tmp, sizeof(tmp), 0);
                if (n <= 0) return false;
                buf.insert(buf.end(), tmp, tmp + n);
            }
        };
        DiscordOpcode op{};
        assert(read_frame(op, handshake) && op == DiscordOpcode::Handshake);
        const auto ready = encode_discord_frame(DiscordOpcode::Frame,
            "{\"cmd\":\"DISPATCH\",\"evt\":\"READY\",\"data\":{\"v\":1}}");
        assert(send(c, ready.data(), ready.size(), 0) == static_cast<ssize_t>(ready.size()));
        const auto ping = encode_discord_frame(DiscordOpcode::Ping, "{\"p\":1}");
        assert(send(c, ping.data(), ping.size(), 0) == static_cast<ssize_t>(ping.size()));
        std::string json;
        while (read_frame(op, json)) {
            if (op == DiscordOpcode::Frame && contains(json, "\"SUBSCRIBE\"")) {
                const auto join = encode_discord_frame(DiscordOpcode::Frame,
                    "{\"cmd\":\"DISPATCH\",\"data\":{\"secret\":\"braintumbler://psynet.example.com:27779/CAMP-1\"},\"evt\":\"ACTIVITY_JOIN\"}");
                assert(send(c, join.data(), join.size(), 0) == static_cast<ssize_t>(join.size()));
            }
            if (op == DiscordOpcode::Frame && contains(json, "SET_ACTIVITY")) {
                activity = json;
            }
            if (op == DiscordOpcode::Frame && contains(json, "OPEN_OVERLAY_ACTIVITY_INVITE")) {
                assert(!activity.empty()); // Discord has the room before it's asked to invite to it
                const auto reply = encode_discord_frame(DiscordOpcode::Frame,
                    "{\"cmd\":\"OPEN_OVERLAY_ACTIVITY_INVITE\",\"data\":{\"code\":5006},\"evt\":\"ERROR\"}");
                assert(send(c, reply.data(), reply.size(), 0) == static_cast<ssize_t>(reply.size()));
                break;
            }
        }
        close(c);
    });

    DiscordPresenceSettings ds;
    ds.app_id = "123456789012345678";
    DiscordPresence dp;
    dp.configure(ds);
    assert(dp.enabled());
    DiscordPresenceState st;
    st.in_session = true;
    st.details = "Floor Is Lava";
    st.state = "Basic Braining";
    st.party_id = build_discord_party_id();
    st.party_size = 2;
    st.party_max = 16;
    st.join_secret = "braintumbler://psynet.example.com:27779/LAVA-1";
    dp.submit(st);
    std::optional<std::string> joined;
    for (int i = 0; i < 100 && !joined; ++i) {
        joined = dp.take_join_invite();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    assert(joined && *joined == "braintumbler://psynet.example.com:27779/CAMP-1" && !dp.take_join_invite());
    assert(dp.link() == DiscordLink::Connected);
    dp.open_invite_window();
    std::optional<DiscordInviteResult> answer;
    for (int i = 0; i < 200 && !answer; ++i) {
        answer = dp.take_invite_result();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    assert(answer && *answer == DiscordInviteResult::Hidden);

    fake.join();
    dp.shutdown();
    close(srv);
    unlink(path.c_str());
    rmdir(dir);

    assert(contains(handshake, "\"client_id\":\"123456789012345678\""));
    assert(contains(activity, "\"details\":\"Floor Is Lava\""));
    assert(contains(activity, "\"join\":\"braintumbler://psynet.example.com:27779/LAVA-1\""));
    assert(contains(activity, "\"size\":[2,16]"));
}
#endif

} // namespace

int main() {
    test_pure_helpers();
    test_activity_json();
    test_join_event();
    test_invite_window();
    test_framing();
    test_mode_labels();
    test_compute_state();
#ifdef _WIN32
    test_live_pipe();
#else
    test_live_ipc();
#endif
    std::cout << "test_discord_presence: all checks passed\n";
    return 0;
}
