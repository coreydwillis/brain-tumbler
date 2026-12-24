#include "net/discord_presence.h"
#include "net/invite_password.h"

#include "mods/gamemode_manager.h"
#include "mods/world_registry.h"
#include "net/network_manager.h"
#include "net/security_utils.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <random>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace psycoop {

namespace {

constexpr std::uint32_t kMaxFrameBytes = 64 * 1024;
constexpr std::size_t kMaxDiscordSecretBytes = 128;
constexpr auto kMinActivityGap = std::chrono::seconds(5);   // Discord allows 5 updates per 20 s
constexpr auto kReconnectGap = std::chrono::seconds(35);    // Discord allows 2 connects per minute
constexpr auto kInviteTimeout = std::chrono::seconds(12); // an activity can wait for the rate limit first

long current_pid() {
#ifdef _WIN32
    return static_cast<long>(GetCurrentProcessId());
#else
    return static_cast<long>(getpid());
#endif
}

bool valid_hostname(const std::string& h) {
    if (h.empty() || h.size() > 253) return false;
    bool all_digits = true;
    std::size_t label_len = 0;
    char prev = '.';
    for (char c : h) {
        const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (!(c >= '0' && c <= '9')) all_digits = false;
        if (c == '.') {
            if (label_len == 0 || prev == '-') return false;
            label_len = 0;
        } else if (c == '-') {
            if (label_len == 0) return false;
            ++label_len;
        } else if (alnum) {
            ++label_len;
        } else {
            return false;
        }
        if (label_len > 63) return false;
        prev = c;
    }
    if (label_len == 0 || prev == '-') return false;
    return !all_digits;
}

bool valid_room_code(const std::string& r) {
    if (r.size() < 2 || r.size() > 32) return false;
    bool all_digits = true;
    for (char c : r) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '-' || c == '_';
        if (!ok) return false;
        if (!(c >= '0' && c <= '9')) all_digits = false;
    }
    return !all_digits;
}

// ---- Platform socket -----------------------------------------------------------------------

class IpcSocket {
public:
    ~IpcSocket() { close(); }

    bool open() {
        close();
        for (const auto& path : discord_ipc_candidate_paths()) {
#ifdef _WIN32
            HANDLE h = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                pipe_ = h;
                return true;
            }
#else
            if (path.size() >= sizeof(sockaddr_un{}.sun_path)) continue;
            if (access(path.c_str(), F_OK) != 0) continue;
            const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
            if (fd < 0) continue;
            fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
            int one = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
            sockaddr_un addr{};
            addr.sun_family = AF_UNIX;
            std::memcpy(addr.sun_path, path.c_str(), path.size());
            if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
                fd_ = fd;
                return true;
            }
            ::close(fd);
#endif
        }
        return false;
    }

    bool is_open() const {
#ifdef _WIN32
        return pipe_ != INVALID_HANDLE_VALUE;
#else
        return fd_ >= 0;
#endif
    }

    void close() {
#ifdef _WIN32
        if (pipe_ != INVALID_HANDLE_VALUE) {
            CloseHandle(pipe_);
            pipe_ = INVALID_HANDLE_VALUE;
        }
#else
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
#endif
        inbox_.clear();
    }

    bool write_all(const std::vector<std::uint8_t>& data) {
        if (!is_open()) return false;
        std::size_t off = 0;
        while (off < data.size()) {
#ifdef _WIN32
            DWORD wrote = 0;
            if (!WriteFile(pipe_, data.data() + off, static_cast<DWORD>(data.size() - off), &wrote, nullptr) || wrote == 0) {
                close();
                return false;
            }
            off += wrote;
#else
#ifdef MSG_NOSIGNAL
            const int flags = MSG_NOSIGNAL;
#else
            const int flags = 0;
#endif
            const ssize_t n = ::send(fd_, data.data() + off, data.size() - off, flags);
            if (n <= 0) {
                if (n < 0 && errno == EINTR) continue;
                close();
                return false;
            }
            off += static_cast<std::size_t>(n);
#endif
        }
        return true;
    }

    // Reads whatever is waiting, waiting at most timeout_ms for the first byte.
    bool pump(int timeout_ms) {
        if (!is_open()) return false;
        std::uint8_t buf[4096];
        // If Discord hangs up after sending something, that's handled first. The next pump closes.
        bool received = false;
#ifdef _WIN32
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
        for (;;) {
            DWORD avail = 0;
            if (!PeekNamedPipe(pipe_, nullptr, 0, nullptr, &avail, nullptr)) {
                if (received) return true;
                close();
                return false;
            }
            if (avail > 0) {
                DWORD got = 0;
                const DWORD want = avail < sizeof(buf) ? avail : static_cast<DWORD>(sizeof(buf));
                if (!ReadFile(pipe_, buf, want, &got, nullptr) || got == 0) {
                    close();
                    return false;
                }
                inbox_.insert(inbox_.end(), buf, buf + got);
                received = true;
                continue;
            }
            if (std::chrono::steady_clock::now() >= deadline) return true;
            Sleep(10);
        }
#else
        pollfd p{fd_, POLLIN, 0};
        int wait = timeout_ms;
        for (;;) {
            const int r = ::poll(&p, 1, wait);
            if (r < 0) {
                if (errno == EINTR) continue;
                close();
                return false;
            }
            if (r == 0) return true;
            if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) {
                if (!(p.revents & POLLIN)) {
                    close();
                    return false;
                }
            }
            const ssize_t n = ::recv(fd_, buf, sizeof(buf), 0);
            if (n <= 0) {
                if (n < 0 && errno == EINTR) continue;
                if (received) return true;
                close();
                return false;
            }
            inbox_.insert(inbox_.end(), buf, buf + n);
            received = true;
            if (inbox_.size() > kMaxFrameBytes * 4) {
                close();
                return false;
            }
            wait = 0;
        }
