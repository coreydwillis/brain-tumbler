#include "adapter/engine_adapter.h"
#include "core/config.h"

#include <cassert>
#include <string>
#include <vector>

using namespace psycoop;

struct TestAdapter final : EngineAdapter {
    std::vector<std::string> hud, log;
    bool initialize() override { return true; }
    void shutdown() override {}
    std::string get_current_level_code() const override { return {}; }
    PlayerState read_local_player_state() const override { return {}; }
    bool ensure_remote_puppet(std::uint8_t, CharacterId) override { return false; }
    void update_remote_puppet(std::uint8_t, const PlayerState&) override {}
    void despawn_remote_puppet(std::uint8_t) override {}
    void apply_saved_progression(const SavedProgression&) override {}
    bool execute_game_lua(const std::string&) override { return false; }
    void show_hud_message(const std::string& text) override { hud.push_back(text); log.push_back(text); }
    void write_hud_log(const std::string& text) override { log.push_back(text); }
};

int main() {
    CoopConfig cfg;
    assert(!cfg.show_all_messages);
    apply_config_setting(cfg, "show_all_messages", "1");
    assert(cfg.show_all_messages);
    apply_config_setting(cfg, "show_all_messages", "0");
    assert(!cfg.show_all_messages);
    TestAdapter adapter;
    adapter.show_hud_status("Connecting to 127.0.0.1:27777");
    adapter.show_hud_message("Player joined");
    adapter.show_hud_message("Chat");
    adapter.show_hud_message("Connection failed");
    assert(adapter.hud.size() == 3 && adapter.log.size() == 4);
    assert(adapter.hud[0] == "Player joined" && adapter.log[0].find("127.0.0.1") != std::string::npos);
    adapter.set_show_all_messages(true);
    adapter.show_hud_status("Connecting to 127.0.0.1:27777");
    assert(adapter.hud.size() == 4 && adapter.log.size() == 5);
    adapter.set_show_all_messages(false);
    adapter.show_hud_status("Routine update");
    assert(adapter.hud.size() == 4 && adapter.log.size() == 6);
}
