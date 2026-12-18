#include "net/network_manager.h"
#include "mods/character_registry.h"
#include "net/serializer.h"

#include <algorithm>
#include <cmath>

namespace psycoop {

namespace {

constexpr float kSnapshotPeriodSec = 1.0f / 30.0f;
constexpr float kKeepAlivePeriodSec = 1.0f;
constexpr float kLanBeaconPeriodSec = 1.5f;
constexpr float kHandshakeRetrySec = 0.5f;
constexpr std::uint8_t kGlobalSyncTableId = 0xFF;
constexpr std::size_t kMaxChatLogEntries = 200;

std::string sanitize_printable_text(const std::string& in, std::size_t max_len) {
    std::string out;
    out.reserve(std::min(in.size(), max_len));
    for (unsigned char c : in) {
        if (out.size() >= max_len) break;
        if (c < 0x20 || c == 0x7F) continue;
        out.push_back(static_cast<char>(c));
    }
    return out;
}

bool is_safe_level_name(const std::string& level) {
    if (level.empty() || level.size() > 16) return false;
    for (unsigned char c : level) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

bool is_finite_vec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool is_intro_or_menu_level(const std::string& level_code) {
    if (level_code.empty()) return false; // Wait until MainMenu/level is actually active (never interrupt boot/loading)
    std::string u = level_code;
    for (char& c : u) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return u == "MAINMENU" || u == "ST00" || u == "ST01" || u == "TITLE" ||
           u == "START" || u == "MENU" || u == "DEMO" || u.rfind("ST", 0) == 0;
}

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
    np.character = local_character_;
    np.is_server_host = true;
    session_.recompute_area_hosts();
    session_.global_sync_table().set("gamemode", gamemode_);
    session_.global_sync_table().set("keep_cutscenes", keep_cutscenes_);
    if (lan_broadcast_enabled_) {
        lan_discovery_.open_broadcaster();
        lan_beacon_accum_ = kLanBeaconPeriodSec; // Broadcast immediately on first tick
    }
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
    if (connected_ && role_ == NetworkRole::Client) {
        PacketWriter w;
        w.write_header(PacketHeader{0x5043, 1, PacketType::PeerDisconnect, local_global_index_, 0});
        w.write_u8(local_global_index_);
        w.finalize_header();
        transport_.send_to(host_endpoint_, w.bytes());
    }

    transport_.close();
    lan_discovery_.close();
    entity_store_.clear();
    world_events_.clear();
    role_ = NetworkRole::Disconnected;
    connected_ = false;
    intro_warp_sent_ = false;
    status_announced_ = false;
    local_character_applied_ = false;
    intro_retry_accum_ = 0.0f;
    client_join_wait_sec_ = 0.0f;
    last_local_level_.clear();
    elapsed_sec_ = 0.0f;
    snapshot_accum_ = 0.0f;
    progression_poll_accum_ = 0.0f;
    keepalive_accum_ = 0.0f;
    lan_beacon_accum_ = 0.0f;
    pending_local_hud_.clear();
    spawned_puppets_.fill(false);
    peer_last_heard_sec_.fill(0.0f);
    for (auto& interp : interpolators_) {
        interp.reset();
    }
    session_ = CoopSession{};
}

void CoopNetworkManager::tick(EngineAdapter& adapter, float dt_seconds) {
    if (role_ == NetworkRole::Disconnected) {
        return;
    }

    elapsed_sec_ += std::max(0.0f, dt_seconds);

    // 1. Drain all incoming UDP datagrams and flush local queued HUD chat announcements
    if (!pending_local_hud_.empty()) {
        for (const auto& msg : pending_local_hud_) {
            adapter.show_hud_message(msg);
        }
        pending_local_hud_.clear();
    }
    ReceivedDatagram dgram;
    while (transport_.poll_receive(dgram)) {
        handle_datagram(dgram, adapter);
    }

    // 1b. Announce local networking status once the game's Lua VM / HUD is active.
    // Sync keep_cutscenes BEFORE get_current_level_code() so open-world cutscene hooks
    // never fire on frame 1 when Story Co-op (keep_cutscenes = true) is selected.
    const bool lua_ready = adapter.is_lua_ready();
    if (!status_announced_ && lua_ready) {
        status_announced_ = true;
        adapter.set_cutscenes_enabled(keep_cutscenes_);
        if (role_ == NetworkRole::Host) {
            adapter.show_hud_message("[psycoopdx] Hosting on UDP " + std::to_string(transport_.local_port()) + " as " + local_name_);
        } else if (role_ == NetworkRole::Client && !connected_) {
            adapter.show_hud_message("[psycoopdx] Connecting to " + host_endpoint_.ip + ":" + std::to_string(host_endpoint_.port) + "...");
        }
    }
    // Keep Client's cutscene rule synchronized with Host's GlobalSyncTable["keep_cutscenes"]
    if (role_ == NetworkRole::Client && connected_) {
        if (auto kc = session_.global_sync_table().get("keep_cutscenes");
            kc && std::holds_alternative<bool>(*kc)) {
            const bool host_keep = std::get<bool>(*kc);
            if (host_keep != keep_cutscenes_) {
                keep_cutscenes_ = host_keep;
                if (lua_ready) {
                    adapter.set_cutscenes_enabled(keep_cutscenes_);
                }
            }
        }
    }
    const std::string current_level = lua_ready ? adapter.get_current_level_code() : std::string{};

    // 1c. Skip main menu and drop straight into the shared world.
    // Wait until Psychonauts actually finishes StartUp() and loads the menu level (e.g. STMU)
    // before calling Global:prepareNewGame() + LoadNewLevel(start_level_), so the engine's own
    // boot transition into STMU never overwrites our warp.
    // Clients wait briefly (up to 2.5s) for HandshakeWelcome so they warp straight into Host's active level.
    if (skip_intro_ && lua_ready && is_intro_or_menu_level(current_level)) {
        const bool waiting_for_host_level =
            (role_ == NetworkRole::Client && !connected_ && client_join_wait_sec_ < 2.5f);
        if (waiting_for_host_level) {
            client_join_wait_sec_ += std::max(0.0f, dt_seconds);
        } else if (!intro_warp_sent_) {
            intro_warp_sent_ = true;
            intro_retry_accum_ = 0.0f;
            adapter.show_hud_message("[psycoopdx] Loading " + start_level_ + "...");
            adapter.warp_to_level(start_level_);
        } else {
            intro_retry_accum_ += dt_seconds;
            if (intro_retry_accum_ >= 3.0f) {
                intro_retry_accum_ = 0.0f;
                adapter.warp_to_level(start_level_);
            }
        }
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

    // 3. Periodic heartbeat + host-side peer timeout eviction + client-side host loss detection
    keepalive_accum_ += dt_seconds;
    if (keepalive_accum_ >= kKeepAlivePeriodSec) {
        keepalive_accum_ = 0.0f;
        send_keepalive();
    }
    if (role_ == NetworkRole::Client && connected_) {
        if ((elapsed_sec_ - peer_last_heard_sec_[0]) >= peer_timeout_sec_) {
            for (std::size_t i = 0; i < kMaxPlayers; ++i) {
                if (spawned_puppets_[i]) {
                    adapter.despawn_remote_puppet(static_cast<std::uint8_t>(i));
                    spawned_puppets_[i] = false;
                }
                interpolators_[i].reset();
            }
            for (auto& p : session_.network_players()) {
                p.connected = false;
                p.is_area_host = false;
            }
            connected_ = false;
            handshake_retry_accum_ = 0.0f;
            adapter.show_hud_message("[psycoopdx] Lost connection to host - reconnecting...");
            send_handshake_hello();
            return;
        }
    }
    if (role_ == NetworkRole::Host) {
        check_peer_timeouts(adapter);
        if (lan_broadcast_enabled_) {
            lan_beacon_accum_ += dt_seconds;
            if (lan_beacon_accum_ >= kLanBeaconPeriodSec) {
                lan_beacon_accum_ = 0.0f;
                DiscoveredLobby beacon;
                beacon.game_port = transport_.local_port();
                beacon.host_name = local_name_;
                beacon.host_level = last_local_level_.empty() ? "MENU" : last_local_level_;
                beacon.max_players = static_cast<std::uint8_t>(kMaxPlayers);
                std::uint8_t count = 0;
                for (const auto& p : session_.network_players()) {
                    if (p.connected) ++count;
                }
                beacon.player_count = count;
                if (auto gm = session_.global_sync_table().get("gamemode");
                    gm && std::holds_alternative<std::string>(*gm)) {
                    beacon.gamemode = std::get<std::string>(*gm);
                } else {
                    beacon.gamemode = "coop";
                }
                lan_discovery_.broadcast_lobby(beacon);
            }
        }
    }

    // 4. Check local level transitions
    if (current_level != last_local_level_) {
        // Despawn all puppets from the previous level before updating level_code
        for (std::size_t i = 0; i < kMaxPlayers; ++i) {
            if (spawned_puppets_[i]) {
                adapter.despawn_remote_puppet(static_cast<std::uint8_t>(i));
                spawned_puppets_[i] = false;
                interpolators_[i].reset();
            }
        }
        last_local_level_ = current_level;
        local_character_applied_ = false;
        if (lua_ready) {
            adapter.set_cutscenes_enabled(keep_cutscenes_);
        }
        session_.network_players()[local_global_index_].level_code = current_level;
        session_.recompute_area_hosts();
        send_level_change(current_level);

        // Apply any collectibles & world events already recorded for this session/level
        if (lua_ready && !current_level.empty() && !is_intro_or_menu_level(current_level)) {
            if (role_ == NetworkRole::Host && current_level.size() >= 2 && is_safe_level_name(current_level)) {
                adapter.execute_game_lua("__psycoop_snapshot_level_saved('" + current_level.substr(0, 2) + "')");
            }
            for (const auto& ent : entity_store_.list_for_level(current_level)) {
                if ((ent.flags & kEntityCollected) && !ent.entity_name.empty()) {
                    adapter.mark_remote_entity_collected(ent.entity_name);
                }
            }
            for (const auto& kv : world_events_) {
                const WorldEvent& ev = kv.second;
                if (ev.kind != WorldEventKind::EntityMessage || ev.scope == current_level) {
                    adapter.apply_remote_world_event(ev);
                }
            }
        }
    }

    // 4b. Drain any collectibles & world events (Global:save, goals, doors/switches/enemies)
    if (lua_ready && !last_local_level_.empty() && !is_intro_or_menu_level(last_local_level_)) {
        for (const auto& name : adapter.drain_local_collected_entities()) {
            publish_collected_entity(last_local_level_, name);
        }
        for (const auto& ev : adapter.drain_local_world_events()) {
            publish_world_event(ev);
        }
    }

    if (lua_ready && !last_local_level_.empty() && !is_intro_or_menu_level(last_local_level_) && !local_character_applied_) {
        bool applied = true;
        if (local_character_ != CharacterId::Raz) {
            applied = adapter.set_local_character(local_character_);
        }
        if (applied) {
            local_character_applied_ = true;
            if (local_global_index_ > 0) {
                adapter.execute_game_lua("__psycoop_apply_spawn_offset(" + std::to_string(local_global_index_) + ")");
            }
        }
    }

    // 5. Send local 30 Hz PlayerState snapshot
    snapshot_accum_ += dt_seconds;
    if (snapshot_accum_ >= kSnapshotPeriodSec) {
        snapshot_accum_ = 0.0f;
        PlayerState local_state = adapter.read_local_player_state();
        local_state.local_index = 0;
        local_state.character = local_character_;
        latest_states_[local_global_index_] = local_state;
        send_local_snapshot(local_state);
    }

    // 5b. Poll local SavedProgression at 2 Hz and publish any newly unlocked powers/rank/arrowheads
    if (lua_ready && !last_local_level_.empty() && !is_intro_or_menu_level(last_local_level_)) {
        progression_poll_accum_ += dt_seconds;
        if (progression_poll_accum_ >= 0.5f) {
            progression_poll_accum_ = 0.0f;
            const SavedProgression local_prog = adapter.read_local_saved_progression();
            const bool has_new =
                ((local_prog.unlocked_powers & ~saved_.unlocked_powers) != 0) ||
                (local_prog.psi_rank > saved_.psi_rank) ||
                (local_prog.arrowheads > saved_.arrowheads);
            if (has_new) {
                publish_saved_progression(local_prog);
            }
        }
    }

    // 6. Replicate dirty SyncTable keys
    flush_dirty_sync_tables();

    // 7. Update or despawn remote puppets based on shared level_code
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
            sampled.character = players[i].character;
            latest_states_[i] = sampled;
            if (spawned_puppets_[i] && spawned_puppet_chars_[i] != sampled.character) {
                adapter.despawn_remote_puppet(static_cast<std::uint8_t>(i));
                spawned_puppets_[i] = false;
            }
            if (!spawned_puppets_[i]) {
                spawned_puppets_[i] = adapter.ensure_remote_puppet(static_cast<std::uint8_t>(i), sampled.character);
                if (spawned_puppets_[i]) {
                    spawned_puppet_chars_[i] = sampled.character;
                    adapter.set_remote_puppet_name(static_cast<std::uint8_t>(i), players[i].display_name);
                }
            }
            if (spawned_puppets_[i]) {
                adapter.update_remote_puppet(static_cast<std::uint8_t>(i), sampled);
            }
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

bool CoopNetworkManager::publish_entity_state(const EntityState& state) {
    if (!connected_) return false;
    // Enforce Area-Host authority: only the Area Host of state.level_code may publish updates
    const auto& me = session_.network_players()[local_global_index_];
    if (!me.is_area_host || me.level_code != state.level_code) {
        return false;
    }

    if (!entity_store_.apply(state)) {
        return false;
    }

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::EntitySnapshot, local_global_index_, 0});
    w.write_entity_state(state);
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        broadcast_same_level_from_host(w.bytes(), state.level_code, local_global_index_);
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
    return true;
}

bool CoopNetworkManager::publish_collected_entity(const std::string& level_code, const std::string& entity_name) {
    if (!connected_ || level_code.empty() || entity_name.empty()) return false;

    const std::uint32_t eid = hash_entity_name(entity_name);
    const EntityState* existing = entity_store_.find(level_code, eid);
    if (existing && (existing->flags & kEntityCollected)) {
        return false; // Already collected and synced
    }

    EntityState state{};
    state.entity_id = eid;
    state.level_code = level_code;
    state.flags = kEntityCollected;
    state.revision = existing ? (existing->revision + 1) : 1;
    state.entity_name = entity_name;

    if (!entity_store_.apply(state)) {
        return false;
    }

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::EntitySnapshot, local_global_index_, 0});
    w.write_entity_state(state);
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        pending_collected_records_.push_back(CollectedRecord{local_global_index_, level_code, entity_name});
        broadcast_same_level_from_host(w.bytes(), level_code, local_global_index_);
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
    return true;
}

