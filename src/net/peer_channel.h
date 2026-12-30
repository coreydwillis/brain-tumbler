#pragma once

// Bundled, reliable delivery between two games (docs/networking.md).
//
// UDP loses packets, and the relay drops anything over its per-address packet limit. A channel
// queues everything meant for one peer and sends it in as few datagrams as possible:
// - Messages that must arrive (chat, world events, sync tables, level changes...) are numbered,
//   acknowledged, sent again until they arrive, and delivered once and in order.
// - Player and NPC positions are sent once. A newer position replaces one still waiting.
//
// A channel is only used when both games say they support it in the handshake, so older versions
// keep getting plain packets. The code here does no I/O: the network manager moves the bytes.

#include "net/packet.h"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <utility>
#include <vector>

namespace psycoop {

// Feature bits in the handshake. Bits a game doesn't know are ignored.
inline constexpr std::uint8_t kNetFeatureChannel = 1u << 0;
inline constexpr std::uint8_t kNetFeatureModeStoryTransfer = 1u << 1;

class PeerChannel {
public:
    using Bytes = std::vector<std::uint8_t>;

    static constexpr std::size_t kMaxBundleBytes = 1200;      // stays under a normal MTU once encrypted
    static constexpr std::size_t kMaxMessageBytes = 2000;     // the relay's packet limit, less overhead
    static constexpr std::uint32_t kWindow = 128;             // unacknowledged messages in flight
    static constexpr std::size_t kMaxQueued = 6000;
    static constexpr std::size_t kMaxUnreliable = 48;
    static constexpr double kFlushPeriod = 1.0 / 30.0;

    // `epoch` identifies one connection (the client's nonce), so packets left over from an
    // earlier connection are never mixed in.
    void reset(std::uint32_t epoch = 0) {
        *this = PeerChannel{};
        epoch_ = epoch;
    }
    bool active() const { return epoch_ != 0; }
    std::uint32_t epoch() const { return epoch_; }
    bool overflowed() const { return overflowed_; }
    std::size_t unacknowledged() const { return queue_.size(); }

    // Hello, Welcome and Reject set up the channel, so they never depend on it. A Welcome that
    // updates the roster of a player already connected does go through it.
    static bool is_reliable(PacketType type) {
        return type != PacketType::KeepAlive && type != PacketType::PlayerSnapshot &&
               type != PacketType::NpcStateBatch;
    }

    void queue(const Bytes& packet) {
        if (!active() || packet.size() < 7 || packet.size() > kMaxMessageBytes) return;
        const auto type = static_cast<PacketType>(packet[3]);
        if (is_reliable(type)) {
            if (queue_.size() >= kMaxQueued) {
                overflowed_ = true;
                return;
            }
            queue_.push_back(Outgoing{next_seq_++, packet});
            return;
        }
        if (type == PacketType::PlayerSnapshot) {
            for (auto& waiting : unreliable_) {
                if (waiting[3] == packet[3] && waiting[4] == packet[4]) {
                    waiting = packet;   // keeps its place, so everyone gets a turn when bandwidth is short
                    return;
                }
            }
        }
        if (unreliable_.size() >= kMaxUnreliable) unreliable_.pop_front();
        unreliable_.push_back(packet);
    }

    bool flush_due(double now) const { return active() && now - last_flush_ >= kFlushPeriod - 0.002; }
    void flushed(double now) { last_flush_ = now; }

    // Builds the next datagram, or returns nothing when there is nothing to send yet.
    Bytes build(double now, std::uint8_t sender, double rtt) {
        if (!active()) return {};
        const double first_wait = std::clamp(rtt * 1.5 + 0.08, 0.15, 1.0);
        Bytes out(kHeaderBytes);
        if (ack_due_) {
            out.push_back(kAck);
            put(out, recv_next_ - 1, 4);
            std::uint64_t low = 0, high = 0;
            for (const auto& [seq, _] : early_) {
                const std::uint32_t bit = seq - recv_next_;
                if (bit < 64) low |= std::uint64_t{1} << bit;
                else if (bit < 128) high |= std::uint64_t{1} << (bit - 64);
            }
            put(out, low, 8);
            put(out, high, 8);
            ack_due_ = false;
        }
        const std::uint32_t limit = queue_.empty() ? 0 : queue_.front().seq + kWindow;
        for (auto& msg : queue_) {
            if (msg.seq >= limit) break;
            if (msg.acked) continue;
            if (msg.tries > 0) {
                const double wait = std::min(first_wait * static_cast<double>(1u << std::min(msg.tries - 1, 3)), 2.0);
                if (now - msg.sent_at < wait) continue;
            }
            if (!fits(out, msg.data.size() + 7)) break;
            out.push_back(kReliable);
            put(out, msg.seq, 4);
            put(out, msg.data.size(), 2);
            out.insert(out.end(), msg.data.begin(), msg.data.end());
            msg.sent_at = now;
            ++msg.tries;
            highest_sent_ = std::max(highest_sent_, msg.seq);
        }
        while (!unreliable_.empty() && fits(out, unreliable_.front().size() + 3)) {
            const Bytes& data = unreliable_.front();
            out.push_back(kUnreliable);
            put(out, data.size(), 2);
            out.insert(out.end(), data.begin(), data.end());
            unreliable_.pop_front();
        }
        if (out.size() == kHeaderBytes) return {};
        Bytes head;
        put(head, 0x5043, 2);
        head.push_back(kPacketFormat);
        head.push_back(static_cast<std::uint8_t>(PacketType::Bundle));
        head.push_back(sender);
        put(head, out.size() - 7, 2);
        put(head, epoch_, 4);
        std::copy(head.begin(), head.end(), out.begin());
        return out;
    }

