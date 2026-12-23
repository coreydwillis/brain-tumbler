// Hosting setups as JSON files (src/ui/hosting_file.h), and the launcher's copy of the option list.
//
//   test_hosting_file FILE          also checks that FILE is up to date
//   test_hosting_file --write FILE  writes it

#include "ui/hosting_file.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

using namespace psycoop;

#define PSY_CHECK(x) \
    do { \
        if (!(x)) { \
            std::cerr << "CHECK FAILED (" << __FILE__ << ":" << __LINE__ << "): " << #x << "\n"; \
            std::abort(); \
        } \
    } while (false)

namespace {

const std::string kHead = "{\"format\": \"brain-tumbler-hosting\", \"version\": 1, ";

std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), {});
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end()); // Git on Windows adds these
    return text;
}

void test_round_trip() {
    CoopConfig cfg;
    cfg.gamemode = "hot_potato";
    cfg.start_level = "MMI1";
    cfg.server_name = "Bobby's \"best\" \\ camp";
    cfg.play_online = true;
    cfg.public_listing = false;
    cfg.room_code = "CAMP-RAZ";
    cfg.lobby_password = "secret";
    cfg.port = 28000;
    cfg.friendly_fire = true;
    cfg.round_time_sec = 777; // not one of the menu's steps
    cfg.mode_settings["potato_shrink"] = 1.5f;
    cfg.mode_settings["koth_teams"] = 1.0f; // an on/off one
    cfg.coop_save_slot = "slot3";
    const std::string text = write_hosting(cfg);
    PSY_CHECK(text.find("secret") == std::string::npos);

    CoopConfig back;
    const HostingResult result = read_hosting(text, back);
    PSY_CHECK(result.error.empty() && result.skipped.empty());
    PSY_CHECK(back.gamemode == "hot_potato" && back.start_level == "MMI1" && back.server_name == cfg.server_name);
    PSY_CHECK(back.play_online && !back.public_listing && back.room_code == "CAMP-RAZ" && back.port == 28000);
    PSY_CHECK(back.friendly_fire && back.round_time_sec == 777 && back.mode_settings["potato_shrink"] == 1.5f && back.coop_save_slot == "slot3");
    PSY_CHECK(back.mode_settings["koth_teams"] == 1.0f && text.find("\"modeset_koth_teams\": true") != std::string::npos);
    PSY_CHECK(write_hosting(back) == text);
}

void test_what_a_file_leaves_out() {
    CoopConfig cfg;
    cfg.gravity_pct = 50;
    cfg.server_name = "Mine";
    cfg.lobby_password = "pw";
    // Rules go back to normal, the room stays, and the Hangout is peaceful
    PSY_CHECK(read_hosting(kHead + "\"game_mode\": \"freeroam\"}", cfg).error.empty());
    PSY_CHECK(cfg.gravity_pct == 100 && cfg.server_name == "Mine" && cfg.lobby_password == "pw");
    PSY_CHECK(!cfg.enemies_attack && !cfg.attack_passive_animals && cfg.peaceful_aggressive_animals);
    PSY_CHECK(read_hosting(kHead + "\"game_mode\": \"freeroam\", \"rules\": {\"enemies_attack\": true}}", cfg).error.empty());
    PSY_CHECK(cfg.enemies_attack && !cfg.attack_passive_animals);
    PSY_CHECK(read_hosting(kHead + "\"game_mode\": \"coop\"}", cfg).error.empty() && cfg.attack_passive_animals);
}