#endif
    }

    std::vector<std::uint8_t>& inbox() { return inbox_; }

private:
#ifdef _WIN32
    HANDLE pipe_ = INVALID_HANDLE_VALUE;
#else
    int fd_ = -1;
#endif
    std::vector<std::uint8_t> inbox_;
};

} // namespace

// ---- Pure helpers --------------------------------------------------------------------------

std::string discord_json_escape(const std::string& in, std::size_t max_bytes) {
    // Cut on a UTF-8 boundary first, so the escape never splits a character
    std::size_t cut = in.size() > max_bytes ? max_bytes : in.size();
    while (cut > 0 && cut < in.size() && (static_cast<unsigned char>(in[cut]) & 0xC0) == 0x80) --cut;
    std::string out;
    out.reserve(cut + 8);
    for (std::size_t i = 0; i < cut; ++i) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c < 0x20 || c == 0x7F) continue;
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

bool is_valid_discord_app_id(const std::string& id) {
    if (id.size() < 17 || id.size() > 20) return false;
    for (char c : id) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

std::string build_discord_join_secret(const std::string& relay_host, std::uint16_t relay_port,
                                      const std::string& room_code, const std::string& fingerprint,
                                      const std::string& password) {
    if (relay_port == 0 || !valid_hostname(relay_host) || !valid_room_code(room_code)) return {};
    std::string secret = "braintumbler://" + relay_host + ":" + std::to_string(relay_port) + "/" + room_code;
    // The part after # lets the friend's game check it reached this host and not a stand-in
    if (!fingerprint.empty() || !password.empty()) secret += "#" + fingerprint;
    if (!password.empty()) secret += "." + encode_invite_password(password);
    // Discord keeps 128 bytes of a secret; a cut invite would point at the wrong room
    if (secret.size() > kMaxDiscordSecretBytes) return {};
    return secret;
}

std::string build_discord_party_id() {
    // Random, not derived from the room: room codes are short enough that a hash of one could be
    // reversed by trying them all.
    std::random_device rd;
    std::string seed;
    for (int i = 0; i < 8; ++i) seed += std::to_string(rd()) + ":";
    seed += std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    return "psy-" + sha256_hex("brain-tumbler-multiplayer-discord-party:" + seed).substr(0, 32);
}

std::string discord_room_party_id(const std::string& room, const std::string& host_fingerprint) {
    // The fingerprint is far too long to guess, so this doesn't give the room code away
    return "psy-" + sha256_hex("brain-tumbler-multiplayer-discord-room:" + host_fingerprint + ":" + room).substr(0, 32);
}

std::string build_discord_handshake_json(const std::string& app_id) {
    return std::string("{\"v\":1,\"client_id\":\"") + discord_json_escape(app_id, 32) + "\"}";
}

std::string build_discord_set_activity_json(const DiscordPresenceState& st, long pid, const std::string& nonce) {
    std::string a = "{";
    a += "\"details\":\"" + discord_json_escape(st.details.empty() ? "Psychonauts" : st.details) + "\"";
    a += ",\"state\":\"" + discord_json_escape(st.state.empty() ? "In the menus" : st.state) + "\"";
    if (st.start_unix > 0) {
        a += ",\"timestamps\":{\"start\":" + std::to_string(st.start_unix) + "}";
    }
    a += ",\"assets\":{\"large_image\":\"logo\",\"large_text\":\"Brain Tumbler\"}";
    if (!st.party_id.empty() && st.party_max > 0) {
        const int size = st.party_size < 1 ? 1 : (st.party_size > st.party_max ? st.party_max : st.party_size);
        a += ",\"party\":{\"id\":\"" + discord_json_escape(st.party_id) + "\",\"size\":[" +
             std::to_string(size) + "," + std::to_string(st.party_max) + "],\"privacy\":" +
             (st.party_public ? "1" : "0") + "}";
        if (!st.join_secret.empty()) {
            a += ",\"secrets\":{\"join\":\"" + discord_json_escape(st.join_secret) + "\"}";
        }
    }
    a += ",\"instance\":false}";
    return "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) + ",\"activity\":" + a +
           "},\"nonce\":\"" + discord_json_escape(nonce, 32) + "\"}";
}

std::string build_discord_clear_activity_json(long pid, const std::string& nonce) {
    return "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) +
           "},\"nonce\":\"" + discord_json_escape(nonce, 32) + "\"}";
}

std::string build_discord_subscribe_join_json(const std::string& nonce) {
    return "{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\",\"nonce\":\"" + discord_json_escape(nonce, 32) + "\"}";
}

namespace {
// A string value by key, enough for Discord's small event frames. Empty when it isn't there, or
// holds anything an invite can't.
std::string json_string_value(const std::string& json, const std::string& key) {
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    const std::string quoted = "\"" + key + "\"";
    for (std::size_t i = json.find(quoted); i != std::string::npos; i = json.find(quoted, i + 1)) {
        std::size_t at = i + quoted.size();
        while (at < json.size() && space(json[at])) ++at;
        if (at >= json.size() || json[at] != ':') continue; // it was a value, not a key
        ++at;
        while (at < json.size() && space(json[at])) ++at;
        if (at >= json.size() || json[at] != '"') return {};
        std::string out;
        for (++at; at < json.size(); ++at) {
            char c = json[at];
            if (c == '"') return out;
            if (c == '\\') {
                if (++at >= json.size()) return {};
                c = json[at];
                if (c != '/' && c != '"' && c != '\\') return {};
            }
            if (static_cast<unsigned char>(c) < 0x20 || out.size() >= 512) return {};
            out.push_back(c);
        }
        return {};
    }
    return {};
}
} // namespace

std::string discord_join_invite_from_event(const std::string& json) {
    if (json_string_value(json, "cmd") != "DISPATCH" || json_string_value(json, "evt") != "ACTIVITY_JOIN") return {};
    const std::string secret = json_string_value(json, "secret");
    if (secret.size() > kMaxDiscordSecretBytes || secret.rfind("braintumbler://", 0) != 0) return {};
    return secret;
}

std::vector<std::uint8_t> encode_discord_frame(DiscordOpcode op, const std::string& json) {
    std::vector<std::uint8_t> out(8 + json.size());
    const std::uint32_t o = static_cast<std::uint32_t>(op);
    const std::uint32_t n = static_cast<std::uint32_t>(json.size());
    for (int i = 0; i < 4; ++i) {
        out[i] = static_cast<std::uint8_t>((o >> (8 * i)) & 0xFF);
        out[4 + i] = static_cast<std::uint8_t>((n >> (8 * i)) & 0xFF);
    }
    if (!json.empty()) std::memcpy(out.data() + 8, json.data(), json.size());
    return out;
}

bool decode_discord_frame(std::vector<std::uint8_t>& buf, DiscordOpcode& op, std::string& json, bool& bad) {
    bad = false;
    if (buf.size() < 8) return false;
    std::uint32_t o = 0, n = 0;
    for (int i = 0; i < 4; ++i) {
        o |= static_cast<std::uint32_t>(buf[i]) << (8 * i);
        n |= static_cast<std::uint32_t>(buf[4 + i]) << (8 * i);
    }
    if (n > kMaxFrameBytes || o > 4) {
        bad = true;
        return false;
    }
    if (buf.size() < 8 + static_cast<std::size_t>(n)) return false;
    op = static_cast<DiscordOpcode>(o);
    json.assign(reinterpret_cast<const char*>(buf.data() + 8), n);
    buf.erase(buf.begin(), buf.begin() + 8 + static_cast<std::ptrdiff_t>(n));
    return true;
}

std::vector<std::string> discord_ipc_candidate_paths() {
    std::vector<std::string> out;
#ifdef _WIN32
    for (int i = 0; i < 10; ++i) out.push_back("\\\\.\\pipe\\discord-ipc-" + std::to_string(i));
#else
    std::vector<std::string> bases;
    for (const char* var : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"}) {
        const char* v = std::getenv(var);
        if (v && v[0] != '\0') {
            std::string b(v);
            while (b.size() > 1 && b.back() == '/') b.pop_back();
            bool seen = false;
            for (const auto& e : bases) seen = seen || (e == b);
            if (!seen) bases.push_back(b);
        }
    }
    bool has_tmp = false;
    for (const auto& e : bases) has_tmp = has_tmp || (e == "/tmp");
    if (!has_tmp) bases.push_back("/tmp");
    // Native app, then the Flatpak and Snap builds of Discord, then Vesktop's Flatpak
    static const char* const kSubdirs[] = {"", "app/com.discordapp.Discord/", "snap.discord/",
                                           "app/dev.vencord.Vesktop/"};
    for (const char* sub : kSubdirs) {
        for (const auto& b : bases) {
            for (int i = 0; i < 10; ++i) out.push_back(b + "/" + sub + "discord-ipc-" + std::to_string(i));
        }
    }
#endif
    return out;
}

std::string discord_mode_label(std::uint8_t game_mode) {
    const auto& modes = GameModeManager::builtin_modes();
    return modes[game_mode < modes.size() ? game_mode : 0].name;
}

// ---- Background client ---------------------------------------------------------------------

DiscordPresence::~DiscordPresence() { shutdown(); }

void DiscordPresence::configure(const DiscordPresenceSettings& settings) {
    settings_ = settings;
    enabled_ = settings_.presence && is_valid_discord_app_id(settings_.app_id);
    if (enabled_ && !worker_.joinable()) {
        stop_ = false;
        // The thread keeps its own copy: starting a session changes settings_ while it runs
        worker_ = std::thread([this, app_id = settings_.app_id] { worker_loop(app_id); });
    }
}

DiscordPresenceState DiscordPresence::compute_state(const CoopNetworkManager& net, const GameModeManager& gm,
                                                    const std::string& level_code) {
    DiscordPresenceState st;
    const bool in_session = net.role() != NetworkRole::Disconnected;
    st.in_session = in_session;
    st.is_host = net.role() == NetworkRole::Host;
    st.state = WorldRegistry::friendly_name(level_code);

    if (!in_session) {
        was_in_session_ = false;
        st.details = "Playing solo";
        return st;
    }
    if (!was_in_session_) {
        was_in_session_ = true;
        party_id_ = build_discord_party_id();
        session_start_unix_ = static_cast<std::int64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    }
    st.start_unix = session_start_unix_;
    st.details = gm.mode_label(net);

    int connected = 0;
    // A dedicated server isn't a player, so it doesn't count.
    for (std::size_t i = 0; i < kMaxPlayers; ++i) {
        if (net.is_mode_player(i)) ++connected;
    }

    // A host's room is real once the relay registers it (a TAKEN code belongs to someone else);
    // a client's once it has joined through the relay.
    const bool room_live = st.is_host ? net.relay_registered() : net.is_connected();
    bool carries_password = false;
    if (settings_.invites && net.relay_enabled() && room_live && !net.room_code().empty()) {
        // Only a live PsyNet session: LAN addresses mean nothing to a friend elsewhere, a direct
        // IP would hand out the host's home address, and a relay that failed to resolve isn't in use.
        const auto secret = [&](const std::string& password) {
            return build_discord_join_secret(settings_.relay_host, settings_.relay_port, net.room_code(),
                                             net.host_fingerprint(), password);
        };
        if (const std::string password = net.invite_password(); !password.empty()) st.join_secret = secret(password);
        carries_password = !st.join_secret.empty();
        // No password to include, or one too long to fit: friends type it
        if (!carries_password) st.join_secret = secret("");
    }
    // Every session shows its player count; only a joinable one can be public
    // Everyone in an online room has the same party, so Discord shows them together and knows who's
    // already in it. The host's fingerprint is what they all share.
    const std::string fingerprint = net.host_fingerprint();
    st.party_id = net.relay_enabled() && room_live && !fingerprint.empty()
                      ? discord_room_party_id(net.room_code(), fingerprint)
                      : party_id_;
    if (st.is_host && connected <= 1 && !st.join_secret.empty()) st.details += " - Waiting for players";
    st.party_size = connected < 1 ? 1 : connected;
    st.party_max = static_cast<int>(net.server_is_dedicated() ? kMaxPlayers - 1 : kMaxPlayers);
    // With the password in it, only people who are invited may join. A public party would let every
    // Discord friend in from the profile.
    st.party_public = !carries_password && !st.join_secret.empty() && st.is_host && settings_.public_listing;
    return st;
}

bool DiscordPresence::due(float dt) {
    if (!enabled_) return false;
    accum_ += dt;
    if (accum_ < 1.0f) return false;
    accum_ = 0.0f;
    return true;
}

void DiscordPresence::update(const CoopNetworkManager& net, const GameModeManager& gm, const std::string& level_code) {
    if (!enabled_) return;
    submit(compute_state(net, gm, level_code));
}

void DiscordPresence::submit(const DiscordPresenceState& st) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        pending_ = st;
    }
    cv_.notify_one();
}

