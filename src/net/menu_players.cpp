#include "net/menu_players.h"

#include "core/product.h"
#include "net/content_filter.h"
#include "net/packet.h"
#include "net/public_name.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <system_error>

namespace psycoop {
namespace {

constexpr std::string_view kPrefix = "PSYRELAY1|";
constexpr std::size_t kMaxState = 96;

bool plain(std::string_view s) {
    return s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.:") == s.npos;
}

std::vector<std::string_view> split(std::string_view text, char by) {
    std::vector<std::string_view> out;
    while (true) {
        const auto at = text.find(by);
        out.push_back(text.substr(0, at));
        if (at == text.npos) return out;
        text.remove_prefix(at + 1);
    }
}

} // namespace

std::string write_menu_state(const std::string& character, const PlayerState& s) {
    std::string out = character;
    for (const float v : {s.position.x, s.position.y, s.position.z, s.rotation_deg.x, s.rotation_deg.y, s.rotation_deg.z}) {
        if (!std::isfinite(v) || std::fabs(v) > 100000.0f) return {};
        out += "," + std::to_string(std::lround(v));
    }
    std::string anim = s.anim_name.substr(0, s.anim_name.find('#'));
    std::replace(anim.begin(), anim.end(), '\\', ':');
    std::replace(anim.begin(), anim.end(), '/', ':');
    if (!plain(anim) || out.size() + 1 + anim.size() > kMaxState) anim.clear();
    return plain(character) && !character.empty() ? out + "," + anim : std::string();
}

bool read_menu_state(std::string_view text, MenuPerson& out) {
    const auto parts = split(text, ',');
    if (text.size() > kMaxState || parts.size() != 8 || parts[0].empty() || !plain(parts[0]) || !plain(parts[7])) return false;
    std::array<float, 6> v{};
    for (std::size_t i = 0; i < v.size(); ++i) {
        const std::string_view s = parts[i + 1];
        int number = 0;
        const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), number);
        if (error != std::errc{} || end != s.data() + s.size() || number < -100000 || number > 100000) return false;
        v[i] = static_cast<float>(number);
    }
    out.character = std::string(parts[0]);
    out.state.position = {v[0], v[1], v[2]};
    out.state.rotation_deg = {v[3], v[4], v[5]};
    out.state.anim_name = std::string(parts[7]);
    std::replace(out.state.anim_name.begin(), out.state.anim_name.end(), ':', '/');
    return true;
}

void MenuPlayers::tick(float dt, const std::string& host, std::uint16_t port, const std::string& name, const std::string& state) {
    const std::string server = host + ":" + std::to_string(port);
    if (server != server_) {
        leave();
        if (looking_up_.valid()) { // the last lookup has to finish first
            if (looking_up_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            (void)looking_up_.get();
        }
        server_ = server;
        port_ = port;
        lookup_sec_ = 0.0f;
    }
    if (host.empty()) return;
    lookup_sec_ -= dt;
    if (endpoint_.ip.empty() && !looking_up_.valid() && lookup_sec_ <= 0.0f) {
        lookup_sec_ = kRetrySec; // tries again if this one finds nothing
        try {
            looking_up_ = std::async(std::launch::async, [host] { return UdpTransport::resolve_ipv4(host); });
        } catch (const std::system_error&) {
            return; // no thread to spare, so later
        }
    }
    if (looking_up_.valid()) {
        if (looking_up_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        endpoint_ = {looking_up_.get(), port_};
        send_sec_ = 0.0f;
        silent_sec_ = 0.0f;
    }
    if (endpoint_.ip.empty()) return;
    if (!udp_.is_open() && !udp_.bind(0)) return;

    const std::string hello = std::string(kPrefix) + "MENU|" + std::string(kGameId) + "|" + std::to_string(kProtocolVersion) + "|" + name + "|" + state;
    const auto send = [&](const std::string& text) { udp_.send_to(endpoint_, {text.begin(), text.end()}); };
    silent_sec_ += dt;
    ReceivedDatagram d;
    for (int i = 0; i < 16 && udp_.poll_receive(d); ++i) {
        if (!(d.from == endpoint_) || d.payload.size() > 2048) continue;
        const std::string text(d.payload.begin(), d.payload.end());
        const std::string challenge = std::string(kPrefix) + "LIST_CHALLENGE|";
        if (text.rfind(challenge, 0) == 0) {
            const std::string token = text.substr(challenge.size());
            if (token.size() <= 41 && token.find_first_not_of("0123456789-") == token.npos) send(hello + "|" + token);
        } else if (text == std::string(kPrefix) + "MENU" || text.rfind(std::string(kPrefix) + "MENU|", 0) == 0) {
            if (silent_sec_ >= kGoneSec) send_sec_ = 0.0f; // it's back, so stop waiting for the next retry
            silent_sec_ = 0.0f;
            receive(text);
        }
    }
    if (silent_sec_ >= kGoneSec) people_.clear();
    send_sec_ -= dt;
    if (send_sec_ > 0.0f || !valid_public_name(name, 32)) return;
    send_sec_ = silent_sec_ >= kGoneSec ? kRetrySec : kSendSec;
    send(hello);
}

void MenuPlayers::receive(const std::string& message) {
    const auto fields = split(message, '|');
    static const ContentWordFilter names;
    std::vector<MenuPerson> found;
    for (std::size_t i = 2; i + 2 < fields.size() && found.size() < kShown; i += 3) {
        MenuPerson p;
        p.id = std::string(fields[i]);
        p.name = std::string(fields[i + 1]);
        if (p.id.empty() || p.id.size() > 20 || !plain(p.id) || !valid_public_name(p.name, 32) || !read_menu_state(fields[i + 2], p)) continue;
        if (names.contains_blocked(p.name)) p.name = "Player";
        found.push_back(std::move(p));
    }
    people_ = std::move(found);
}

void MenuPlayers::leave() {
    if (udp_.is_open()) {
        const std::string bye = std::string(kPrefix) + "MENU_LEAVE";
        if (!endpoint_.ip.empty()) udp_.send_to(endpoint_, {bye.begin(), bye.end()});
        udp_.close();
    }
    server_.clear();
    endpoint_ = {};
    people_.clear();
}

} // namespace psycoop
