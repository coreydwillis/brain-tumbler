#include "net/network_manager.h"
#include "net/serializer.h"

#include <algorithm>

namespace psycoop {

namespace {

constexpr float kSnapshotPeriodSec = 1.0f / 30.0f;
constexpr float kHandshakeRetrySec = 0.5f;
constexpr std::uint8_t kGlobalSyncTableId = 0xFF;

} // namespace

bool CoopNetworkManager::start_host(std::uint16_t port, const std::string& display_name) {
    stop();
    if (!transport_.bind(port)) {
        return false;
    }

    role_ = NetworkRole::Host;
    connected_ = true;
    local_global_index_ = 0;
    local_name_ = display_name;

    auto& np = session_.network_players()[0];
    np.connected = true;
    np.global_index = 0;
    np.display_name = display_name;
    np.is_server_host = true;
    session_.recompute_area_hosts();
    return true;
}

bool CoopNetworkManager::start_client(const std::string& host_ip, std::uint16_t host_port, const std::string& display_name) {
    stop();
    if (!transport_.bind(0)) {
        return false;
    }

    role_ = NetworkRole::Client;
    connected_ = false;
    local_global_index_ = 0;
    local_name_ = display_name;
    host_endpoint_ = Endpoint{host_ip, host_port};
    handshake_retry_accum_ = 0.0f;

    send_handshake_hello();
    return true;
}

void CoopNetworkManager::stop() {
    transport_.close();
    role_ = NetworkRole::Disconnected;
    connected_ = false;
    last_local_level_.clear();
    spawned_puppets_.fill(false);
    for (auto& interp : interpolators_) {
        interp.reset();
    }
    session_ = CoopSession{};
}

void CoopNetworkManager::tick(EngineAdapter& adapter, float dt_seconds) {
    if (role_ == NetworkRole::Disconnected) {
        return;
    }

    // 1. Drain all incoming UDP datagrams
    ReceivedDatagram dgram;
    while (transport_.poll_receive(dgram)) {
        handle_datagram(dgram, adapter);
    }

    // 2. Retry handshake if client hasn't received welcome yet
    if (role_ == NetworkRole::Client && !connected_) {
        handshake_retry_accum_ += dt_seconds;
        if (handshake_retry_accum_ >= kHandshakeRetrySec) {
            handshake_retry_accum_ = 0.0f;
            send_handshake_hello();
        }
        return;
    }

    // 3. Check local level transitions
    const std::string current_level = adapter.get_current_level_code();
    if (current_level != last_local_level_) {
        last_local_level_ = current_level;
        session_.network_players()[local_global_index_].level_code = current_level;
        session_.recompute_area_hosts();
        send_level_change(current_level);
    }

    // 4. Send local 30 Hz PlayerState snapshot
    snapshot_accum_ += dt_seconds;
    if (snapshot_accum_ >= kSnapshotPeriodSec) {
        snapshot_accum_ = 0.0f;
        PlayerState local_state = adapter.read_local_player_state();
        local_state.local_index = 0;
        send_local_snapshot(local_state);
    }

    // 5. Replicate dirty SyncTable keys
    flush_dirty_sync_tables();

    // 6. Update or despawn remote puppets based on shared level_code
    const auto& players = session_.network_players();
    for (std::size_t i = 0; i < kMaxPlayers; ++i) {
        if (i == local_global_index_) {
            continue;
        }

        const bool same_level = players[i].connected &&
                                !last_local_level_.empty() &&
                                players[i].level_code == last_local_level_;

        if (same_level && interpolators_[i].has_state()) {
            PlayerState sampled = interpolators_[i].sample(dt_seconds);
            if (!spawned_puppets_[i]) {
                adapter.ensure_remote_puppet(static_cast<std::uint8_t>(i), sampled.character);
                spawned_puppets_[i] = true;
            }
            adapter.update_remote_puppet(static_cast<std::uint8_t>(i), sampled);
        } else if (spawned_puppets_[i]) {
            adapter.despawn_remote_puppet(static_cast<std::uint8_t>(i));
            spawned_puppets_[i] = false;
            interpolators_[i].reset();
        }
    }
}

void CoopNetworkManager::publish_saved_progression(const SavedProgression& delta) {
    merge_saved(saved_, delta);
    if (!connected_) {
        return;
    }

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::SavedDelta, local_global_index_, 0});
    w.write_saved(saved_);
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        broadcast_from_host(w.bytes());
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
}

