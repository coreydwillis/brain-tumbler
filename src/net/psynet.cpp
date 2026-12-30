#include "net/psynet.h"
#include <hydrogen.h>
#include <juice/juice.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>

namespace psycoop {
namespace {
using Bytes = std::vector<uint8_t>;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr char context[] = "PsyNet02";
constexpr size_t idSize = 16;
constexpr size_t overhead = hydro_secretbox_HEADERBYTES + 8;
// A direct host keeps nothing for an address until it has sent back a cookie, and never answers with more than
// it was sent. So nobody can fill it up, or aim it at others, with requests in someone else's name.
constexpr size_t cookieSize = 16;
constexpr size_t offerSize = hydro_kx_PUBLICKEYBYTES + cookieSize;

bool relay_only() {
    const char* value = std::getenv("BRAIN_TUMBLER_RELAY_ONLY");
    return value && std::strcmp(value, "1") == 0;
}

struct Link {
    std::string id;
    hydro_kx_session_keypair keys{};
    Bytes response;
    // Key exchange establishes per-direction session keys. The host uses one key for the
    // whole session; a client that has the key's fingerprint from an invite checks it.
    bool ready = false, accepted = false, remote = false, acknowledged = false;
    uint64_t tx = 0, highest = 0, window = 0;
    Clock::time_point seen = Clock::now(), next_signal{}, next_ping{}, last_direct{}, next_probe{};
    Endpoint at;               // direct links: where the other side is
    juice_agent_t* ice = nullptr;
    std::atomic<bool> gathered{false};
    std::mutex lock;
    std::deque<Bytes> inbox;

    ~Link() {
        if (ice) juice_destroy(ice);
        hydro_memzero(&keys, sizeof keys);
    }

    // Only exchange address candidates after the game has accepted the join.
    void start_ice(const std::string& ip) {
        if (accepted) return;
        accepted = true;
        if (relay_only()) return;
        juice_config_t cfg{};
        cfg.user_ptr = this;
        if (ip != "127.0.0.1") {
            cfg.stun_server_host = ip.c_str();
            cfg.stun_server_port = 3478;
        }
        juice_turn_server_t turn{};
        turn.host = std::getenv("BRAIN_TUMBLER_TURN_HOST");
        turn.username = std::getenv("BRAIN_TUMBLER_TURN_USER");
        turn.password = std::getenv("BRAIN_TUMBLER_TURN_PASSWORD");
        turn.port = 3478;
        if (turn.host && turn.username && turn.password) {
            cfg.turn_servers = &turn;
            cfg.turn_servers_count = 1;
        }
        cfg.cb_gathering_done = [](juice_agent_t*, void* ptr) {
            static_cast<Link*>(ptr)->gathered = true;
        };
        cfg.cb_recv = [](juice_agent_t*, const char* data, size_t len, void* ptr) {
            auto& link = *static_cast<Link*>(ptr);
            if (len <= overhead || len > 2176) return;
            std::lock_guard guard(link.lock);
            if (link.inbox.size() < 128) link.inbox.emplace_back(data, data+len);
        };
        ice = juice_create(&cfg);
        if (ice) juice_gather_candidates(ice);
    }

    bool connected() const {
        if (!ice) return false;
        auto state = juice_get_state(ice);
        return state == JUICE_STATE_CONNECTED || state == JUICE_STATE_COMPLETED;
    }

    bool direct() const {
        return connected() && Clock::now() - last_direct < 2500ms;
    }

    Bytes seal(uint8_t type, const Bytes& data) {
        Bytes plain{type};
        plain.insert(plain.end(),data.begin(),data.end());
        Bytes out(overhead + plain.size());
        ++tx;
        for (int i=0;i<8;++i) out[i] = uint8_t(tx >> (8*i));
        if (hydro_secretbox_encrypt(out.data()+8,plain.data(),plain.size(),tx,context,keys.tx)) return {};
        return out;
    }