void CoopNetworkManager::set_local_character(CharacterId character, EngineAdapter* adapter) {
    local_character_ = character;
    session_.network_players()[local_global_index_].character = character;
    if (adapter) {
        adapter->set_local_character(character);
    }
    if (!connected_) {
        return;
    }

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::PlayerCharacter, local_global_index_, 0});
    w.write_u16(static_cast<std::uint16_t>(character));
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        broadcast_from_host(w.bytes());
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
}

CharacterId CoopNetworkManager::cycle_local_character(EngineAdapter& adapter) {
    const auto& all = CharacterRegistry::builtins();
    std::size_t idx = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i].id == local_character_) {
            idx = (i + 1) % all.size();
            break;
        }
    }
    const auto& next = all[idx];
    set_local_character(next.id, &adapter);
    adapter.play_sound_cue("MenuPopup");
    adapter.show_hud_message("[psycoopdx] Character: " + next.display_name + " (F6 to cycle)");
    return next.id;
}

bool CoopNetworkManager::teleport_to_teammate(EngineAdapter& adapter) {
    if (!connected_) {
        adapter.show_hud_message("[psycoopdx] Not connected to a lobby yet.");
        return false;
    }
    const auto& players = session_.network_players();
    std::uint8_t target = 0xFF;
    if (local_global_index_ != 0 && players[0].connected) {
        target = 0;
    } else {
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            if (i != local_global_index_ && players[i].connected) {
                target = i;
                break;
            }
        }
    }
    if (target == 0xFF) {
        adapter.show_hud_message("[psycoopdx] No teammates connected to teleport to.");
        return false;
    }

    const auto& tp = players[target];
    if (!tp.level_code.empty() && tp.level_code != last_local_level_ && !is_intro_or_menu_level(tp.level_code)) {
        adapter.play_sound_cue("CensorPortalSwoosh");
        adapter.show_hud_message("[psycoopdx] Warping to " + tp.display_name + " in " + tp.level_code + "...");
        adapter.warp_to_level(tp.level_code);
        return true;
    }

    if (interpolators_[target].has_state()) {
        Vec3 dest = latest_states_[target].position;
        dest.x += 160.0f;
        dest.y += 25.0f;
        adapter.teleport_local_player(dest);
        adapter.play_sound_cue("CensorPortalSwoosh");
        adapter.show_hud_message("[psycoopdx] Teleported to " + tp.display_name + "!");
        return true;
    }

    adapter.show_hud_message("[psycoopdx] Waiting for " + tp.display_name + "'s position...");
    return false;
}

