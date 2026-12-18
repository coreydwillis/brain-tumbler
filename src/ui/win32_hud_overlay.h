#pragma once

// Zero-dependency Win32 layered GDI 2D HUD overlay for Windows & Wine/CrossOver.
// Anchors a click-through, non-activating translucent top-left status bar and
// fading event feed directly over the Psychonauts game window on every screen
// (intro, STMU Main Menu, loading, and in-game).

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "ui/mode_hud_types.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace psycoop {

class Win32HudOverlay {
public:
    ~Win32HudOverlay() { shutdown(); }

    void set_status_line(const std::string& line) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (status_line_ != line) {
            status_line_ = line;
            dirty_ = true;
        }
    }

    void set_roster_lines(const std::vector<std::string>& lines, bool visible) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (show_roster_ != visible || (visible && roster_lines_ != lines)) {
            show_roster_ = visible;
            roster_lines_ = lines;
            dirty_ = true;
        }
    }

    void set_mode_panel(const ModeHudPanel& panel) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (mode_panel_ != panel) {
            mode_panel_ = panel;
            dirty_ = true;
        }
    }

    void push_message(const std::string& msg, float duration_sec = 10.0f) {
        std::lock_guard<std::mutex> lock(mutex_);
        messages_.push_front(HudMessage{msg, std::chrono::steady_clock::now(), duration_sec});
        while (messages_.size() > 6) {
            messages_.pop_back();
        }
        dirty_ = true;
    }

    void tick() {
        ensure_window();
        if (!overlay_hwnd_) {
            return;
        }

        MSG msg{};
        while (PeekMessageA(&msg, overlay_hwnd_, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }

        HWND game_hwnd = find_game_window();
        HWND fg_hwnd = GetForegroundWindow();
        DWORD fg_pid = 0;
        if (fg_hwnd) {
            GetWindowThreadProcessId(fg_hwnd, &fg_pid);
        }

        if (!game_hwnd || IsIconic(game_hwnd) || !IsWindowVisible(game_hwnd) ||
            fg_pid != GetCurrentProcessId()) {
            if (IsWindowVisible(overlay_hwnd_)) {
                ShowWindow(overlay_hwnd_, SW_HIDE);
            }
            return;
        }

        POINT origin{0, 0};
        ClientToScreen(game_hwnd, &origin);

        bool need_redraw = false;
        int desired_w = width_;
        int desired_h = height_;
        bool has_content = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto now = std::chrono::steady_clock::now();
            while (!messages_.empty()) {
                const float age = std::chrono::duration<float>(now - messages_.back().created).count();
                if (age > messages_.back().duration_sec) {
                    messages_.pop_back();
                    dirty_ = true;
                } else {
                    break;
                }
            }

            const int roster_count = show_roster_ ? static_cast<int>(roster_lines_.size()) : 0;
            int mode_lines = 0;
            if (mode_panel_.visible) {
                mode_lines = (mode_panel_.title.empty() ? 0 : 1) +
                             (mode_panel_.subtitle.empty() ? 0 : 1) +
                             (mode_panel_.role_banner.empty() ? 0 : 1) +
                             (mode_panel_.center_alert.empty() ? 0 : 1) +
                             ((mode_panel_.show_radar && !mode_panel_.radar_footer.empty()) ? 1 : 0) +
                             static_cast<int>(mode_panel_.scoreboard_lines.size());
            }
            const int total_lines = (status_line_.empty() ? 0 : 1) + mode_lines +
                                    static_cast<int>(messages_.size()) + roster_count;
            has_content = total_lines > 0;
            std::size_t max_chars = status_line_.size();
            if (mode_panel_.visible) {
                max_chars = std::max(max_chars, mode_panel_.title.size());
                max_chars = std::max(max_chars, mode_panel_.subtitle.size());
                max_chars = std::max(max_chars, mode_panel_.role_banner.size());
                max_chars = std::max(max_chars, mode_panel_.center_alert.size());
                if (mode_panel_.show_radar && !mode_panel_.radar_footer.empty()) {
                    max_chars = std::max(max_chars, mode_panel_.radar_footer.size() + 7);
                }
                for (const auto& s : mode_panel_.scoreboard_lines) {
                    max_chars = std::max(max_chars, s.size());
                }
            }
            for (const auto& m : messages_) {
                max_chars = std::max(max_chars, m.text.size());
            }
            if (show_roster_) {
                for (const auto& r : roster_lines_) {
                    max_chars = std::max(max_chars, r.size());
                }
            }
            desired_w = std::max(320, std::min(1160, static_cast<int>(max_chars) * 9 + kPad * 2 + 12));
            desired_h = std::max(36, total_lines * kLineHeight + kPad * 2);

            need_redraw = dirty_;
            dirty_ = false;
        }

        if (!has_content) {
            if (IsWindowVisible(overlay_hwnd_)) {
                ShowWindow(overlay_hwnd_, SW_HIDE);
            }
            return;
        }

        const int target_x = origin.x + 14;
        const int target_y = origin.y + 14;
        if (target_x != last_x_ || target_y != last_y_ ||
            desired_w != width_ || desired_h != height_ ||
            !IsWindowVisible(overlay_hwnd_)) {
            last_x_ = target_x;
            last_y_ = target_y;
            width_ = desired_w;
            height_ = desired_h;
            SetWindowPos(overlay_hwnd_, HWND_TOPMOST, target_x, target_y, width_, height_,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
            need_redraw = true;
        }

        if (need_redraw) {
            InvalidateRect(overlay_hwnd_, nullptr, TRUE);
            UpdateWindow(overlay_hwnd_);
        }
    }

    void shutdown() {
        if (overlay_hwnd_) {
            DestroyWindow(overlay_hwnd_);
            overlay_hwnd_ = nullptr;
        }
        if (font_) {
            DeleteObject(font_);
            font_ = nullptr;
        }
    }

private:
    static constexpr int kLineHeight = 20;
    static constexpr int kPad = 10;

    struct HudMessage {
        std::string text;
        std::chrono::steady_clock::time_point created;
        float duration_sec;
    };

    static BOOL CALLBACK enum_windows_cb(HWND hwnd, LPARAM lparam) {
        auto* out = reinterpret_cast<HWND*>(lparam);
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == GetCurrentProcessId() && IsWindowVisible(hwnd)) {
            char cls[64] = {};
            GetClassNameA(hwnd, cls, sizeof(cls));
            if (std::string(cls) != "PsyCoopDXHudOverlay") {
                RECT rc{};
                if (GetClientRect(hwnd, &rc) && (rc.right - rc.left) >= 320 && (rc.bottom - rc.top) >= 200) {
                    *out = hwnd;
                    return FALSE;
                }
            }
        }
        return TRUE;
    }

    HWND find_game_window() {
        if (game_hwnd_ && IsWindow(game_hwnd_) && IsWindowVisible(game_hwnd_)) {
            return game_hwnd_;
        }
        HWND found = nullptr;
        EnumWindows(enum_windows_cb, reinterpret_cast<LPARAM>(&found));
        game_hwnd_ = found;
        return found;
    }

    void ensure_window() {
        if (overlay_hwnd_) return;

        HINSTANCE hinst = GetModuleHandleA(nullptr);
        WNDCLASSA wc{};
        wc.lpfnWndProc = &Win32HudOverlay::wnd_proc;
        wc.hInstance = hinst;
        wc.lpszClassName = "PsyCoopDXHudOverlay";
        RegisterClassA(&wc);

        overlay_hwnd_ = CreateWindowExA(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            "PsyCoopDXHudOverlay",
            "",
            WS_POPUP,
            14, 14, width_, height_,
            nullptr, nullptr, hinst, this);
        if (overlay_hwnd_) {
            SetLayeredWindowAttributes(overlay_hwnd_, 0, 210, LWA_ALPHA);
            font_ = CreateFontA(
                16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
        }
    }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return TRUE;
        }
        auto* self = reinterpret_cast<Win32HudOverlay*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
        if (msg == WM_PAINT && self) {
            self->on_paint(hwnd);
            return 0;
        }
        if (msg == WM_ERASEBKGND) {
            return 1;
        }
        return DefWindowProcA(hwnd, msg, wp, lp);
    }

    void on_paint(HWND hwnd) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!hdc) return;

        std::string status;
        std::vector<std::string> lines;
        std::vector<std::string> roster;
        ModeHudPanel mp;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            status = status_line_;
            mp = mode_panel_;
            for (const auto& m : messages_) {
                lines.push_back(m.text);
            }
            if (show_roster_) {
                roster = roster_lines_;
            }
        }

        COLORREF accent_rgb = RGB(166, 255, 77);
        if (mp.visible) {
            if (mp.accent == ModeHudAccent::Red) accent_rgb = RGB(255, 72, 72);
            else if (mp.accent == ModeHudAccent::Cyan) accent_rgb = RGB(76, 230, 255);
            else if (mp.accent == ModeHudAccent::Gold) accent_rgb = RGB(255, 210, 56);
        }

        RECT bg{};
        GetClientRect(hwnd, &bg);
        HBRUSH bg_brush = CreateSolidBrush(RGB(13, 16, 28));
        FillRect(hdc, &bg, bg_brush);
        DeleteObject(bg_brush);

        RECT bar{0, 0, 4, bg.bottom};
        HBRUSH bar_brush = CreateSolidBrush(accent_rgb);
        FillRect(hdc, &bar, bar_brush);
        DeleteObject(bar_brush);

        HGDIOBJ old_font = font_ ? SelectObject(hdc, font_) : nullptr;
        SetBkMode(hdc, TRANSPARENT);

        int y = kPad;
        if (!status.empty()) {
            SetTextColor(hdc, RGB(166, 255, 77));
            TextOutA(hdc, kPad + 4, y, status.c_str(), static_cast<int>(status.size()));
            y += kLineHeight;
        }
        if (mp.visible) {
            if (!mp.title.empty()) {
                SetTextColor(hdc, accent_rgb);
                TextOutA(hdc, kPad + 4, y, mp.title.c_str(), static_cast<int>(mp.title.size()));
                y += kLineHeight;
            }
            if (!mp.subtitle.empty()) {
                SetTextColor(hdc, RGB(242, 247, 255));
                TextOutA(hdc, kPad + 4, y, mp.subtitle.c_str(), static_cast<int>(mp.subtitle.size()));
                y += kLineHeight;
            }
            if (!mp.role_banner.empty()) {
                SetTextColor(hdc, accent_rgb);
                TextOutA(hdc, kPad + 4, y, mp.role_banner.c_str(), static_cast<int>(mp.role_banner.size()));
                y += kLineHeight;
            }
            if (!mp.center_alert.empty()) {
                SetTextColor(hdc, accent_rgb);
                TextOutA(hdc, kPad + 4, y, mp.center_alert.c_str(), static_cast<int>(mp.center_alert.size()));
                y += kLineHeight;
            }
            SetTextColor(hdc, RGB(218, 236, 255));
            for (const auto& s : mp.scoreboard_lines) {
                TextOutA(hdc, kPad + 4, y, s.c_str(), static_cast<int>(s.size()));
                y += kLineHeight;
            }
            if (mp.show_radar && !mp.radar_footer.empty()) {
                const std::string radar_line = "RADAR: " + mp.radar_footer;
                SetTextColor(hdc, RGB(120, 240, 255));
                TextOutA(hdc, kPad + 4, y, radar_line.c_str(), static_cast<int>(radar_line.size()));
                y += kLineHeight;
            }
        }
        SetTextColor(hdc, RGB(242, 247, 255));
        for (const auto& l : lines) {
            TextOutA(hdc, kPad + 4, y, l.c_str(), static_cast<int>(l.size()));
            y += kLineHeight;
        }
        SetTextColor(hdc, RGB(184, 235, 255));
        for (const auto& r : roster) {
            TextOutA(hdc, kPad + 4, y, r.c_str(), static_cast<int>(r.size()));
            y += kLineHeight;
        }

        if (old_font) SelectObject(hdc, old_font);
        EndPaint(hwnd, &ps);
    }

    std::mutex mutex_;
    std::string status_line_;
    std::deque<HudMessage> messages_;
    std::vector<std::string> roster_lines_;
    bool show_roster_ = false;
    ModeHudPanel mode_panel_;
    bool dirty_ = true;
    HWND overlay_hwnd_ = nullptr;
    HWND game_hwnd_ = nullptr;
    HFONT font_ = nullptr;
    int width_ = 460;
    int height_ = 64;
    int last_x_ = 14;
    int last_y_ = 14;
};

} // namespace psycoop

#endif // _WIN32