    // Keep one replay window across ICE and directory traffic. Advance
    // it only after authentication, allowing UDP delivery out of order.
    Bytes open(const Bytes& packet) {
        if (!ready || packet.size() <= overhead || packet.size() > 2176) return {};
        uint64_t seq = 0;
        for (int i=0;i<8;++i) seq |= uint64_t(packet[i]) << (8*i);
        if (!seq || (seq <= highest && (highest-seq >= 64 || (window >> (highest-seq) & 1)))) return {};
        Bytes plain(packet.size()-overhead);
        if (hydro_secretbox_decrypt(plain.data(),packet.data()+8,packet.size()-8,seq,context,keys.rx)) return {};
        if (seq > highest) {
            window = seq-highest >= 64 ? 0 : window << (seq-highest);
            highest = seq;
        }
        window |= uint64_t(1) << (highest-seq);
        seen = Clock::now();
        return plain;
    }
};
} // namespace

struct PsyNet::State {
    UdpTransport& udp;
    Endpoint relay;               // or the host a direct client looks for
    std::string code;
    bool host;
    bool direct = false;
    uint8_t cookie_key[hydro_hash_KEYBYTES]{};
    struct Joins { int count = 0; Clock::time_point since{}; };
    std::map<std::string,Joins> joins;   // direct host: new links from each address
    std::map<std::string,Link> peers;
    std::deque<ReceivedDatagram> incoming;
    hydro_kx_keypair host_key{};  // host only
    std::string pin;              // client: expected host fingerprint, may be empty
    std::string seen_fingerprint; // client: fingerprint of the key it accepted
    std::string join_token;       // client: LIST_CHALLENGE token for relayed PSY2Q joins
    bool mismatch = false;

    State(UdpTransport& u, Endpoint ep, std::string room, bool server)
        : udp(u),relay(ep),code(room),host(server) {}
    ~State() {
        hydro_memzero(&host_key, sizeof host_key);
        hydro_memzero(cookie_key, sizeof cookie_key);
    }

    void send_to(const Endpoint& to, const std::string& id, char type, const Bytes& data) {
        Bytes packet{'P','S','Y','2',uint8_t(type),uint8_t(code.size())};
        packet.insert(packet.end(),code.begin(),code.end());
        packet.insert(packet.end(),id.begin(),id.end());
        packet.insert(packet.end(),data.begin(),data.end());
        udp.send_to(to,packet);
    }

    void route(Link& link, char type, const Bytes& data) {
        send_to(direct ? link.at : relay,link.id,type,data);
    }

    Bytes cookie(const Endpoint& from, const std::string& id, int periods_ago = 0) const {
        const auto period = std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count()/30 - periods_ago;
        const std::string text = id + from.ip + ":" + std::to_string(from.port) + "|" + std::to_string(period);
        Bytes out(cookieSize);
        hydro_hash_hash(out.data(),out.size(),text.data(),text.size(),"BTCookie",cookie_key);
        return out;
    }

    void offer_key(const Endpoint& to, const std::string& id) {
        Bytes offer(host_key.pk,host_key.pk+sizeof host_key.pk);
        const auto proof = cookie(to,id);
        offer.insert(offer.end(),proof.begin(),proof.end());
        send_to(to,id,'K',offer);
    }

    // The key exchange takes a moment, so one address can only ask for so many.
    bool may_join(const std::string& ip) {
        const auto now = Clock::now();
        if (joins.size() > 256) std::erase_if(joins,[now](const auto& item) { return now-item.second.since > 10s; });
        if (joins.size() > 4096) joins.clear();
        auto& seen = joins[ip];
        if (now-seen.since > 10s) seen = {0,now};
        return ++seen.count <= 200;
    }

    // Unfinished connections can't keep real players out: the oldest one makes room.
    Link* add_peer(const std::string& id) {
        if (peers.size() >= 32) {
            const auto now = Clock::now();
            auto oldest = peers.end();
            for (auto peer = peers.begin(); peer != peers.end(); ++peer) {
                if (peer->second.accepted && now-peer->second.seen <= 30s) continue;
                if (oldest == peers.end() || peer->second.seen < oldest->second.seen) oldest = peer;
            }
            if (oldest != peers.end()) peers.erase(oldest);
        }
        if (peers.size() >= 32) return nullptr;
        auto& link = peers[id];
        link.id = id;
        return &link;
    }