bool CoopNetworkManager::summon_all_to_local_level(EngineAdapter& adapter) {
    if (role_ != NetworkRole::Host) {
        adapter.show_hud_message("[psycoopdx] Only the Host can summon everyone (use F7 to warp to Host).");
        return false;
    }
    if (last_local_level_.empty() || is_intro_or_menu_level(last_local_level_)) {
        return false;
    }
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::WarpCommand, local_global_index_, 0});
    w.write_string(last_local_level_);
    w.finalize_header();
    broadcast_from_host(w.bytes());
    adapter.play_sound_cue("CensorPortalSwoosh");
    adapter.show_hud_message("[psycoopdx] Summoning all players to " + last_local_level_ + "!");
    return true;
}

void CoopNetworkManager::broadcast_warp(const std::string& level_code, EngineAdapter* adapter) {
    if (role_ != NetworkRole::Host || level_code.empty()) {
        return;
    }
    if (adapter) {
        adapter->warp_to_level(level_code);
    }

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::WarpCommand, local_global_index_, 0});
    w.write_string(level_code);
    w.finalize_header();
    broadcast_from_host(w.bytes());
}

void CoopNetworkManager::send_chat(const std::string& text) {
    if (!connected_ || text.empty()) {
        return;
    }

    chat_log_.push_back(ChatEntry{local_global_index_, local_name_, text});
    pending_local_hud_.push_back("[" + local_name_ + "] " + text);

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
    w.write_u16(static_cast<std::uint16_t>(local_character_));
    w.finalize_header();
    transport_.send_to(host_endpoint_, w.bytes());
}