    // Reads a bundle's payload (after the 7-byte header) and returns the messages to handle now.
    std::vector<Bytes> receive(const std::uint8_t* data, std::size_t size) {
        std::vector<Bytes> ready;
        std::size_t pos = 0;
        std::uint64_t v = 0;
        auto get = [&](int bytes) {
            if (size - pos < static_cast<std::size_t>(bytes)) return false;
            v = 0;
            for (int i = 0; i < bytes; ++i) v |= static_cast<std::uint64_t>(data[pos++]) << (8 * i);
            return true;
        };
        if (!active() || !get(4) || v != epoch_) return ready;
        while (pos < size) {
            const std::uint8_t kind = data[pos++];
            if (kind == kAck) {
                if (!get(4)) break;
                const auto upto = static_cast<std::uint32_t>(v);
                if (!get(8)) break;
                const std::uint64_t low = v;
                if (!get(8)) break;
                acknowledge(upto, low, v);
                continue;
            }
            std::uint32_t seq = 0;
            if (kind == kReliable) {
                if (!get(4)) break;
                seq = static_cast<std::uint32_t>(v);
            } else if (kind != kUnreliable) {
                break;
            }
            if (!get(2) || v < 7 || v > kMaxMessageBytes || size - pos < v) break;
            Bytes msg(data + pos, data + pos + v);
            pos += static_cast<std::size_t>(v);
            if (msg[3] == static_cast<std::uint8_t>(PacketType::Bundle)) continue;   // never nested
            if (kind == kUnreliable) {
                ready.push_back(std::move(msg));
                continue;
            }
            ack_due_ = true;
            if (seq < recv_next_ || seq - recv_next_ >= kWindow) continue;
            if (seq != recv_next_) {
                early_.emplace(seq, std::move(msg));
                continue;
            }
            ready.push_back(std::move(msg));
            ++recv_next_;
            for (auto it = early_.begin(); it != early_.end() && it->first == recv_next_; it = early_.erase(it)) {
                ready.push_back(std::move(it->second));
                ++recv_next_;
            }
        }
        return ready;
    }

private:
    static constexpr std::size_t kHeaderBytes = 11;   // packet header + epoch
    static constexpr std::uint8_t kUnreliable = 0;
    static constexpr std::uint8_t kReliable = 1;
    static constexpr std::uint8_t kAck = 2;

    struct Outgoing {
        std::uint32_t seq = 0;
        Bytes data;
        double sent_at = 0.0;
        int tries = 0;
        bool acked = false;
    };

    static void put(Bytes& out, std::uint64_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    }

    // A message too big to share a datagram still gets one to itself.
    static bool fits(const Bytes& out, std::size_t extra) {
        return out.size() + extra <= kMaxBundleBytes || out.size() <= kHeaderBytes;
    }

    void acknowledge(std::uint32_t upto, std::uint64_t low, std::uint64_t high) {
        if (upto > highest_sent_) return;   // nobody can have received what was never sent
        for (auto& msg : queue_) {
            if (msg.tries == 0) break;   // the peer can't have what was never sent
            if (msg.seq <= upto) {
                msg.acked = true;
                continue;
            }
            const std::uint32_t bit = msg.seq - upto - 1;
            if (bit >= 128) break;
            if ((bit < 64 ? low >> bit : high >> (bit - 64)) & 1u) msg.acked = true;
        }
        while (!queue_.empty() && queue_.front().acked) queue_.pop_front();
    }

    std::uint32_t epoch_ = 0;
    std::uint32_t next_seq_ = 1;
    std::uint32_t highest_sent_ = 0;
    std::uint32_t recv_next_ = 1;
    bool ack_due_ = false;
    bool overflowed_ = false;
    double last_flush_ = -1.0;
    std::deque<Outgoing> queue_;
    std::deque<Bytes> unreliable_;
    std::map<std::uint32_t, Bytes> early_;
};

} // namespace psycoop