void CoopNetworkManager::send_chat(const std::string& text) {
    if (!connected_ || text.empty()) {
        return;
    }

    chat_log_.push_back(ChatEntry{local_global_index_, local_name_, text});

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::ChatMessage, local_global_index_, 0});
    w.write_string(text);
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        broadcast_from_host(w.bytes());
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
}

void CoopNetworkManager::send_handshake_hello() {
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::HandshakeHello, 0, 0});
    w.write_string(local_name_);
    w.write_string(last_local_level_);
    w.finalize_header();
    transport_.send_to(host_endpoint_, w.bytes());
}

void CoopNetworkManager::send_level_change(const std::string& level_code) {
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::PlayerLevelChange, local_global_index_, 0});
    w.write_string(level_code);
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        broadcast_from_host(w.bytes());
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
}

void CoopNetworkManager::send_local_snapshot(const PlayerState& state) {
    if (last_local_level_.empty()) {
        return;
    }

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::PlayerSnapshot, local_global_index_, 0});
    w.write_player_state(state);
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        broadcast_same_level_from_host(w.bytes(), last_local_level_, local_global_index_);
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
}

void CoopNetworkManager::flush_dirty_sync_tables() {
    auto send_changes = [this](std::uint8_t table_id, const std::vector<SyncChange>& changes) {
        for (const auto& change : changes) {
            PacketWriter w;
            w.write_header(PacketHeader{0x5043, 1, PacketType::SyncTableDelta, local_global_index_, 0});
            w.write_u8(table_id);
            w.write_sync_change(change);
            w.finalize_header();

            if (role_ == NetworkRole::Host) {
                broadcast_from_host(w.bytes());
            } else if (role_ == NetworkRole::Client) {
                transport_.send_to(host_endpoint_, w.bytes());
            }
        }
    };

    send_changes(kGlobalSyncTableId, session_.global_sync_table().drain_dirty());
    send_changes(local_global_index_, session_.player_sync_table(local_global_index_).drain_dirty());
}

void CoopNetworkManager::broadcast_from_host(const std::vector<std::uint8_t>& bytes, std::uint8_t exclude_index) {
    const auto& players = session_.network_players();
    for (std::size_t i = 1; i < kMaxPlayers; ++i) {
        if (players[i].connected && i != exclude_index) {
            transport_.send_to(peer_endpoints_[i], bytes);
        }
    }
}

void CoopNetworkManager::broadcast_same_level_from_host(const std::vector<std::uint8_t>& bytes,
                                                        const std::string& level_code,
                                                        std::uint8_t exclude_index) {
    const auto& players = session_.network_players();
    for (std::size_t i = 1; i < kMaxPlayers; ++i) {
        if (players[i].connected && i != exclude_index && players[i].level_code == level_code) {
            transport_.send_to(peer_endpoints_[i], bytes);
        }
    }
}

void CoopNetworkManager::merge_saved(SavedProgression& dst, const SavedProgression& src) {
    dst.unlocked_powers |= src.unlocked_powers;
    dst.unlocked_minds_mask |= src.unlocked_minds_mask;
    dst.psi_rank = std::max(dst.psi_rank, src.psi_rank);
    dst.arrowheads = std::max(dst.arrowheads, src.arrowheads);
}