void CoopNetworkManager::send_keepalive() {
    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::KeepAlive, local_global_index_, 0});
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        broadcast_from_host(w.bytes());
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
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

void CoopNetworkManager::send_sync_snapshot_to_peer(std::uint8_t target_index) {
    auto send_table = [this, target_index](std::uint8_t table_id, const SyncTable& table) {
        for (const auto& change : table.snapshot_all()) {
            PacketWriter w;
            w.write_header(PacketHeader{0x5043, 1, PacketType::SyncTableDelta, 0, 0});
            w.write_u8(table_id);
            w.write_sync_change(change);
            w.finalize_header();
            transport_.send_to(peer_endpoints_[target_index], w.bytes());
        }
    };

    send_table(kGlobalSyncTableId, session_.global_sync_table());
    const auto& players = session_.network_players();
    for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
        if (players[i].connected) {
            send_table(i, session_.player_sync_table(i));
        }
    }
}

std::string CoopNetworkManager::world_event_dedup_key(const WorldEvent& ev) {
    switch (ev.kind) {
        case WorldEventKind::SavedVar:
            return "S:" + ev.scope + ":" + ev.key;
        case WorldEventKind::GoalActivate:
        case WorldEventKind::GoalDeactivate:
            return "G:" + ev.key;
        case WorldEventKind::EntityMessage:
            return "M:" + ev.scope + ":" + ev.key + ":" + ev.value;
    }
    return "U:" + ev.scope + ":" + ev.key;
}