    void receive(Link& link, const Bytes& packet, bool via_ice, const Endpoint& from = {}) {
        const auto before = link.highest;
        auto plain = link.open(packet);
        if (plain.empty()) return;
        // Someone whose Wi-Fi changed keeps their link. Only a new packet that opens moves it, never a copy.
        if (direct && link.highest > before) link.at = from;
        if (via_ice) link.last_direct = Clock::now();
        switch (plain.front()) {
        case 'G':
            if (incoming.size() < 256)
                incoming.push_back({{link.id,1},Bytes(plain.begin()+1,plain.end())});
            break;
        case 'S':
            if (!link.ice || !link.gathered || plain.size() > JUICE_MAX_SDP_STRING_LEN) return;
            if (!link.remote) {
                std::string sdp(plain.begin()+1,plain.end());
                link.remote = juice_set_remote_description(link.ice,sdp.c_str()) == 0;
            }
            if (link.remote) route(link,'D',link.seal('A',{}));
            break;
        case 'A': link.acknowledged = true; break;
        default: break; // keepalive or path probe
        }
    }
};

PsyNet::PsyNet() = default;
PsyNet::~PsyNet() { hydro_memzero(next_key.data(), next_key.size()); }
void PsyNet::reset() {
    state.reset();
    hydro_memzero(next_key.data(), next_key.size());
    has_next_key = false;
}

std::string PsyNet::fingerprint_of(const std::uint8_t* pk) {
    // 80 bits of a BLAKE2-based hash of the host key (unkeyed, with the context "PsyNetFP" for
    // domain separation), in an alphabet without look-alike characters.
    static constexpr char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    std::uint8_t digest[hydro_hash_BYTES]{};
    hydro_hash_hash(digest, sizeof digest, pk, hydro_kx_PUBLICKEYBYTES, "PsyNetFP", nullptr);
    std::string out;
    std::uint32_t buffer = 0;
    int bits = 0;
    for (int i = 0; i < 10; ++i) {
        buffer = (buffer << 8) | digest[i];
        bits += 8;
        while (bits >= 5) {
            out.push_back(alphabet[(buffer >> (bits - 5)) & 31]);
            bits -= 5;
        }
    }
    return out;
}

static std::string normalize_pin(const std::string& raw) {
    std::string out;
    for (char c : raw) {
        if (c == '-' || c == ' ') continue;
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        out.push_back(c);
    }
    return out.size() == 16 ? out : std::string();
}

std::string PsyNet::readable(const std::string& fingerprint) {
    std::string out;
    for (std::size_t i = 0; i < fingerprint.size(); ++i) {
        if (i > 0 && i % 4 == 0) out.push_back('-');
        out.push_back(fingerprint[i]);
    }
    return out;
}

std::string PsyNet::prepare_host_key() {
    static_assert(hydro_kx_PUBLICKEYBYTES + hydro_kx_SECRETKEYBYTES == 64);
    if (hydro_init() != 0) return {};
    if (!has_next_key) {
        hydro_kx_keypair key{};
        hydro_kx_keygen(&key);
        std::memcpy(next_key.data(), key.pk, sizeof key.pk);
        std::memcpy(next_key.data() + sizeof key.pk, key.sk, sizeof key.sk);
        hydro_memzero(&key, sizeof key);
        has_next_key = true;
    }
    return fingerprint_of(next_key.data());
}

namespace {

std::string to_hex(const std::uint8_t* data, std::size_t size) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    for (std::size_t i = 0; i < size; ++i) {
        out.push_back(kDigits[data[i] >> 4]);
        out.push_back(kDigits[data[i] & 15]);
    }
    return out;
}

bool from_hex(const std::string& text, std::uint8_t* data, std::size_t size) {
    if (text.size() != size * 2) return false;
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (std::size_t i = 0; i < size; ++i) {
        const int high = digit(text[i * 2]), low = digit(text[i * 2 + 1]);
        if (high < 0 || low < 0) return false;
        data[i] = static_cast<std::uint8_t>(high * 16 + low);
    }
    return true;
}

std::string token_from(const std::uint8_t* key, std::size_t size) {
    std::uint8_t digest[16];
    hydro_hash_hash(digest, sizeof digest, key, size, "BTSeatTk", nullptr);
    return to_hex(digest, sizeof digest);
}

} // namespace