void CoopNetworkManager::handle_datagram(const ReceivedDatagram& dgram, EngineAdapter& adapter) {
    PacketReader r(dgram.payload.data(), dgram.payload.size());
    PacketHeader hdr = r.read_header();
    if (!r.ok()) {
        return;
    }

    auto& players = session_.network_players();

    switch (hdr.type) {
        case PacketType::HandshakeHello: {
            if (role_ != NetworkRole::Host) {
                return;
            }
            const std::string name = r.read_string();
            const std::string level = r.read_string();
            if (!r.ok()) return;

            // Reuse existing slot if same endpoint retries handshake
            std::uint8_t assigned = 0xFF;
            for (std::uint8_t i = 1; i < kMaxPlayers; ++i) {
                if (players[i].connected && peer_endpoints_[i] == dgram.from) {
                    assigned = i;
                    break;
                }
            }
            if (assigned == 0xFF) {
                for (std::uint8_t i = 1; i < kMaxPlayers; ++i) {
                    if (!players[i].connected) {
                        assigned = i;
                        break;
                    }
                }
            }
            if (assigned == 0xFF) {
                return; // Lobby full
            }

            players[assigned].connected = true;
            players[assigned].global_index = assigned;
            players[assigned].display_name = name;
            players[assigned].level_code = level;
            players[assigned].is_server_host = false;
            peer_endpoints_[assigned] = dgram.from;
            session_.recompute_area_hosts();

            // Send HandshakeWelcome with full roster + SavedProgression to all connected clients
            for (std::uint8_t target = 1; target < kMaxPlayers; ++target) {
                if (!players[target].connected) continue;
                PacketWriter w;
                w.write_header(PacketHeader{0x5043, 1, PacketType::HandshakeWelcome, 0, 0});
                w.write_u8(target);
                w.write_saved(saved_);
                std::uint8_t count = 0;
                for (const auto& p : players) {
                    if (p.connected) ++count;
                }
                w.write_u8(count);
                for (const auto& p : players) {
                    if (!p.connected) continue;
                    w.write_u8(p.global_index);
                    w.write_bool(p.is_server_host);
                    w.write_string(p.display_name);
                    w.write_string(p.level_code);
                }
                w.finalize_header();
                transport_.send_to(peer_endpoints_[target], w.bytes());
            }
            break;
        }

        case PacketType::HandshakeWelcome: {
            if (role_ != NetworkRole::Client) {
                return;
            }
            const std::uint8_t assigned = r.read_u8();
            const SavedProgression host_saved = r.read_saved();
            const std::uint8_t count = r.read_u8();
            if (!r.ok() || assigned >= kMaxPlayers) return;

            local_global_index_ = assigned;
            connected_ = true;
            merge_saved(saved_, host_saved);
            adapter.apply_saved_progression(saved_);

            for (auto& p : players) {
                p.connected = false;
            }
            for (std::uint8_t k = 0; k < count; ++k) {
                const std::uint8_t idx = r.read_u8();
                const bool is_host = r.read_bool();
                const std::string name = r.read_string();
                const std::string level = r.read_string();
                if (!r.ok() || idx >= kMaxPlayers) return;
                players[idx].connected = true;
                players[idx].global_index = idx;
                players[idx].is_server_host = is_host;
                players[idx].display_name = name;
                players[idx].level_code = level;
            }
            session_.recompute_area_hosts();
            break;
        }

        case PacketType::PlayerLevelChange: {
            const std::string level = r.read_string();
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            players[hdr.sender_global_index].level_code = level;
            session_.recompute_area_hosts();

            if (role_ == NetworkRole::Host) {
                broadcast_from_host(dgram.payload, hdr.sender_global_index);
            }
            break;
        }

        case PacketType::PlayerSnapshot: {
            const PlayerState state = r.read_player_state();
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            if (hdr.sender_global_index != local_global_index_) {
                interpolators_[hdr.sender_global_index].push_snapshot(state);
            }
            if (role_ == NetworkRole::Host) {
                const std::string& sender_level = players[hdr.sender_global_index].level_code;
                if (!sender_level.empty()) {
                    broadcast_same_level_from_host(dgram.payload, sender_level, hdr.sender_global_index);
                }
            }
            break;
        }

        case PacketType::SavedDelta: {
            const SavedProgression incoming = r.read_saved();
            if (!r.ok()) return;
            merge_saved(saved_, incoming);
            adapter.apply_saved_progression(saved_);
            if (role_ == NetworkRole::Host) {
                broadcast_from_host(dgram.payload, hdr.sender_global_index);
            }
            break;
        }

        case PacketType::SyncTableDelta: {
            const std::uint8_t table_id = r.read_u8();
            const SyncChange change = r.read_sync_change();
            if (!r.ok()) return;

            if (table_id == kGlobalSyncTableId) {
                session_.global_sync_table().apply_remote(change);
            } else if (table_id < kMaxPlayers) {
                session_.player_sync_table(table_id).apply_remote(change);
            }

            if (role_ == NetworkRole::Host) {
                broadcast_from_host(dgram.payload, hdr.sender_global_index);
            }
            break;
        }

        case PacketType::ChatMessage: {
            const std::string text = r.read_string();
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            const std::string sender_name = players[hdr.sender_global_index].display_name;
            chat_log_.push_back(ChatEntry{hdr.sender_global_index, sender_name, text});
            if (role_ == NetworkRole::Host) {
                broadcast_from_host(dgram.payload, hdr.sender_global_index);
            }
            break;
        }

        default:
            break;
    }
}

} // namespace psycoop