bool CoopNetworkManager::sanitize_world_event(WorldEvent& ev) {
    const std::uint8_t k = static_cast<std::uint8_t>(ev.kind);
    if (k < static_cast<std::uint8_t>(WorldEventKind::SavedVar) ||
        k > static_cast<std::uint8_t>(WorldEventKind::EntityMessage)) {
        return false;
    }
    ev.scope = sanitize_printable_text(ev.scope, 32);
    ev.key = sanitize_printable_text(ev.key, 96);
    ev.value = sanitize_printable_text(ev.value, 128);
    if (ev.key.empty()) return false;
    if (ev.kind == WorldEventKind::EntityMessage && (ev.scope.empty() || ev.value.empty())) {
        return false;
    }
    return true;
}

bool CoopNetworkManager::publish_world_event(const WorldEvent& raw_ev) {
    constexpr std::size_t kMaxWorldEvents = 1024;
    WorldEvent ev = raw_ev;
    if (!sanitize_world_event(ev)) {
        return false;
    }
    const std::string dkey = world_event_dedup_key(ev);
    auto it = world_events_.find(dkey);
    if (it != world_events_.end() &&
        it->second.kind == ev.kind &&
        it->second.scope == ev.scope &&
        it->second.key == ev.key &&
        it->second.value == ev.value &&
        it->second.is_number == ev.is_number) {
        return false;
    }
    if (it == world_events_.end() && world_events_.size() >= kMaxWorldEvents) {
        return false;
    }
    world_events_[dkey] = ev;
    if (role_ == NetworkRole::Host) {
        session_.global_sync_table().set("coopEvents", static_cast<std::int64_t>(world_events_.size()));
    }

    if (!connected_) {
        return true;
    }

    PacketWriter w;
    w.write_header(PacketHeader{0x5043, 1, PacketType::WorldEvent, local_global_index_, 0});
    w.write_u8(static_cast<std::uint8_t>(ev.kind));
    w.write_string(ev.scope);
    w.write_string(ev.key);
    w.write_string(ev.value);
    w.write_bool(ev.is_number);
    w.finalize_header();

    if (role_ == NetworkRole::Host) {
        broadcast_from_host(w.bytes());
    } else if (role_ == NetworkRole::Client) {
        transport_.send_to(host_endpoint_, w.bytes());
    }
    return true;
}

void CoopNetworkManager::send_world_events_to_peer(std::uint8_t target_index) {
    if (role_ != NetworkRole::Host || target_index == 0 || target_index >= kMaxPlayers) {
        return;
    }
    for (const auto& kv : world_events_) {
        const WorldEvent& ev = kv.second;
        PacketWriter w;
        w.write_header(PacketHeader{0x5043, 1, PacketType::WorldEvent, 0, 0});
        w.write_u8(static_cast<std::uint8_t>(ev.kind));
        w.write_string(ev.scope);
        w.write_string(ev.key);
        w.write_string(ev.value);
        w.write_bool(ev.is_number);
        w.finalize_header();
        transport_.send_to(peer_endpoints_[target_index], w.bytes());
    }
}

void CoopNetworkManager::send_level_entities_to_peer(std::uint8_t target_index, const std::string& level_code) {
    if (role_ != NetworkRole::Host || target_index == 0 || target_index >= kMaxPlayers || level_code.empty()) {
        return;
    }
    for (const auto& ent : entity_store_.list_for_level(level_code)) {
        PacketWriter w;
        w.write_header(PacketHeader{0x5043, 1, PacketType::EntitySnapshot, 0, 0});
        w.write_entity_state(ent);
        w.finalize_header();
        transport_.send_to(peer_endpoints_[target_index], w.bytes());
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
    // Host may update any player's sync table (e.g., setting Seeker/Hider roles)
    if (role_ == NetworkRole::Host) {
        for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
            send_changes(i, session_.player_sync_table(i).drain_dirty());
        }
    } else {
        send_changes(local_global_index_, session_.player_sync_table(local_global_index_).drain_dirty());
    }
}

void CoopNetworkManager::check_peer_timeouts(EngineAdapter& adapter) {
    const auto& players = session_.network_players();
    for (std::uint8_t i = 1; i < kMaxPlayers; ++i) {
        if (players[i].connected && (elapsed_sec_ - peer_last_heard_sec_[i]) >= peer_timeout_sec_) {
            disconnect_peer(i, adapter, true);
        }
    }
}