std::optional<std::string> DiscordPresence::take_join_invite() {
    std::lock_guard<std::mutex> lk(mu_);
    std::optional<std::string> out;
    out.swap(join_invite_);
    return out;
}

std::string build_discord_open_invite_json(long pid, const std::string& nonce) {
    // type 1 is Join, the only kind of invite there is
    return "{\"cmd\":\"OPEN_OVERLAY_ACTIVITY_INVITE\",\"args\":{\"type\":1,\"pid\":" + std::to_string(pid) +
           "},\"nonce\":\"" + nonce + "\"}";
}

std::optional<DiscordInviteResult> discord_invite_result_from_reply(const std::string& json) {
    if (json.find("\"OPEN_OVERLAY_ACTIVITY_INVITE\"") == std::string::npos) return std::nullopt;
    if (json.find("\"ERROR\"") == std::string::npos) return DiscordInviteResult::Opened;
    // 5006: no activity it may show to others. Ours is set by now, so Discord is hiding it.
    return json.find("5006") != std::string::npos ? DiscordInviteResult::Hidden : DiscordInviteResult::Failed;
}

std::optional<DiscordLink> DiscordPresence::take_link_change() {
    const DiscordLink now = link();
    if (now == told_link_) return std::nullopt;
    told_link_ = now;
    return now;
}