std::string PsyNet::random_hex(std::size_t bytes) {
    static const bool initialized = hydro_init() == 0;
    if (!initialized) return {};
    std::vector<std::uint8_t> raw(bytes);
    hydro_random_buf(raw.data(), raw.size());
    return to_hex(raw.data(), raw.size());
}

PsyNet::TokenKey PsyNet::new_token_key() {
    static const bool initialized = hydro_init() == 0;
    if (!initialized) return {};
    hydro_kx_keypair key{};
    hydro_kx_keygen(&key);
    return {to_hex(key.pk, sizeof key.pk), to_hex(key.sk, sizeof key.sk)};
}

std::string PsyNet::make_token(const std::string& open, std::string& reply) {
    static const bool initialized = hydro_init() == 0;
    reply.clear();
    std::uint8_t pk[hydro_kx_PUBLICKEYBYTES], packet[hydro_kx_N_PACKET1BYTES];
    hydro_kx_session_keypair keys{};
    if (!initialized || !from_hex(open, pk, sizeof pk) || hydro_kx_n_1(&keys, packet, nullptr, pk) != 0) return {};
    reply = to_hex(packet, sizeof packet);
    return token_from(keys.tx, sizeof keys.tx);
}

std::string PsyNet::read_token(const TokenKey& key, const std::string& reply) {
    std::uint8_t packet[hydro_kx_N_PACKET1BYTES];
    hydro_kx_keypair pair{};
    hydro_kx_session_keypair keys{};
    if (!from_hex(key.open, pair.pk, sizeof pair.pk) || !from_hex(key.secret, pair.sk, sizeof pair.sk) ||
        !from_hex(reply, packet, sizeof packet) || hydro_kx_n_2(&keys, packet, nullptr, &pair) != 0) return {};
    return token_from(keys.rx, sizeof keys.rx);
}

bool PsyNet::start(UdpTransport& u, Endpoint ep, const std::string& room, bool host, const std::string& pin) {
    static const bool initialized = hydro_init() == 0;
    if (!initialized || room.empty() || room.size() > 32) return false;
    state = std::make_unique<State>(u,ep,room,host);
    begin(pin);
    return true;
}

bool PsyNet::start_direct(UdpTransport& u, const Endpoint& host_at, bool host, const std::string& pin) {
    static const bool initialized = hydro_init() == 0;
    if (!initialized) return false;
    state = std::make_unique<State>(u,host_at,std::string(),host);
    state->direct = true;
    hydro_random_buf(state->cookie_key,sizeof state->cookie_key);
    begin(pin);
    return true;
}

void PsyNet::begin(const std::string& pin) {
    const bool host = state->host;
    if (host && has_next_key) {
        std::memcpy(state->host_key.pk, next_key.data(), sizeof state->host_key.pk);
        std::memcpy(state->host_key.sk, next_key.data() + sizeof state->host_key.pk, sizeof state->host_key.sk);
        hydro_memzero(next_key.data(), next_key.size());
        has_next_key = false;
    } else if (host) {
        hydro_kx_keygen(&state->host_key);
    } else {
        state->pin = normalize_pin(pin);
        std::string id(idSize,0);
        hydro_random_buf(id.data(),id.size());
        state->peers[id].id = id;
        state->peers[id].at = state->relay;
        request();
    }
}

std::string PsyNet::fingerprint() const {
    if (!state) return {};
    return state->host ? fingerprint_of(state->host_key.pk) : state->seen_fingerprint;
}

bool PsyNet::host_verified() const {
    return state && !state->host && !state->pin.empty() && state->seen_fingerprint == state->pin;
}

bool PsyNet::pin_mismatch() const { return state && state->mismatch; }