void CoopNetworkManager::disconnect_peer(std::uint8_t peer_index, EngineAdapter& adapter, bool notify_others) {
    if (peer_index >= kMaxPlayers) return;
    auto& np = session_.network_players()[peer_index];
    if (!np.connected) return;

    const std::string departing_name = np.display_name.empty() ? ("Player " + std::to_string(peer_index)) : np.display_name;
    np.connected = false;
    np.level_code.clear();
    np.is_area_host = false;
    interpolators_[peer_index].reset();

    if (spawned_puppets_[peer_index]) {
        adapter.despawn_remote_puppet(peer_index);
        spawned_puppets_[peer_index] = false;
    }

    session_.recompute_area_hosts();
    adapter.play_sound_cue("JournalDown");
    adapter.show_hud_message("[psycoopdx] " + departing_name + " disconnected.");

    if (notify_others && role_ == NetworkRole::Host) {
        PacketWriter w;
        w.write_header(PacketHeader{0x5043, 1, PacketType::PeerDisconnect, 0, 0});
        w.write_u8(peer_index);
        w.finalize_header();
        broadcast_from_host(w.bytes(), peer_index);
    }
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
    dst.collected_brains_mask |= src.collected_brains_mask;
    dst.scavenger_items_mask |= src.scavenger_items_mask;
    dst.psi_rank = std::max(dst.psi_rank, src.psi_rank);
    dst.arrowheads = std::max(dst.arrowheads, src.arrowheads);
}