void DiscordPresence::open_invite_window() {
    std::lock_guard<std::mutex> lk(mu_);
    invite_result_.reset();
    if (link() == DiscordLink::Connected && invites_on()) invite_wanted_ = true;
    else invite_result_ = DiscordInviteResult::Failed;
}

std::optional<DiscordInviteResult> DiscordPresence::take_invite_result() {
    std::lock_guard<std::mutex> lk(mu_);
    std::optional<DiscordInviteResult> out;
    out.swap(invite_result_);
    return out;
}

void DiscordPresence::shutdown() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
    }
    cv_.notify_one();
    if (worker_.joinable()) worker_.join();
}

void DiscordPresence::worker_loop(const std::string& app_id) {
    using clock = std::chrono::steady_clock;
    IpcSocket sock;
    bool ready = false;
    std::optional<DiscordPresenceState> sent;
    std::optional<DiscordPresenceState> want;
    clock::time_point last_connect_try{};
    clock::time_point last_send{};
    bool tried_once = false;
    std::uint64_t nonce = 0;
    const long pid = current_pid();
    std::optional<clock::time_point> invite_since;
    bool invite_asked = false;
    const auto finish_invite = [&](DiscordInviteResult r) {
        invite_since.reset();
        std::lock_guard<std::mutex> lk(mu_);
        invite_result_ = r;
    };

    for (;;) {
        link_ = ready && sock.is_open() ? DiscordLink::Connected : DiscordLink::Waiting;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait_for(lk, std::chrono::milliseconds(250), [this] { return stop_ || pending_.has_value(); });
            if (stop_) break;
            if (pending_) {
                want = pending_;
                pending_.reset();
            }
            if (invite_wanted_) {
                invite_wanted_ = false;
                invite_since = clock::now();
                invite_asked = false;
            }
        }
        if (!want) continue;

        const auto now = clock::now();
        if (invite_since && now - *invite_since > kInviteTimeout) finish_invite(DiscordInviteResult::Failed);
        if (!sock.is_open()) {
            ready = false;
            sent.reset();
            if (tried_once && now - last_connect_try < kReconnectGap) continue;
            tried_once = true;
            last_connect_try = now;
            if (!sock.open()) continue;
            if (!sock.write_all(encode_discord_frame(DiscordOpcode::Handshake, build_discord_handshake_json(app_id)))) {
                continue;
            }
        }

        if (!sock.pump(ready ? 0 : 200)) continue;
        DiscordOpcode op{};
        std::string json;
        bool bad = false;
        while (decode_discord_frame(sock.inbox(), op, json, bad)) {
            if (op == DiscordOpcode::Ping) {
                sock.write_all(encode_discord_frame(DiscordOpcode::Pong, json));
            } else if (op == DiscordOpcode::Close) {
                sock.close();
                break;
            } else if (op == DiscordOpcode::Frame && !ready && json.find("\"READY\"") != std::string::npos) {
                ready = true;
                // Without this, Discord starts multiplayer again instead of telling the running game
                sock.write_all(encode_discord_frame(DiscordOpcode::Frame, build_discord_subscribe_join_json("join")));
            } else if (op == DiscordOpcode::Frame && ready) {
                if (std::string invite = discord_join_invite_from_event(json); !invite.empty()) {
                    std::lock_guard<std::mutex> lk(mu_);
                    join_invite_ = std::move(invite);
                } else if (const auto reply = discord_invite_result_from_reply(json); reply && invite_since) {
                    finish_invite(*reply);
                }
            }
        }
        if (bad) sock.close();
        if (!sock.is_open() || !ready) continue;

        if ((!sent || *sent != *want) && now - last_send >= kMinActivityGap) {
            const std::string body = build_discord_set_activity_json(*want, pid, std::to_string(++nonce));
            if (sock.write_all(encode_discord_frame(DiscordOpcode::Frame, body))) {
                sent = want;
                last_send = now;
            }
        }
        // Only once Discord has this room's activity, or it would say there's nothing to invite to
        if (invite_since && !invite_asked && sent && *sent == *want && !sent->join_secret.empty()) {
            invite_asked = true;
            sock.write_all(encode_discord_frame(DiscordOpcode::Frame,
                                                build_discord_open_invite_json(pid, std::to_string(++nonce))));
        }
    }

    if (sock.is_open() && ready) {
        sock.write_all(encode_discord_frame(DiscordOpcode::Frame, build_discord_clear_activity_json(pid, "bye")));
    }
}

} // namespace psycoop