void PsyNet::set_join_token(const std::string& token) {
    if (state && !state->host && !state->direct) state->join_token = token;
}

void PsyNet::request() {
    if (!state || state->host) return;
    auto& link = state->peers.begin()->second;
    // A direct host answers with as much as this at most, so the question is that long.
    // A relayed server expects the LIST_CHALLENGE token as the payload of Q.
    Bytes payload = link.response;
    if (payload.empty()) {
        if (state->direct) payload = Bytes(offerSize);
        else if (!state->join_token.empty()) payload.assign(state->join_token.begin(), state->join_token.end());
    }
    state->route(link, link.response.empty() ? 'Q' : 'R', payload);
}

void PsyNet::input(const Bytes& p, const Endpoint& from) {
    if (!state || p.size() > 2176 || p.size() < 6+state->code.size()+idSize ||
        std::memcmp(p.data(),"PSY2",4) || p[5] != state->code.size() ||
        std::memcmp(p.data()+6,state->code.data(),state->code.size())) return;
    auto first = p.begin()+6+state->code.size();
    std::string id(first,first+idSize);
    Bytes data(first+idSize,p.end());
    auto& peers = state->peers;
    if (state->host && state->direct && p[4]=='Q') {
        if (data.size()==offerSize) state->offer_key(from,id);
        return;
    }
    if (state->host && state->direct && p[4]=='R' && !peers.count(id)) {
        if (data.size() != cookieSize+hydro_kx_N_PACKET1BYTES) return;
        const auto fits = [&](const Bytes& cookie) { return hydro_equal(cookie.data(),data.data(),cookieSize); };
        if (!fits(state->cookie(from,id)) && !fits(state->cookie(from,id,1))) {
            state->offer_key(from,id);   // it's old, or was for another address
            return;
        }
        if (!state->may_join(from.ip)) return;
        hydro_kx_session_keypair keys{};
        if (hydro_kx_n_2(&keys,data.data()+cookieSize,nullptr,&state->host_key)) return;
        if (auto* link = state->add_peer(id)) {
            link->keys = keys;
            link->ready = true;
            link->at = from;
            state->route(*link,'D',link->seal('P',{}));
        }
        hydro_memzero(&keys, sizeof keys);
        return;
    }
    if (state->host && p[4]=='Q' && data.empty()) {
        if (!peers.count(id)) {
            state->add_peer(id);
        }
        if (peers.count(id)) {
            auto pk = state->host_key.pk;
            state->route(peers.at(id),'K',Bytes(pk,pk+hydro_kx_PUBLICKEYBYTES));
        }
        return;
    }
    auto it = peers.find(id);
    if (it == peers.end()) return;
    auto& link = it->second;
    if (!state->host && p[4]=='K' && data.size()==(state->direct ? offerSize : size_t(hydro_kx_PUBLICKEYBYTES))) {
        const auto cookie = data.begin()+hydro_kx_PUBLICKEYBYTES;
        if (state->direct && !link.response.empty()) {
            // The host wants a newer cookie. It goes out with the next request.
            if (link.highest == 0 && fingerprint_of(data.data()) == state->seen_fingerprint) std::copy(cookie,data.end(),link.response.begin());
            return;
        }
        if (link.response.empty()) {
            const std::string offered = fingerprint_of(data.data());
            if (!state->pin.empty() && offered != state->pin) {
                state->mismatch = true; // not the host from the invite
                return;
            }
            state->seen_fingerprint = offered;
            Bytes reply(hydro_kx_N_PACKET1BYTES);
            if (hydro_kx_n_1(&link.keys,reply.data(),nullptr,data.data())) return;
            link.response.assign(cookie,data.end());
            link.response.insert(link.response.end(),reply.begin(),reply.end());
            // A host with Wi-Fi and Ethernet can answer from its other address. The link's id shows it was asked.
            if (state->direct) link.at = from;
            link.ready = true;
        }
        request();
    } else if (state->host && state->direct && p[4]=='R') {
        if (data.size() == cookieSize+hydro_kx_N_PACKET1BYTES && link.highest == 0 && from == link.at)
            state->route(link,'D',link.seal('P',{}));   // the first answer got lost
    } else if (state->host && p[4]=='R' && data.size()==hydro_kx_N_PACKET1BYTES) {
        if (!link.ready) {
            if (hydro_kx_n_2(&link.keys,data.data(),nullptr,&state->host_key)) return;
            link.ready = true;
        }
        state->route(link,'D',link.seal('P',{}));
    } else if (p[4]=='D') state->receive(link,data,false,from);
}