void test_bad_files() {
    CoopConfig cfg;
    cfg.gravity_pct = 50;
    const std::string deep(5000, '[');
    for (const std::string& text : {std::string(), std::string("{"), std::string("[]"), std::string("null"), deep, kHead + "\"a\": " + deep,
                                    std::string("{\"version\": 1}"), std::string("{\"format\": \"brain-tumbler-hosting\"}"),
                                    std::string("{\"format\": \"brain-tumbler-hosting\", \"version\": 2}"), kHead + "\"port\": 1,}",
                                    kHead + "\"port\": 1} x", kHead + "\"room_name\": \"\\ud800\"}", kHead + "\"port\": 1e999}",
                                    kHead + "\"room_name\": \"" + std::string(kMaxHostingFile, 'a') + "\"}"}) {
        PSY_CHECK(!read_hosting(text, cfg).error.empty() && cfg.gravity_pct == 50);
    }

    // Values that aren't allowed are left out one by one, and the rest is used
    const HostingResult result = read_hosting(
        "\xEF\xBB\xBF" + kHead +
            "\"game_mode\": \"mod_../../x\", \"start_level\": \"'); os.exit()\", \"port\": 80, \"room_code\": \"A B\", \"who_can_join\": \"all\","
            "\"relay_host\": \"evil.example.com\", \"list\": [1, {\"a\": null}],"
            "\"rules\": {\"gravity_pct\": 9999, \"round_time_sec\": 60.5, \"friendly_fire\": 1, \"coop_save_slot\": \"../../x\","
            "\"modeset_potato_fuse\": 900, \"enemy_health_pct\": 200, \"mode\": \"client\"}}",
        cfg);
    PSY_CHECK(result.error.empty() && result.skipped.size() == 13);
    PSY_CHECK(cfg.gamemode == "freeroam" && cfg.start_level == "CAMA" && cfg.port == 27777 && cfg.relay_host.empty() && cfg.mode == "standby");
    PSY_CHECK(cfg.gravity_pct == 100 && cfg.round_time_sec == 180 && !cfg.friendly_fire && cfg.coop_save_slot.empty() &&
              cfg.mode_settings.empty() && cfg.enemy_health_pct == 200);

    PSY_CHECK(read_hosting(kHead + "\"room_name\": \"a\\nb = [c]\\u00e9\\ud83d\\ude00\"}", cfg).error.empty());
    PSY_CHECK(cfg.server_name == "ab  c\xC3\xA9\xF0\x9F\x98\x80");
}

// server.ini can name a setup. Its room code and name stay when the setup has none.
void test_dedicated_server() {
    const auto dir = std::filesystem::temp_directory_path() / "psycoop_hosting_server_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "server.ini") << "[server]\nname = Mine\nhosting = setup.json\nroom_code = CAMP-1234\npassword = pw\n[rules]\ngravity_pct = 75\n";
    const auto setup = [&](const std::string& text) { std::ofstream(dir / "setup.json") << text; };
#ifdef _WIN32
    _wputenv_s(L"PSYCOOP_SERVER_FILE", (dir / "server.ini").wstring().c_str());
#else
    setenv("PSYCOOP_SERVER_FILE", (dir / "server.ini").string().c_str(), 1);
#endif
    setup(kHead + "\"game_mode\": \"tag\", \"rules\": {\"tag_shield_sec\": 5}}");
    CoopConfig cfg = load_game_config("none.ini");
    PSY_CHECK(cfg.hosting_error.empty() && cfg.dedicated_server && cfg.gamemode == "tag" && cfg.tag_shield_sec == 5);
    PSY_CHECK(cfg.server_name == "Mine" && cfg.room_code == "CAMP-1234" && cfg.lobby_password == "pw" && !cfg.relay_host.empty());
    setup(kHead + "\"who_can_join\": \"network\", \"room_name\": \"Theirs\"}");
    cfg = load_game_config("none.ini");
    PSY_CHECK(cfg.relay_host.empty() && cfg.room_code.empty() && cfg.server_name == "Theirs");
    setup("oops");
    PSY_CHECK(!load_game_config("none.ini").hosting_error.empty()); // start_session won't host then
#ifdef _WIN32
    _wputenv_s(L"PSYCOOP_SERVER_FILE", L"");
#else
    unsetenv("PSYCOOP_SERVER_FILE");
#endif
    std::filesystem::remove_all(dir);
}

} // namespace

int main(int argc, char** argv) {
    const std::string options = write_hosting_options();
    if (argc == 3 && std::string(argv[1]) == "--write") {
        std::ofstream(argv[2], std::ios::binary) << options;
        return 0;
    }
    test_round_trip();
    test_what_a_file_leaves_out();
    test_bad_files();
    test_dedicated_server();
    JsonValue parsed;
    PSY_CHECK(JsonReader::read(options, parsed));
    if (argc == 2 && read_text(argv[1]) != options) {
        std::cerr << argv[1] << " is out of date. Run: test_hosting_file --write " << argv[1] << "\n";
        return 1;
    }
    std::cout << "All test_hosting_file assertions passed!\n";
    return 0;
}