void CoopNetworkManager::handle_datagram(const ReceivedDatagram& dgram, EngineAdapter& adapter) {
    PacketReader r(dgram.payload.data(), dgram.payload.size());
    PacketHeader hdr = r.read_header();
    if (!r.ok()) {
        return;
    }

    // Strict source-endpoint authentication:
    // - Clients ONLY accept packets from the configured host_endpoint_.
    // - Hosts ONLY accept non-HandshakeHello packets from the connected peer whose
    //   peer_endpoints_[sender_global_index] matches dgram.from.
    auto& players = session_.network_players();
    if (role_ == NetworkRole::Client) {
        if (!(dgram.from == host_endpoint_)) {
            return;
        }
        peer_last_heard_sec_[0] = elapsed_sec_;
    } else if (role_ == NetworkRole::Host) {
        if (hdr.type != PacketType::HandshakeHello) {
            if (hdr.sender_global_index == 0 || hdr.sender_global_index >= kMaxPlayers) {
                return;
            }
            if (!players[hdr.sender_global_index].connected ||
                !(peer_endpoints_[hdr.sender_global_index] == dgram.from)) {
                return;
            }
            peer_last_heard_sec_[hdr.sender_global_index] = elapsed_sec_;
        }
    } else {
        return;
    }

    switch (hdr.type) {
        case PacketType::KeepAlive:
            break;

        case PacketType::PeerDisconnect: {
            const std::uint8_t peer_idx = r.read_u8();
            if (!r.ok() || peer_idx == 0 || peer_idx >= kMaxPlayers) return;
            if (role_ == NetworkRole::Host) {
                // Clients may only disconnect themselves (never Host or another peer)
                if (peer_idx != hdr.sender_global_index) return;
            } else if (hdr.sender_global_index != 0) {
                return;
            }
            disconnect_peer(peer_idx, adapter, role_ == NetworkRole::Host);
            break;
        }

        case PacketType::HandshakeHello: {
            if (role_ != NetworkRole::Host) return;
            const std::string raw_name = r.read_string();
            const std::string raw_level = r.read_string();
            const CharacterId character = static_cast<CharacterId>(r.read_u16());
            if (!r.ok()) return;
            const std::string name = sanitize_printable_text(raw_name, 32);
            const std::string safe_name = name.empty() ? "Player" : name;
            const std::string level = is_safe_level_name(raw_level) ? raw_level : std::string{};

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
            if (assigned == 0xFF) return;

            const bool is_new_join = !players[assigned].connected;
            players[assigned].connected = true;
            players[assigned].global_index = assigned;
            players[assigned].display_name = safe_name;
            players[assigned].level_code = level;
            players[assigned].character = character;
            players[assigned].is_server_host = false;
            peer_endpoints_[assigned] = dgram.from;
            peer_last_heard_sec_[assigned] = elapsed_sec_;
            session_.recompute_area_hosts();
            if (is_new_join) {
                adapter.play_sound_cue("PopUpWindow");
                adapter.show_hud_message("[psycoopdx] " + safe_name + " joined the game!");
            }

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
                    w.write_u16(static_cast<std::uint16_t>(p.character));
                    w.write_string(p.display_name);
                    w.write_string(p.level_code);
                }
                w.finalize_header();
                transport_.send_to(peer_endpoints_[target], w.bytes());
            }

            // Catch up late-joining client with full SyncTable state, world events, and collected level entities
            send_sync_snapshot_to_peer(assigned);
            send_world_events_to_peer(assigned);
            if (!level.empty()) {
                send_level_entities_to_peer(assigned, level);
            }
            break;
        }

        case PacketType::HandshakeWelcome: {
            if (role_ != NetworkRole::Client) return;
            const std::uint8_t assigned = r.read_u8();
            const SavedProgression host_saved = r.read_saved();
            const std::uint8_t count = r.read_u8();
            if (!r.ok() || assigned >= kMaxPlayers) return;

            const bool was_connected = connected_;
            std::array<bool, kMaxPlayers> prev_connected{};
            for (std::size_t i = 0; i < kMaxPlayers; ++i) {
                prev_connected[i] = players[i].connected;
            }

            local_global_index_ = assigned;
            connected_ = true;
            peer_last_heard_sec_[0] = elapsed_sec_;
            merge_saved(saved_, host_saved);
            adapter.apply_saved_progression(saved_);

            for (auto& p : players) {
                p.connected = false;
            }
            for (std::uint8_t k = 0; k < count; ++k) {
                const std::uint8_t idx = r.read_u8();
                const bool is_host = r.read_bool();
                const CharacterId character = static_cast<CharacterId>(r.read_u16());
                const std::string name = r.read_string();
                const std::string level = r.read_string();
                if (!r.ok() || idx >= kMaxPlayers) return;
                players[idx].connected = true;
                players[idx].global_index = idx;
                players[idx].is_server_host = is_host;
                players[idx].character = character;
                players[idx].display_name = name;
                players[idx].level_code = level;
            }
            session_.recompute_area_hosts();

            if (was_connected) {
                for (std::uint8_t i = 0; i < kMaxPlayers; ++i) {
                    if (i == local_global_index_) continue;
                    if (players[i].connected && !prev_connected[i]) {
                        adapter.play_sound_cue("PopUpWindow");
                        adapter.show_hud_message("[psycoopdx] " + players[i].display_name + " joined the game!");
                    } else if (!players[i].connected && prev_connected[i] && spawned_puppets_[i]) {
                        adapter.despawn_remote_puppet(i);
                        spawned_puppets_[i] = false;
                        interpolators_[i].reset();
                    }
                }
            }

            if (!players[0].level_code.empty() && !is_intro_or_menu_level(players[0].level_code)) {
                start_level_ = players[0].level_code;
                if (!was_connected && skip_intro_ && adapter.is_lua_ready() &&
                    !last_local_level_.empty() && last_local_level_ != start_level_) {
                    intro_warp_sent_ = true;
                    adapter.show_hud_message("[psycoopdx] Joining " + players[0].display_name + " in " + start_level_ + "...");
                    adapter.warp_to_level(start_level_);
                }
            }
            if (!was_connected) {
                adapter.play_sound_cue("PopUpWindow");
                adapter.show_hud_message("[psycoopdx] Connected to lobby! (" + std::to_string(count) + " players)");
            }
            break;
        }

        case PacketType::PlayerLevelChange: {
            const std::string raw_level = r.read_string();
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            if (!raw_level.empty() && !is_safe_level_name(raw_level)) return;
            const std::string& level = raw_level;
            const bool changed = (players[hdr.sender_global_index].level_code != level);
            players[hdr.sender_global_index].level_code = level;
            session_.recompute_area_hosts();

            if (changed && hdr.sender_global_index != local_global_index_ && !level.empty()) {
                adapter.show_hud_message("[psycoopdx] " + players[hdr.sender_global_index].display_name + " entered " + level);
            }
            // If Host enters a gameplay level while Client is still booting/at STMU, update Client's target start_level_
            if (role_ == NetworkRole::Client && hdr.sender_global_index == 0 && !intro_warp_sent_ &&
                !level.empty() && !is_intro_or_menu_level(level)) {
                start_level_ = level;
            }
            if (role_ == NetworkRole::Host) {
                broadcast_from_host(dgram.payload, hdr.sender_global_index);
                if (changed && !level.empty()) {
                    send_level_entities_to_peer(hdr.sender_global_index, level);
                }
            }
            break;
        }

        case PacketType::PlayerCharacter: {
            const CharacterId character = static_cast<CharacterId>(r.read_u16());
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            const bool changed = (players[hdr.sender_global_index].character != character);
            players[hdr.sender_global_index].character = character;
            if (spawned_puppets_[hdr.sender_global_index]) {
                adapter.despawn_remote_puppet(hdr.sender_global_index);
                spawned_puppets_[hdr.sender_global_index] =
                    adapter.ensure_remote_puppet(hdr.sender_global_index, character);
                if (spawned_puppets_[hdr.sender_global_index]) {
                    spawned_puppet_chars_[hdr.sender_global_index] = character;
                    adapter.set_remote_puppet_name(hdr.sender_global_index,
                                                   players[hdr.sender_global_index].display_name);
                }
            }
            if (changed && hdr.sender_global_index != local_global_index_) {
                const auto& cdef = CharacterRegistry::find_by_id(character);
                adapter.show_hud_message("[psycoopdx] " + players[hdr.sender_global_index].display_name +
                                         " switched to " + cdef.display_name);
            }
            if (role_ == NetworkRole::Host) {
                broadcast_from_host(dgram.payload, hdr.sender_global_index);
            }
            break;
        }

        case PacketType::PlayerSnapshot: {
            const PlayerState state = r.read_player_state();
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            if (!is_finite_vec3(state.position) || !is_finite_vec3(state.velocity) ||
                !is_finite_vec3(state.rotation_deg) || !std::isfinite(state.anim_frame)) {
                return;
            }
            if (hdr.sender_global_index != local_global_index_) {
                players[hdr.sender_global_index].character = state.character;
                interpolators_[hdr.sender_global_index].push_snapshot(state);
                latest_states_[hdr.sender_global_index] = state;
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

        case PacketType::EntitySnapshot: {
            const EntityState entity = r.read_entity_state();
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            // Accept updates if sender is in that level, OR if Host is replaying cached level collectibles
            const bool from_host_replay = (role_ == NetworkRole::Client && hdr.sender_global_index == 0);
            if (!from_host_replay && players[hdr.sender_global_index].level_code != entity.level_code) return;
            const bool applied = entity_store_.apply(entity);
            if (applied && (entity.flags & kEntityCollected) && !entity.entity_name.empty()) {
                if (role_ == NetworkRole::Host) {
                    pending_collected_records_.push_back(
                        CollectedRecord{hdr.sender_global_index, entity.level_code, entity.entity_name});
                }
                if (entity.level_code == last_local_level_) {
                    adapter.mark_remote_entity_collected(entity.entity_name);
                    if (!from_host_replay) {
                        adapter.play_sound_cue("ItemPickUp");
                    }
                }
            }
            if (role_ == NetworkRole::Host) {
                broadcast_same_level_from_host(dgram.payload, entity.level_code, hdr.sender_global_index);
            }
            break;
        }

        case PacketType::WorldEvent: {
            constexpr std::size_t kMaxWorldEvents = 1024;
            WorldEvent ev{};
            ev.kind = static_cast<WorldEventKind>(r.read_u8());
            ev.scope = r.read_string();
            ev.key = r.read_string();
            ev.value = r.read_string();
            ev.is_number = r.read_bool();
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            if (!sanitize_world_event(ev)) return;

            const std::string dkey = world_event_dedup_key(ev);
            auto it = world_events_.find(dkey);
            const bool is_dup = (it != world_events_.end() &&
                                 it->second.kind == ev.kind &&
                                 it->second.scope == ev.scope &&
                                 it->second.key == ev.key &&
                                 it->second.value == ev.value &&
                                 it->second.is_number == ev.is_number);
            if (is_dup) return;
            if (it == world_events_.end() && world_events_.size() >= kMaxWorldEvents) return;
            world_events_[dkey] = ev;

            if (ev.kind != WorldEventKind::EntityMessage || ev.scope == last_local_level_) {
                adapter.apply_remote_world_event(ev);
            }
            if (hdr.sender_global_index != local_global_index_) {
                if (ev.kind == WorldEventKind::GoalActivate) {
                    adapter.play_sound_cue("GoalAppear");
                    adapter.show_hud_message("[psycoopdx] Objective: " + ev.key);
                } else if (ev.kind == WorldEventKind::GoalDeactivate) {
                    adapter.play_sound_cue("GoalScratch");
                    adapter.show_hud_message("[psycoopdx] Completed: " + ev.key);
                } else if (ev.kind == WorldEventKind::EntityMessage && ev.scope == last_local_level_) {
                    adapter.play_sound_cue("Find_PSI");
                    adapter.show_hud_message("[psycoopdx] World: " + ev.key + " -> " + ev.value);
                }
            }
            if (role_ == NetworkRole::Host) {
                session_.global_sync_table().set("coopEvents", static_cast<std::int64_t>(world_events_.size()));
                broadcast_from_host(dgram.payload, hdr.sender_global_index);
            }
            break;
        }

        case PacketType::SyncTableDelta: {
            const std::uint8_t table_id = r.read_u8();
            const SyncChange change = r.read_sync_change();
            if (!r.ok()) return;

            if (role_ == NetworkRole::Host) {
                // Enforce Host authority: clients may only mutate their own player sync table
                if (table_id != hdr.sender_global_index) return;
            }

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
            const std::string raw_text = r.read_string();
            if (!r.ok() || hdr.sender_global_index >= kMaxPlayers) return;
            const std::string text = sanitize_printable_text(raw_text, 256);
            if (text.empty()) return;
            const std::string sender_name = players[hdr.sender_global_index].display_name;
            if (chat_log_.size() >= kMaxChatLogEntries) {
                chat_log_.erase(chat_log_.begin());
            }
            chat_log_.push_back(ChatEntry{hdr.sender_global_index, sender_name, text});
            adapter.show_hud_message("[" + sender_name + "] " + text);
            if (role_ == NetworkRole::Host) {
                broadcast_from_host(dgram.payload, hdr.sender_global_index);
            }
            break;
        }

        case PacketType::WarpCommand: {
            // Only the authoritative Host (index 0) may issue WarpCommand to Clients
            if (role_ != NetworkRole::Client || hdr.sender_global_index != 0) return;
            const std::string level = r.read_string();
            if (!r.ok() || !is_safe_level_name(level)) return;
            adapter.play_sound_cue("CensorPortalSwoosh");
            adapter.warp_to_level(level);
            break;
        }

        default:
            break;
    }
}

} // namespace psycoop