Endpoint PsyNet::host_address() const {
    if (!state || state->host) return {};
    auto& link = state->peers.begin()->second;
    return link.highest ? Endpoint{link.id,1} : Endpoint{};
}

Endpoint PsyNet::address_of(const Endpoint& ep) const {
    if (!state || !state->direct) return {};
    const auto it = state->peers.find(ep.ip);
    return it == state->peers.end() ? Endpoint{} : it->second.at;
}

void PsyNet::accept(const Endpoint& ep) {
    if (!state || !state->peers.count(ep.ip)) return;
    if (state->direct) state->peers.at(ep.ip).accepted = true;
    else state->peers.at(ep.ip).start_ice(state->relay.ip);
}

void PsyNet::release(const Endpoint& ep) {
    if (state && state->direct && state->peers.count(ep.ip)) state->peers.at(ep.ip).accepted = false;
}

PsyNet::Sent PsyNet::send(const Endpoint& ep, const Bytes& data, bool allow_relay) {
    if (!state || !state->peers.count(ep.ip)) return Sent::Direct;
    auto& link = state->peers.at(ep.ip);
    if (!link.ready) return Sent::Direct;
    if (state->direct) {
        state->route(link,'D',link.seal('G',data));
        return Sent::Direct;
    }
    if (!allow_relay && !link.direct()) return Sent::Held;
    auto packet = link.seal('G',data);
    if (link.direct() && juice_send(link.ice,reinterpret_cast<const char*>(packet.data()),packet.size())==0) return Sent::Direct;
    if (!allow_relay) return Sent::Held;
    state->route(link,'D',packet);
    return Sent::Relay;
}

bool PsyNet::is_direct(const Endpoint& ep) const {
    if (!state) return false;
    auto it = state->peers.find(ep.ip);
    return it != state->peers.end() && (state->direct || it->second.direct());
}

bool PsyNet::using_ice() const {
    if (state) for (auto& entry: state->peers) if (entry.second.direct()) return true;
    return false;
}

void PsyNet::tick() {
    if (!state) return;
    auto now = Clock::now();
    for (auto& [id,link]:state->peers) {
        if (!link.ready) continue;
        std::deque<Bytes> queue;
        {
            std::lock_guard guard(link.lock);
            queue.swap(link.inbox);
        }
        for (auto& packet:queue) state->receive(link,packet,true);
        if (!state->host && now >= link.next_ping) {
            state->route(link,'D',link.seal('P',{}));
            link.next_ping = now + 5s;
        }
        if (link.gathered && !link.acknowledged && now >= link.next_signal) {
            char sdp[JUICE_MAX_SDP_STRING_LEN]{};
            if (juice_get_local_description(link.ice,sdp,sizeof sdp)==0 && std::strlen(sdp)<1200)
                state->route(link,'D',link.seal('S',Bytes(sdp,sdp+std::strlen(sdp))));
            link.next_signal = now + 1s;
        }
        if (now >= link.next_probe && link.connected()) {
            auto packet = link.seal('P',{});
            juice_send(link.ice,reinterpret_cast<const char*>(packet.data()),packet.size());
            link.next_probe = now + 500ms;
        }
    }
    if (state->host) std::erase_if(state->peers,[now,direct=state->direct](const auto& item) {
        // Someone whose computer was busy for a while is still told that they lost their place
        return now-item.second.seen > (direct && item.second.accepted ? 180s : 30s);
    });
}

bool PsyNet::poll(ReceivedDatagram& out) {
    if (!state || state->incoming.empty()) return false;
    out = std::move(state->incoming.front());
    state->incoming.pop_front();
    return true;
}
} // namespace psycoop
