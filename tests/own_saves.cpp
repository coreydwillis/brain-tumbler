// Built into every test: gives it its own saves folder, so it never writes into the saves of whoever runs it.
#include <cstdlib>
#include <filesystem>
#include <random>
#include <string>

namespace {

struct OwnSaves {
    std::filesystem::path dir;
    OwnSaves() {
        std::random_device rd;
        do {   // create_directory says no when another test has this one
            dir = std::filesystem::temp_directory_path() / ("brain_tumbler_test_saves_" + std::to_string(rd()));
        } while (!std::filesystem::create_directory(dir));
#ifdef _WIN32
        const bool set = _putenv_s("BRAIN_TUMBLER_SAVES_DIR", dir.string().c_str()) == 0;
#else
        const bool set = setenv("BRAIN_TUMBLER_SAVES_DIR", dir.string().c_str(), 1) == 0;
#endif
        if (!set) std::abort();   // never go on to the real saves
    }
    ~OwnSaves() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
} own_saves;

} // namespace
