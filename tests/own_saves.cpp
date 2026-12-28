// Built into every test: gives it its own saves folder, so it never writes into the saves of whoever runs it.
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace {

struct OwnSaves {
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                ("brain_tumbler_test_saves_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    OwnSaves() {
#ifdef _WIN32
        _putenv_s("BRAIN_TUMBLER_SAVES_DIR", dir.string().c_str());
#else
        setenv("BRAIN_TUMBLER_SAVES_DIR", dir.string().c_str(), 1);
#endif
    }
    ~OwnSaves() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
} own_saves;

} // namespace
