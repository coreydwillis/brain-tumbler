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

#include "ui/framerate.h"
#include "ui/hud_layout.h"
#include "ui/mode_hud_types.h"
#include "ui/ui_scale.h"
#include "ui/win32_frame_blit.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace psycoop {

class Win32HudOverlay {
public:
    ~Win32HudOverlay() { shutdown(); }

    void set_game_hwnd(HWND hwnd) {
        if (hwnd && IsWindow(hwnd)) {
            std::lock_guard<std::mutex> lock(mutex_);
            explicit_game_hwnd_ = hwnd;
        }
    }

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

    void set_chat_overlay(const ChatOverlayState& chat) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (chat_overlay_ != chat) {
            chat_overlay_ = chat;
            dirty_ = true;
        }
    }

    void set_quick_menu(const QuickMenuOverlayState& menu) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (quick_menu_ != menu) {
            quick_menu_ = menu;
            dirty_ = true;
        }
    }

    // UI Scale in percent (src/ui/ui_scale.h). 100 follows the screen size.
    void set_ui_scale(int percent) {
        std::lock_guard<std::mutex> lock(mutex_);
        const int valid = valid_ui_scale(percent);
        if (ui_scale_percent_ != valid) {
            ui_scale_percent_ = valid;
            dirty_ = true;
        }
    }

    // Show Framerate, which the launcher's switch sets first
    void set_show_framerate(bool shown) { framerate_.set_shown(shown); }

    // Call once for each frame the game shows, always on the game's own thread
    void count_frame() {
        const int fps = framerate_.count_frame();
        if (fps == counted_fps_) return;
        counted_fps_ = fps;
        std::lock_guard<std::mutex> lock(mutex_);
        fps_ = fps;
        dirty_ = true;
    }

    void push_message(const std::string& msg, float duration_sec = 10.0f) {
        std::lock_guard<std::mutex> lock(mutex_);
        messages_.push_front(HudMessage{msg, std::chrono::steady_clock::now(), duration_sec});
        while (messages_.size() > 6) {
            messages_.pop_back();
        }
        dirty_ = true;
    }

    // Call for each frame the game shows in exclusive fullscreen, before it's shown: the HUD is then drawn
    // into the frame itself. draw_in_window() goes back to the window over the game.
    void draw_in_frame(IDirect3DDevice9* device, int screen_w, int screen_h) {
        in_frame_ = true;
        const SIZE size = Win32FrameBlit::canvas_size(screen_w, screen_h);
        HDC canvas = frame_.canvas(size.cx, size.cy);
        if (!canvas) return;
        const auto now = std::chrono::steady_clock::now();
        bool redraw = size.cx != frame_size_.cx || size.cy != frame_size_.cy || device != frame_device_;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            expire_messages(now);
            // At most 30 times a second: the picture is copied to the video card each time
            if (redraw || (dirty_ && now - frame_drawn_ >= std::chrono::milliseconds(33))) {
                redraw = true;
                dirty_ = false;
            }
        }
        if (redraw) {
            paint(canvas, size.cx, size.cy);
            if (frame_.upload(device, kTransparentKey, 234)) {
                frame_size_ = size;
                frame_device_ = device;
                frame_drawn_ = now;
            } else {
                std::lock_guard<std::mutex> lock(mutex_);
                dirty_ = true;
            }
        }
        frame_.draw(device);
    }

    void draw_in_window() {
        if (!in_frame_.exchange(false)) return;
        std::lock_guard<std::mutex> lock(mutex_);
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

        if (in_frame_) {
            if (IsWindowVisible(overlay_hwnd_)) ShowWindow(overlay_hwnd_, SW_HIDE);
            return;
        }

        HWND game_hwnd = find_game_window();
        HWND fg_hwnd = GetForegroundWindow();
        DWORD fg_pid = 0;
        if (fg_hwnd) {
            GetWindowThreadProcessId(fg_hwnd, &fg_pid);
        }
        const bool game_focused = (fg_pid == GetCurrentProcessId());

        if (!game_hwnd || IsIconic(game_hwnd) || !IsWindowVisible(game_hwnd)) {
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
            expire_messages(std::chrono::steady_clock::now());

            const bool photo_hide = mode_panel_.photo_mode;
            const bool keep_leave_alert = photo_hide && (mode_panel_.center_alert.rfind("PRESS ", 0) == 0);
            const bool show_mp = mode_panel_.visible && !photo_hide;
            const int roster_count = (!photo_hide && show_roster_) ? static_cast<int>(roster_lines_.size()) : 0;
            const bool has_bar = show_mp && mode_panel_.progress_fraction >= 0.0f;
            const bool has_radar = show_mp && radar_shown(mode_panel_, quick_menu_);
            const bool has_wheel = quick_menu_.emote_wheel.open && !quick_menu_.emote_wheel.labels.empty();
            const bool has_hotkeys = show_mp && !show_roster_ && !chat_overlay_.open &&
                                     !quick_menu_.open && !has_wheel && !mode_panel_.hotkey_strip.empty();
            const bool has_chat_chips = chat_overlay_.open && !chat_overlay_.mask_input &&
                                        !chat_overlay_.autocomplete_matches.empty();
            const int chat_lines = chat_overlay_.open
                                       ? (3 + std::max<int>(1, static_cast<int>(chat_overlay_.recent_lines.size())) +
                                          (has_chat_chips ? 1 : 0))
                                       : 0;
            const int menu_vis_items = std::min<int>(14, static_cast<int>(quick_menu_.items.size()));
            const int menu_lines = (quick_menu_.open && !quick_menu_.items.empty())
                                       ? ((quick_menu_.subtitle.empty() ? 2 : 3) + (quick_menu_.tabs.empty() ? 0 : 1) + menu_vis_items)
                                       : 0;
            const int wheel_extra_h = has_wheel ? 284 : 0;
            int mode_lines = 0;
            if (show_mp) {
                mode_lines = (mode_panel_.title.empty() ? 0 : 1) +
                             (mode_panel_.subtitle.empty() ? 0 : 1) +
                             (mode_panel_.role_banner.empty() ? 0 : 1) +
                             (mode_panel_.center_alert.empty() ? 0 : 1) +
                             (has_bar ? 1 : 0) +
                             static_cast<int>(mode_panel_.scoreboard_lines.size());
            } else if (keep_leave_alert) {
                mode_lines = 1;
            }
            const int status_lines = (!photo_hide && !status_line_.empty()) ? 1 : 0;
            const int toast_lines = photo_hide ? 0 : static_cast<int>(messages_.size());
            const int total_lines = status_lines + mode_lines +
                                    toast_lines + roster_count +
                                    chat_lines + menu_lines + (has_hotkeys ? 1 : 0);
            has_content = total_lines > 0 || has_radar || has_wheel || (fps_ > 0 && !photo_hide);
            std::size_t max_chars = photo_hide ? 0 : status_line_.size();
            if (keep_leave_alert) {
                max_chars = std::max(max_chars, mode_panel_.center_alert.size());
            }
            if (show_mp) {
                max_chars = std::max(max_chars, mode_panel_.title.size());
                max_chars = std::max(max_chars, mode_panel_.subtitle.size());
                max_chars = std::max(max_chars, mode_panel_.role_banner.size());
                max_chars = std::max(max_chars, mode_panel_.center_alert.size());
                if (has_bar) {
                    max_chars = std::max(max_chars, mode_panel_.progress_label.size() + 4);
                }
                if (has_hotkeys) {
                    max_chars = std::max(max_chars, mode_panel_.hotkey_strip.size());
                }
                for (const auto& s : mode_panel_.scoreboard_lines) {
                    max_chars = std::max(max_chars, s.size());
                }
            }
            if (!photo_hide) {
                for (const auto& m : messages_) {
                    max_chars = std::max(max_chars, m.text.size());
                }
                if (show_roster_) {
                    for (const auto& r : roster_lines_) {
                        max_chars = std::max(max_chars, r.size());
                    }
                }
            }
            if (chat_overlay_.open) {
                max_chars = std::max(max_chars, chat_overlay_.prompt_title.size());
                max_chars = std::max(max_chars, chat_overlay_.input_text.size() + 4);
                max_chars = std::max(max_chars, chat_overlay_.hint_line.size());
                for (const auto& cl : chat_overlay_.recent_lines) {
                    max_chars = std::max(max_chars, cl.size());
                }
            }
            if (quick_menu_.open) {
                max_chars = std::max(max_chars, quick_menu_.title.size() + 4);
                max_chars = std::max(max_chars, quick_menu_.subtitle.size() + 2);
                max_chars = std::max(max_chars, quick_menu_.footer_hint.size() + 12);
                for (std::size_t idx = 0; idx < quick_menu_.items.size(); ++idx) {
                    std::size_t rlen = quick_menu_.items[idx].size() + 8;
                    if (idx < quick_menu_.shortcuts.size() && !quick_menu_.shortcuts[idx].empty()) {
                        rlen += quick_menu_.shortcuts[idx].size() + 4;
                    }
                    max_chars = std::max(max_chars, rlen);
                }
            }
            if (has_wheel) {
                max_chars = std::max(max_chars, quick_menu_.emote_wheel.footer_hint.size());
                const std::size_t name_extra = quick_menu_.emote_wheel.character_name.size() + 4;
                for (const auto& sub : quick_menu_.emote_wheel.subtitles) {
                    max_chars = std::max(max_chars, sub.size() + name_extra);
                }
                max_chars = std::max<std::size_t>(max_chars, 42);
            }
            const int radar_extra_w = has_radar ? (kRadarSize + 24) : 0;
            desired_w = std::max(340, std::min(1240, static_cast<int>(max_chars) * 9 + kPad * 2 + 18 + radar_extra_w));
            const int text_h = total_lines * kLineHeight + kPad * 2 + (mode_lines > 0 ? 24 : 0) + wheel_extra_h;
            const int radar_min_h = has_radar ? (kRadarSize + 44 + (status_lines > 0 ? kLineHeight + 6 : 0)) : 0;
            desired_h = std::max(40, std::max(text_h, radar_min_h));
            if (game_hwnd) {
                RECT grc{};
                if (GetClientRect(game_hwnd, &grc)) {
                    const int gw = static_cast<int>(grc.right - grc.left);
                    const int gh = static_cast<int>(grc.bottom - grc.top);
                    if (gw >= 320 && gh >= 200) {
                        desired_w = gw;
                        desired_h = gh;
                    }
                }
            }

            need_redraw = dirty_;
            dirty_ = false;
        }

        if (!has_content) {
            if (IsWindowVisible(overlay_hwnd_)) {
                ShowWindow(overlay_hwnd_, SW_HIDE);
            }
            return;
        }

        const int target_x = origin.x;
        const int target_y = origin.y;
        const bool geom_changed = (target_x != last_x_ || target_y != last_y_ ||
                                   desired_w != width_ || desired_h != height_ ||
                                   !IsWindowVisible(overlay_hwnd_));
        const LONG_PTR exstyle = GetWindowLongPtrA(overlay_hwnd_, GWL_EXSTYLE);
        const bool is_topmost = (exstyle & WS_EX_TOPMOST) != 0;

        if (game_focused) {
            const bool need_z_fix = !is_topmost || !is_above_in_zorder(overlay_hwnd_, game_hwnd);
            if (geom_changed || need_z_fix) {
                last_x_ = target_x;
                last_y_ = target_y;
                width_ = desired_w;
                height_ = desired_h;
                SetWindowPos(overlay_hwnd_, HWND_TOPMOST, target_x, target_y, width_, height_,
                             SWP_NOACTIVATE | SWP_SHOWWINDOW);
                need_redraw = true;
            }
        } else {
            HWND above_game = GetWindow(game_hwnd, GW_HWNDPREV);
            const bool already_right_above = !is_topmost && (above_game == overlay_hwnd_);
            if (geom_changed || !already_right_above) {
                last_x_ = target_x;
                last_y_ = target_y;
                width_ = desired_w;
                height_ = desired_h;
                if (is_topmost) {
                    SetWindowPos(overlay_hwnd_, HWND_NOTOPMOST, 0, 0, 0, 0,
                                 SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
                    above_game = GetWindow(game_hwnd, GW_HWNDPREV);
                }
                HWND insert_after = HWND_TOP;
                if (above_game && above_game != overlay_hwnd_) {
                    const LONG_PTR above_ex = GetWindowLongPtrA(above_game, GWL_EXSTYLE);
                    if ((above_ex & WS_EX_TOPMOST) == 0) {
                        insert_after = above_game;
                    }
                }
                SetWindowPos(overlay_hwnd_, insert_after, target_x, target_y, width_, height_,
                             SWP_NOACTIVATE | SWP_SHOWWINDOW);
                need_redraw = true;
            }
        }

        if (need_redraw) {
            InvalidateRect(overlay_hwnd_, nullptr, FALSE);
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
        if (small_font_) {
            DeleteObject(small_font_);
            small_font_ = nullptr;
        }
    }

private:
    static constexpr int kLineHeight = 20;
    static constexpr int kPad = 12;
    static constexpr int kRadarSize = 128;
    static constexpr COLORREF kTransparentKey = RGB(1, 0, 1);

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
            if (std::string(cls) != "BrainTumblerMultiplayerHudOverlay") {
                RECT rc{};
                if (GetClientRect(hwnd, &rc) && (rc.right - rc.left) >= 320 && (rc.bottom - rc.top) >= 200) {
                    *out = hwnd;
                    return FALSE;
                }
            }
        }
        return TRUE;
    }

    static bool is_above_in_zorder(HWND upper, HWND lower) {
        if (!upper || !lower || upper == lower) return false;
        HWND cur = GetWindow(lower, GW_HWNDPREV);
        int guard = 0;
        while (cur && guard++ < 512) {
            if (cur == upper) return true;
            cur = GetWindow(cur, GW_HWNDPREV);
        }
        return false;
    }

    static bool is_valid_game_window(HWND hwnd) {
        if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd)) return false;
        RECT rc{};
        return GetClientRect(hwnd, &rc) && (rc.right - rc.left) >= 320 && (rc.bottom - rc.top) >= 200;
    }

    HWND find_game_window() {
        HWND explicit_hwnd = nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            explicit_hwnd = explicit_game_hwnd_;
        }
        if (is_valid_game_window(explicit_hwnd)) {
            game_hwnd_ = explicit_hwnd;
            return explicit_hwnd;
        }
        if (is_valid_game_window(game_hwnd_)) {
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
        wc.lpszClassName = "BrainTumblerMultiplayerHudOverlay";
        RegisterClassA(&wc);

        overlay_hwnd_ = CreateWindowExA(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            "BrainTumblerMultiplayerHudOverlay",
            "",
            WS_POPUP,
            14, 14, width_, height_,
            nullptr, nullptr, hinst, this);
        if (overlay_hwnd_) {
            SetLayeredWindowAttributes(overlay_hwnd_, kTransparentKey, 234, LWA_COLORKEY | LWA_ALPHA);
            font_ = CreateFontA(
                16, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
            small_font_ = CreateFontA(
                13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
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

    static COLORREF classify_feed_rgb(const std::string& text) {
        std::string low;
        low.reserve(text.size());
        for (unsigned char c : text) low.push_back(static_cast<char>(std::tolower(c)));
        if (low.find("[whisper ") != std::string::npos ||
            low.rfind("[from ", 0) == 0 ||
            low.rfind("[to ", 0) == 0) {
            return RGB(224, 144, 255);
        }
        if (low.find("low on mental health") != std::string::npos ||
            low.find("disconnected") != std::string::npos ||
            low.find("host ended") != std::string::npos ||
            low.find("connection lost") != std::string::npos ||
            low.find("left the game") != std::string::npos ||
            low.find("was kicked") != std::string::npos ||
            low.find("was banned") != std::string::npos ||
            low.find("lobby locked") != std::string::npos ||
            low.find("lobby is now locked") != std::string::npos ||
            low.find("disabled during active") != std::string::npos ||
            low.find("fell into the psychic lava") != std::string::npos ||
            low.find("lava erupted") != std::string::npos ||
            low.find("detonated") != std::string::npos ||
            low.find("eliminated") != std::string::npos ||
            low.find("psychic storm") != std::string::npos ||
            low.find("final circle") != std::string::npos ||
            low.find("join rejected") != std::string::npos) {
            return RGB(255, 96, 96);
        }
        if (low.find("win") != std::string::npos ||
            low.find("champion") != std::string::npos ||
            low.find("victory royale") != std::string::npos ||
            low.find("touchdown!") != std::string::npos ||
            low.find("podium:") != std::string::npos ||
            low.find("all 8 psi powers") != std::string::npos ||
            low.find("all players are ready") != std::string::npos ||
            low.find("psi rank") != std::string::npos ||
            low.find("unlocked ") != std::string::npos ||
            low.find("psychic rally") != std::string::npos ||
            low.find("new king") != std::string::npos ||
            low.find("first find") != std::string::npos ||
            low.find("cleared checkpoint") != std::string::npos ||
            low.find("wave cleared") != std::string::npos ||
            low.find("go!! go!! go!!") != std::string::npos ||
            low.find("psychic crown") != std::string::npos ||
            low.find("stole the ") != std::string::npos ||
            low.find("claimed the ") != std::string::npos ||
            low.find("thawed ") != std::string::npos ||
            low.find("vote passed") != std::string::npos ||
            low.find("chaos mutator") != std::string::npos ||
            low.find("party playlist") != std::string::npos ||
            low.find("psychic duel") != std::string::npos ||
            low.find("session leaderboard") != std::string::npos ||
            low.find("mvp #1") != std::string::npos ||
            low.find("double ") != std::string::npos ||
            low.find("unstoppable") != std::string::npos) {
            return RGB(255, 220, 72);
        }
        if (low.find("joined") != std::string::npos ||
            low.find("entered ") != std::string::npos ||
            low.find("summoning") != std::string::npos ||
            low.find("brought ") != std::string::npos ||
            low.find("traveling to") != std::string::npos ||
            low.find("arrived beside") != std::string::npos ||
            low.find("unstuck") != std::string::npos ||
            low.find("spectating") != std::string::npos ||
            low.find("exited spectate") != std::string::npos ||
            low.find("photo mode") != std::string::npos ||
            low.find("you are ready") != std::string::npos ||
            low.find("server rules:") != std::string::npos ||
            low.find("gamemode") != std::string::npos ||
            low.find("mode switched") != std::string::npos ||
            low.find("ping") != std::string::npos ||
            low.find("beacon") != std::string::npos ||
            low.find("objective") != std::string::npos) {
            return RGB(98, 240, 255);
        }
        return RGB(242, 247, 255);
    }

    static void draw_shadow_text(HDC hdc, int x, int y, const std::string& text, COLORREF color, int max_right = 0) {
        if (max_right > x) {
            RECT clip{x, y - 2, max_right, y + kLineHeight + 4};
            SetTextColor(hdc, RGB(4, 6, 10));
            ExtTextOutA(hdc, x + 1, y + 1, ETO_CLIPPED, &clip, text.c_str(), static_cast<UINT>(text.size()), nullptr);
            SetTextColor(hdc, color);
            ExtTextOutA(hdc, x, y, ETO_CLIPPED, &clip, text.c_str(), static_cast<UINT>(text.size()), nullptr);
            return;
        }
        SetTextColor(hdc, RGB(4, 6, 10));
        TextOutA(hdc, x + 1, y + 1, text.c_str(), static_cast<int>(text.size()));
        SetTextColor(hdc, color);
        TextOutA(hdc, x, y, text.c_str(), static_cast<int>(text.size()));
    }

    void on_paint(HWND hwnd) {
        PAINTSTRUCT ps{};
        HDC screen_dc = BeginPaint(hwnd, &ps);
        if (!screen_dc) return;

        RECT bg{};
        GetClientRect(hwnd, &bg);
        const int pw = std::max(1, static_cast<int>(bg.right - bg.left));
        const int ph = std::max(1, static_cast<int>(bg.bottom - bg.top));

        // Double-buffer offscreen to eliminate any GDI flicker during live score/radar updates
        HDC hdc = CreateCompatibleDC(screen_dc);
        HBITMAP back_bmp = hdc ? CreateCompatibleBitmap(screen_dc, pw, ph) : nullptr;
        HGDIOBJ old_bmp = (hdc && back_bmp) ? SelectObject(hdc, back_bmp) : nullptr;
        HDC target_dc = (hdc && back_bmp) ? hdc : screen_dc;
        paint(target_dc, pw, ph);

        if (hdc && back_bmp) {
            BitBlt(screen_dc, 0, 0, pw, ph, hdc, 0, 0, SRCCOPY);
            SelectObject(hdc, old_bmp);
            DeleteObject(back_bmp);
            DeleteDC(hdc);
        } else if (hdc) {
            DeleteDC(hdc);
        }
        EndPaint(hwnd, &ps);
    }

    void expire_messages(std::chrono::steady_clock::time_point now) {
        while (!messages_.empty() &&
               std::chrono::duration<float>(now - messages_.back().created).count() > messages_.back().duration_sec) {
            messages_.pop_back();
            dirty_ = true;
        }
    }

    // Draws the whole HUD for a picture of pw by ph into target_dc, on the transparent key color
    void paint(HDC target_dc, int pw, int ph) {
        SetBkMode(target_dc, TRANSPARENT);
        std::string status;
        std::vector<std::string> lines;
        std::vector<std::string> roster;
        ModeHudPanel mp;
        ChatOverlayState chat;
        QuickMenuOverlayState qmenu;
        int ui_scale_percent = kUiScaleDefault;
        int fps = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            fps = fps_;
            status = status_line_;
            mp = mode_panel_;
            chat = chat_overlay_;
            qmenu = quick_menu_;
            ui_scale_percent = ui_scale_percent_;
            for (const auto& m : messages_) {
                lines.push_back(m.text);
            }
            if (show_roster_) {
                roster = roster_lines_;
            }
        }
        if (mp.photo_mode) {
            fps = 0;
            status.clear();
            lines.clear();
            roster.clear();
            const bool keep_leave_alert = (mp.center_alert.rfind("PRESS ", 0) == 0);
            if (!keep_leave_alert) {
                mp.visible = false;
                mp.center_alert.clear();
            } else {
                mp.visible = true;
                mp.title.clear();
                mp.subtitle.clear();
                mp.role_banner.clear();
                mp.scoreboard_lines.clear();
                mp.progress_fraction = -1.0f;
            }
            mp.show_radar = false;
            mp.hotkey_strip.clear();
        }

        const RECT bg{0, 0, pw, ph};

        COLORREF accent_rgb = RGB(166, 255, 77);
        COLORREF header_tint = RGB(24, 38, 26);
        if (mp.visible) {
            if (mp.accent == ModeHudAccent::Red) {
                accent_rgb = RGB(255, 76, 76);
                header_tint = RGB(48, 20, 24);
            } else if (mp.accent == ModeHudAccent::Cyan) {
                accent_rgb = RGB(76, 232, 255);
                header_tint = RGB(18, 38, 48);
            } else if (mp.accent == ModeHudAccent::Gold) {
                accent_rgb = RGB(255, 212, 62);
                header_tint = RGB(46, 38, 18);
            }
        }

        // Clear entire full-viewport overlay with transparent color-key so only HUD cards are visible
        HBRUSH clear_brush = CreateSolidBrush(kTransparentKey);
        FillRect(target_dc, &bg, clear_brush);
        DeleteObject(clear_brush);

        // Everything below is laid out for a 1280x720 screen and drawn scaled to the real one, so it
        // grows with higher resolutions, shrinks with lower ones, and follows the UI Scale setting.
        // GDI scales the text with the world transform, so Consolas stays sharp at any size.
        const float ui_scale = ui_scale_factor(pw, ph, ui_scale_percent);
        const int prev_graphics_mode = SetGraphicsMode(target_dc, GM_ADVANCED);
        XFORM scale_xf{ui_scale, 0.0f, 0.0f, ui_scale, 0.0f, 0.0f};
        const bool scaled = prev_graphics_mode != 0 && SetWorldTransform(target_dc, &scale_xf) != 0;
        const int w = scaled ? std::max(1, static_cast<int>(static_cast<float>(pw) / ui_scale)) : pw;
        const int h = scaled ? std::max(1, static_cast<int>(static_cast<float>(ph) / ui_scale)) : ph;

        auto draw_card = [](HDC dc, int cx, int cy, int cw, int ch, COLORREF acc) {
            RECT r{cx, cy, cx + cw, cy + ch};
            HBRUSH br = CreateSolidBrush(RGB(11, 14, 26));
            FillRect(dc, &r, br);
            DeleteObject(br);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(54, 72, 98));
            HGDIOBJ op = SelectObject(dc, pen);
            HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, cx, cy, cx + cw, cy + ch);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(pen);
            RECT bar{cx, cy, cx + 4, cy + ch};
            HBRUSH bbr = CreateSolidBrush(acc);
            FillRect(dc, &bar, bbr);
            DeleteObject(bbr);
        };

        HGDIOBJ old_font = font_ ? SelectObject(target_dc, font_) : nullptr;
        SetBkMode(target_dc, TRANSPARENT);

        constexpr int kMargin = 14;

        // Pre-compute Top-Right Gamemode Card width so Top-Left status/toasts never overlap it
        int mode_w = 0;
        int mode_h = 0;
        if (mp.visible && !mp.title.empty()) {
            std::size_t mchars = mp.title.size();
            mchars = std::max(mchars, mp.subtitle.size());
            mchars = std::max(mchars, mp.role_banner.size());
            if (mp.progress_fraction >= 0.0f) mchars = std::max(mchars, mp.progress_label.size() + 4);
            for (const auto& s : mp.scoreboard_lines) mchars = std::max(mchars, s.size());
            mode_w = std::min(w - kMargin * 2, std::max(260, static_cast<int>(mchars) * 9 + kPad * 2 + 18));
            const int mlines = 1 +
                               (mp.subtitle.empty() ? 0 : 1) +
                               (mp.role_banner.empty() ? 0 : 1) +
                               (mp.progress_fraction >= 0.0f ? 1 : 0) +
                               static_cast<int>(mp.scoreboard_lines.size());
            mode_h = mlines * kLineHeight + kPad * 2 + 6;
        }
        const int left_max_w = (mode_w > 0)
                                   ? std::max(260, w - mode_w - kMargin * 3)
                                   : std::max(300, w - kMargin * 2);

        // 1. TOP-LEFT QUADRANT: Session Status Pill + Color-Coded Event Toast Feed
        int left_y = kMargin;
        int left_right = 0; // how far right the status and messages reach
        int sx = kMargin;
        // First, so a wide mode panel can cover the end of the status but not this. It has room for 3 digits, so the
        // status stays where it is.
        if (fps > 0) {
            const std::string fps_text = Framerate::text(fps);
            const std::string widest = fps_text.size() < 7 ? "000 FPS" : fps_text;
            SIZE fsz{};
            GetTextExtentPoint32A(target_dc, widest.c_str(), static_cast<int>(widest.size()), &fsz);
            const int fw = static_cast<int>(fsz.cx) + kPad * 2 + 2;
            const int fh = kLineHeight + 12;
            draw_card(target_dc, kMargin, kMargin, fw, fh, RGB(184, 204, 230));
            draw_shadow_text(target_dc, kMargin + kPad + 2, kMargin + 6, fps_text, RGB(242, 247, 255), kMargin + fw);
            left_y = kMargin + fh + 6;
            left_right = kMargin + fw;
            sx = left_right + 6;
        }
        if (!status.empty()) {
            COLORREF scol = RGB(166, 255, 77);
            if (status.find("CONNECTING") != std::string::npos) scol = RGB(255, 200, 56);
            else if (status.find("STANDBY") != std::string::npos) scol = RGB(164, 180, 204);
            SIZE ssz{};
            GetTextExtentPoint32A(target_dc, status.c_str(), static_cast<int>(status.size()), &ssz);
            const int sw = std::min(left_max_w - (sx - kMargin), std::max(200, static_cast<int>(ssz.cx) + kPad * 2 + 24));
            const int sh = kLineHeight + 12;
            draw_card(target_dc, sx, kMargin, sw, sh, scol);
            HBRUSH dot_br = CreateSolidBrush(scol);
            HPEN dot_pen = CreatePen(PS_SOLID, 1, scol);
            HGDIOBJ old_dp = SelectObject(target_dc, dot_pen);
            HGDIOBJ old_db = SelectObject(target_dc, dot_br);
            Ellipse(target_dc, sx + 12, kMargin + 10, sx + 21, kMargin + 19);
            SelectObject(target_dc, old_db);
            SelectObject(target_dc, old_dp);
            DeleteObject(dot_br);
            DeleteObject(dot_pen);
            draw_shadow_text(target_dc, sx + 28, kMargin + 6, status, scol, sx + sw - 8);
            left_y = kMargin + sh + 6;
            left_right = sx + sw;
        }
        // The chat box, which the radar sits above when they would overlap
        const bool has_chips = !chat.mask_input && !chat.autocomplete_matches.empty();
        const int clines = 3 + std::max<int>(1, static_cast<int>(chat.recent_lines.size())) + (has_chips ? 1 : 0);
        const int chat_right = w - ability_ammo_width(w); // the game's abilities and ammo are right of this
        const int cw = std::min(760, chat_right - kMargin);
        const int ch = clines * kLineHeight + kPad * 2 + 12;
        const int cx = std::min((w - cw) / 2, chat_right - cw);
        const int cy0 = std::max(64, h - ch - 48);

        // The radar goes at the left edge, above the game's speech box. The game's abilities and ammo are at the right.
        constexpr int kRadarCardHeight = kRadarSize + 22;
        const bool chat_in_way = chat.open && cx < kMargin + kRadarSize + 12;
        const int speech_top = speech_box_top(h);
        const int radar_y = radar_top(chat_in_way ? std::min(cy0, speech_top) : speech_top, kRadarCardHeight);
        const bool has_radar = radar_shown(mp, qmenu) && radar_y >= left_y + kMessageRoom &&
                               !card_reaches_radar(w - kMargin - mode_w, kMargin + mode_h, kMargin + kRadarSize + 4, radar_y);
        const int toast_max_y = has_radar ? radar_y - 6 : h - 54;
        for (const auto& l : lines) {
            if (left_y + kLineHeight + 4 > toast_max_y) break;
            const COLORREF fc = classify_feed_rgb(l);
            SIZE lsz{};
            GetTextExtentPoint32A(target_dc, l.c_str(), static_cast<int>(l.size()), &lsz);
            const int tw = std::min(left_max_w, std::max(180, static_cast<int>(lsz.cx) + 22));
            const int th = kLineHeight + 4;
            RECT tbg{kMargin, left_y, kMargin + tw, left_y + th};
            HBRUSH tbbr = CreateSolidBrush(RGB(11, 14, 26));
            FillRect(target_dc, &tbg, tbbr);
            DeleteObject(tbbr);
            RECT tbar{kMargin, left_y, kMargin + 3, left_y + th};
            HBRUSH tbr = CreateSolidBrush(fc);
            FillRect(target_dc, &tbar, tbr);
            DeleteObject(tbr);
            draw_shadow_text(target_dc, kMargin + 10, left_y + 2, l, fc, kMargin + tw - 6);
            left_y += th + 3;
            left_right = std::max(left_right, kMargin + tw);
        }

        // 2. TOP-RIGHT QUADRANT: Gamemode Card (Title, Subtitle, Role, Progress Bar, Scoreboard)
        if (mp.visible && !mp.title.empty()) {
            const bool has_bar = mp.progress_fraction >= 0.0f;
            const int mx = std::max(kMargin, w - mode_w - kMargin);
            const int my = kMargin;
            const int mright = mx + mode_w - kPad;
            draw_card(target_dc, mx, my, mode_w, mode_h, accent_rgb);

            int cy = my + kPad;
            RECT tband{mx + 4, my + 1, mx + mode_w - 1, cy + kLineHeight + 2};
            HBRUSH tbr = CreateSolidBrush(header_tint);
            FillRect(target_dc, &tband, tbr);
            DeleteObject(tbr);
            draw_shadow_text(target_dc, mx + kPad + 2, cy, mp.title, accent_rgb, mright);
            cy += kLineHeight + 4;
            if (!mp.subtitle.empty()) {
                draw_shadow_text(target_dc, mx + kPad + 2, cy, mp.subtitle, RGB(242, 247, 255), mright);
                cy += kLineHeight;
            }
            if (!mp.role_banner.empty()) {
                draw_shadow_text(target_dc, mx + kPad + 2, cy, mp.role_banner, accent_rgb, mright);
                cy += kLineHeight;
            }
            if (has_bar) {
                const int bx = mx + kPad + 2;
                const int bw = std::max(120, mright - bx);
                const int bh = 15;
                RECT track{bx, cy + 2, bx + bw, cy + 2 + bh};
                HBRUSH trk_br = CreateSolidBrush(RGB(22, 30, 48));
                FillRect(target_dc, &track, trk_br);
                DeleteObject(trk_br);
                const float frac = std::max(0.0f, std::min(1.0f, mp.progress_fraction));
                const int fill_w = static_cast<int>(static_cast<float>(bw) * frac);
                if (fill_w > 0) {
                    RECT fill{bx, cy + 2, bx + fill_w, cy + 2 + bh};
                    HBRUSH fbr = CreateSolidBrush(accent_rgb);
                    FillRect(target_dc, &fill, fbr);
                    DeleteObject(fbr);
                }
                HPEN pb_pen = CreatePen(PS_SOLID, 1, accent_rgb);
                HGDIOBJ old_pbp = SelectObject(target_dc, pb_pen);
                HGDIOBJ old_pbb = SelectObject(target_dc, GetStockObject(NULL_BRUSH));
                Rectangle(target_dc, bx, cy + 2, bx + bw, cy + 2 + bh);
                SelectObject(target_dc, old_pbb);
                SelectObject(target_dc, old_pbp);
                DeleteObject(pb_pen);
                if (!mp.progress_label.empty()) {
                    if (small_font_) SelectObject(target_dc, small_font_);
                    SIZE psz{};
                    GetTextExtentPoint32A(target_dc, mp.progress_label.c_str(), static_cast<int>(mp.progress_label.size()), &psz);
                    const int plx = bx + std::max(4, (bw - static_cast<int>(psz.cx)) / 2);
                    RECT pback{std::max(bx + 2, plx - 4), cy + 3, std::min(bx + bw - 2, plx + static_cast<int>(psz.cx) + 4), cy + 1 + bh};
                    HBRUSH pbb = CreateSolidBrush(RGB(10, 14, 24));
                    FillRect(target_dc, &pback, pbb);
                    DeleteObject(pbb);
                    draw_shadow_text(target_dc, plx, cy + 2, mp.progress_label, RGB(255, 255, 255), bx + bw - 4);
                    if (font_) SelectObject(target_dc, font_);
                }
                cy += kLineHeight;
            }
            for (std::size_t idx = 0; idx < mp.scoreboard_lines.size(); ++idx) {
                const auto& s = mp.scoreboard_lines[idx];
                if (static_cast<int>(idx) == mp.local_rank_index) {
                    RECT hl{mx + kPad, cy - 1, mright, cy + kLineHeight - 1};
                    HBRUSH hlbr = CreateSolidBrush(RGB(26, 38, 56));
                    FillRect(target_dc, &hl, hlbr);
                    DeleteObject(hlbr);
                }
                COLORREF sc = RGB(218, 236, 255);
                if (s.rfind("1. ", 0) == 0) sc = RGB(255, 220, 76);
                else if (s.rfind("2. ", 0) == 0) sc = RGB(218, 230, 245);
                else if (s.rfind("3. ", 0) == 0) sc = RGB(236, 174, 112);
                draw_shadow_text(target_dc, mx + kPad + 2, cy, s, sc, mright);
                cy += kLineHeight;
            }
        }

        // 3. LEFT EDGE: Graphical Psychic Compass Mini-Radar, under the alert and any open menu
        if (has_radar) {
            const int rx0 = kMargin + 2;
            const int ry0 = radar_y + 2;
            const int rcx = rx0 + kRadarSize / 2;
            const int rcy = ry0 + kRadarSize / 2;
            const int rad = kRadarSize / 2 - 6;

            // Framed dark compass card + top accent bar + footer divider
            RECT rcard{rx0 - 2, ry0 - 2, rx0 + kRadarSize + 2, ry0 + kRadarSize + 20};
            HBRUSH rcard_br = CreateSolidBrush(RGB(12, 16, 30));
            FillRect(target_dc, &rcard, rcard_br);
            DeleteObject(rcard_br);
            RECT rtop{rx0 - 2, ry0 - 2, rx0 + kRadarSize + 2, ry0 + 1};
            HBRUSH rtop_br = CreateSolidBrush(accent_rgb);
            FillRect(target_dc, &rtop, rtop_br);
            DeleteObject(rtop_br);
            RECT rfdiv{rx0 - 1, ry0 + kRadarSize + 1, rx0 + kRadarSize + 1, ry0 + kRadarSize + 2};
            HBRUSH rf_br = CreateSolidBrush(RGB(48, 68, 96));
            FillRect(target_dc, &rfdiv, rf_br);
            DeleteObject(rf_br);

            HPEN ring_pen = CreatePen(PS_SOLID, 1, accent_rgb);
            HPEN dim_pen = CreatePen(PS_SOLID, 1, RGB(58, 86, 112));
            HBRUSH rad_bg = CreateSolidBrush(RGB(14, 20, 36));
            HGDIOBJ op = SelectObject(target_dc, ring_pen);
            HGDIOBJ ob = SelectObject(target_dc, rad_bg);
            Ellipse(target_dc, rcx - rad, rcy - rad, rcx + rad, rcy + rad);
            SelectObject(target_dc, dim_pen);
            SelectObject(target_dc, GetStockObject(NULL_BRUSH));
            Ellipse(target_dc, rcx - rad / 2, rcy - rad / 2, rcx + rad / 2, rcy + rad / 2);
            MoveToEx(target_dc, rcx - rad + 2, rcy, nullptr);
            LineTo(target_dc, rcx + rad - 2, rcy);
            MoveToEx(target_dc, rcx, rcy - rad + 2, nullptr);
            LineTo(target_dc, rcx, rcy + rad - 2);

            // Character facing relative to the camera.
            const float hx = mp.radar_heading_x, hy = mp.radar_heading_y;
            const auto point = [&](float x, float y) -> POINT {
                return {rcx + static_cast<LONG>(std::lround(x)), rcy + static_cast<LONG>(std::lround(y))};
            };
            POINT tri[3] = {point(hx * 6, -hy * 6), point(-hx * 4 - hy * 4, hy * 4 - hx * 4),
                            point(-hx * 4 + hy * 4, hy * 4 + hx * 4)};
            HBRUSH me_br = CreateSolidBrush(RGB(166, 255, 77));
            SelectObject(target_dc, me_br);
            Polygon(target_dc, tri, 3);
            SelectObject(target_dc, GetStockObject(NULL_BRUSH));
            DeleteObject(me_br);

            // Forward "^" caret + 24M scale tag
            if (small_font_) SelectObject(target_dc, small_font_);
            draw_shadow_text(target_dc, rcx - 3, rcy - rad - 1, "^", accent_rgb);
            draw_shadow_text(target_dc, rx0 + kRadarSize - 25, ry0 + 2, "24M", RGB(144, 174, 202));
            // Distinct blip shapes: Diamond (ping/objective), Warning Triangle (seeker/bomb), Circle (ally)
            const bool show_ally_tags = (mp.radar_blips.size() <= 5);
            for (const auto& blip : mp.radar_blips) {
                const int bx = rcx + static_cast<int>(blip.rel_x * static_cast<float>(rad - 4));
                const int by = rcy - static_cast<int>(blip.rel_y * static_cast<float>(rad - 4));
                const int br = blip.is_ping ? 5 : (blip.is_seeker ? 5 : 3);
                const COLORREF bcol = RGB(
                    static_cast<int>(std::max(0.0f, std::min(1.0f, blip.r)) * 255.0f),
                    static_cast<int>(std::max(0.0f, std::min(1.0f, blip.g)) * 255.0f),
                    static_cast<int>(std::max(0.0f, std::min(1.0f, blip.b)) * 255.0f));
                HPEN bpen = CreatePen(PS_SOLID, 1, bcol);
                HBRUSH bbr = CreateSolidBrush(bcol);
                HGDIOBJ prev_pen = SelectObject(target_dc, bpen);
                if (blip.is_ping || blip.is_seeker) {
                    SelectObject(target_dc, GetStockObject(NULL_BRUSH));
                    Ellipse(target_dc, bx - br - 3, by - br - 3, bx + br + 3, by + br + 3);
                }
                SelectObject(target_dc, bbr);
                if (blip.is_ping) {
                    POINT dmd[4] = {{bx, by - br - 1}, {bx + br + 1, by}, {bx, by + br + 1}, {bx - br - 1, by}};
                    Polygon(target_dc, dmd, 4);
                } else if (blip.is_seeker) {
                    POINT wtri[3] = {{bx, by - br - 1}, {bx - br, by + br}, {bx + br, by + br}};
                    Polygon(target_dc, wtri, 3);
                } else {
                    Ellipse(target_dc, bx - br, by - br, bx + br, by + br);
                }
                SelectObject(target_dc, GetStockObject(NULL_BRUSH));
                SelectObject(target_dc, prev_pen);
                DeleteObject(bbr);
                DeleteObject(bpen);
                if (!blip.label.empty() && (blip.is_ping || blip.is_seeker || show_ally_tags)) {
                    const std::size_t mlen = (blip.is_ping || blip.is_seeker) ? 7u : 3u;
                    const std::string short_lbl = blip.label.size() > mlen ? blip.label.substr(0, mlen) : blip.label;
                    const int ly_clamped = std::max(ry0 + 12, std::min(by - br - 13, ry0 + kRadarSize - 15));
                    draw_shadow_text(target_dc, std::max(rx0, bx - 16), ly_clamped, short_lbl, bcol, rx0 + kRadarSize + 4);
                }
            }
            if (font_) SelectObject(target_dc, font_);

            SelectObject(target_dc, ob);
            SelectObject(target_dc, op);
            DeleteObject(rad_bg);
            DeleteObject(ring_pen);
            DeleteObject(dim_pen);

            if (!mp.radar_footer.empty()) {
                if (small_font_) SelectObject(target_dc, small_font_);
                draw_shadow_text(target_dc, rx0 + 2, ry0 + kRadarSize + 4, mp.radar_footer, accent_rgb, rx0 + kRadarSize + 8);
                if (font_) SelectObject(target_dc, font_);
            }
        }

        // First person's crosshair: four short lines around the middle, and a bar under it while dusting
        if (mp.visible && mp.crosshair > 0 && !qmenu.open && !chat.open) {
            const int mx = w / 2, my = h / 2;
            const bool ready = mp.crosshair == 2;
            const int gap = ready ? 3 : 4;
            const auto bar = [&](int x, int y, int bw, int bh) {
                const RECT edge{x - 1, y - 1, x + bw + 1, y + bh + 1};
                HBRUSH dark = CreateSolidBrush(RGB(20, 20, 20));
                FillRect(target_dc, &edge, dark);
                DeleteObject(dark);
                const RECT line{x, y, x + bw, y + bh};
                HBRUSH light = CreateSolidBrush(ready ? RGB(255, 212, 62) : RGB(255, 255, 255));
                FillRect(target_dc, &line, light);
                DeleteObject(light);
            };
            bar(mx - gap - 5, my, 5, 1);
            bar(mx + gap + 1, my, 5, 1);
            bar(mx, my - gap - 5, 1, 5);
            bar(mx, my + gap + 1, 1, 5);
            if (mp.crosshair_fill > 0.0f) bar(mx - 16, my + 16, std::max(1, static_cast<int>(32.0f * mp.crosshair_fill)), 3);
        }

        // 4. TOP-CENTER: Urgent Alert Banner
        if (mp.visible && !mp.center_alert.empty()) {
            SIZE asz{};
            GetTextExtentPoint32A(target_dc, mp.center_alert.c_str(), static_cast<int>(mp.center_alert.size()), &asz);
            const int aw = std::min(w - kMargin * 2, static_cast<int>(asz.cx) + 32);
            const int ah = kLineHeight + 12;
            const int ax = (w - aw) / 2;
            int ay = (w > 980) ? kMargin : (kMargin + kLineHeight + 18);
            if (ax < left_right + 8 && ay < left_y) ay = left_y + 4; // don't cover the status or messages
            draw_card(target_dc, ax, ay, aw, ah, accent_rgb);
            RECT aband{ax + 4, ay + 1, ax + aw - 1, ay + ah - 1};
            HBRUSH abr = CreateSolidBrush(header_tint);
            FillRect(target_dc, &aband, abr);
            DeleteObject(abr);
            draw_shadow_text(target_dc, ax + 16, ay + 6, mp.center_alert, accent_rgb, ax + aw - 8);
        }

        // 5. CENTERED MODALS: TAB Player Roster, Chat Input, Quick-Action Menu, Emote Wheel
        if (!roster.empty()) {
            std::size_t rchars = 36;
            for (const auto& r : roster) rchars = std::max(rchars, r.size());
            const int rw = std::min(w - kMargin * 4, std::max(420, static_cast<int>(rchars) * 9 + kPad * 2 + 24));
            const int rh = static_cast<int>(roster.size()) * kLineHeight + kPad * 2 + 4;
            const int rx = (w - rw) / 2;
            const int ry = std::max(64, (h - rh) / 2);
            const int rright = rx + rw - kPad;
            draw_card(target_dc, rx, ry, rw, rh, accent_rgb);
            int y = ry + kPad;
            for (std::size_t ridx = 0; ridx < roster.size(); ++ridx) {
                const auto& r = roster[ridx];
                const bool is_hdr = (ridx == 0);
                const bool is_ftr = (ridx + 1 == roster.size() && roster.size() > 1);
                if (is_hdr) {
                    RECT rband{rx + 4, y - 1, rx + rw - 1, y + kLineHeight + 1};
                    HBRUSH rbr = CreateSolidBrush(header_tint);
                    FillRect(target_dc, &rband, rbr);
                    DeleteObject(rbr);
                    draw_shadow_text(target_dc, rx + kPad + 4, y, r, accent_rgb, rright);
                } else if (is_ftr) {
                    RECT fdiv{rx + kPad, y, rright, y + 1};
                    HBRUSH dbr = CreateSolidBrush(RGB(64, 84, 114));
                    FillRect(target_dc, &fdiv, dbr);
                    DeleteObject(dbr);
                    if (small_font_) SelectObject(target_dc, small_font_);
                    draw_shadow_text(target_dc, rx + kPad + 4, y + 2, r, RGB(176, 212, 240), rright);
                    if (font_) SelectObject(target_dc, font_);
                } else {
                    const bool is_you = (r.find("[YOU]") != std::string::npos);
                    if (is_you) {
                        RECT yband{rx + kPad, y - 1, rright, y + kLineHeight - 1};
                        HBRUSH ybr = CreateSolidBrush(RGB(26, 42, 54));
                        FillRect(target_dc, &yband, ybr);
                        DeleteObject(ybr);
                        RECT ybar{rx + kPad, y - 1, rx + kPad + 3, y + kLineHeight - 1};
                        HBRUSH ybar_br = CreateSolidBrush(accent_rgb);
                        FillRect(target_dc, &ybar, ybar_br);
                        DeleteObject(ybar_br);
                    } else if (ridx % 2 == 0) {
                        RECT zband{rx + kPad, y - 1, rright, y + kLineHeight - 1};
                        HBRUSH zbr = CreateSolidBrush(RGB(16, 20, 34));
                        FillRect(target_dc, &zband, zbr);
                        DeleteObject(zbr);
                    }
                    draw_shadow_text(target_dc, rx + kPad + 6, y, r, is_you ? RGB(255, 255, 240) : RGB(196, 232, 255), rright);
                }
                y += kLineHeight;
            }
        }
        if (chat.open) {
            const bool is_pw = chat.mask_input;
            const bool is_cmd = !is_pw && !chat.input_text.empty() && chat.input_text[0] == '/';
            const COLORREF chat_col = is_pw ? RGB(255, 196, 68) : (is_cmd ? RGB(98, 240, 255) : accent_rgb);
            const COLORREF chat_tint = is_pw ? RGB(48, 36, 16) : (is_cmd ? RGB(16, 38, 48) : header_tint);
            const int cright = cx + cw - kPad;
            draw_card(target_dc, cx, cy0, cw, ch, chat_col);
            int y = cy0 + kPad;
            RECT cband{cx + 4, y - 1, cx + cw - 1, y + kLineHeight + 1};
            HBRUSH cbr = CreateSolidBrush(chat_tint);
            FillRect(target_dc, &cband, cbr);
            DeleteObject(cbr);
            const std::string ctitle = !chat.prompt_title.empty()
                                           ? chat.prompt_title
                                           : (is_cmd ? "SLASH COMMAND CONSOLE" : "IN-GAME CHAT & COMMANDS");
            draw_shadow_text(target_dc, cx + kPad + 4, y, ctitle, chat_col, cright);
            y += kLineHeight + 2;
            if (chat.recent_lines.empty()) {
                draw_shadow_text(target_dc, cx + kPad + 4, y, "No recent messages. Type to chat or /help for commands.",
                                 RGB(152, 174, 198), cright);
                y += kLineHeight;
            } else {
                for (const auto& cl : chat.recent_lines) {
                    draw_shadow_text(target_dc, cx + kPad + 4, y, cl, classify_feed_rgb(cl), cright);
                    y += kLineHeight;
                }
            }
            RECT ibox{cx + kPad, y - 1, cright, y + kLineHeight + 1};
            HBRUSH ibr = CreateSolidBrush(RGB(20, 28, 48));
            FillRect(target_dc, &ibox, ibr);
            DeleteObject(ibr);
            HPEN ipen = CreatePen(PS_SOLID, 1, chat_col);
            HGDIOBJ oip = SelectObject(target_dc, ipen);
            HGDIOBJ oib = SelectObject(target_dc, GetStockObject(NULL_BRUSH));
            Rectangle(target_dc, ibox.left, ibox.top, ibox.right, ibox.bottom);
            SelectObject(target_dc, oib);
            SelectObject(target_dc, oip);
            DeleteObject(ipen);

            const std::string shown_in = is_pw ? std::string(chat.input_text.size(), '*') : chat.input_text;
            std::string prompt = "> " + shown_in + "_";
            const std::size_t max_chars_in = static_cast<std::size_t>(std::max(14, (cright - (cx + kPad) - 14) / 9));
            const bool clipped_in = (prompt.size() > max_chars_in);
            if (clipped_in) {
                prompt = "> " + prompt.substr(prompt.size() - (max_chars_in - 2));
            }
            draw_shadow_text(target_dc, cx + kPad + 6, y, prompt,
                             is_pw ? RGB(255, 224, 128) : (is_cmd ? RGB(140, 248, 255) : RGB(255, 255, 255)),
                             cright - 4);
            if (chat.input_text.empty()) {
                SIZE ps_sz{};
                GetTextExtentPoint32A(target_dc, prompt.c_str(), static_cast<int>(prompt.size()), &ps_sz);
                const std::string ph = is_pw ? "ENTER SERVER PASSWORD..." : "TYPE MESSAGE OR /COMMAND...";
                draw_shadow_text(target_dc, cx + kPad + 10 + static_cast<int>(ps_sz.cx), y, ph,
                                 RGB(124, 146, 174), cright - 4);
            } else if (!is_pw && !clipped_in && !chat.ghost_suffix.empty()) {
                const std::string typed_pfx = "> " + shown_in;
                SIZE tp_sz{};
                GetTextExtentPoint32A(target_dc, typed_pfx.c_str(), static_cast<int>(typed_pfx.size()), &tp_sz);
                draw_shadow_text(target_dc, cx + kPad + 6 + static_cast<int>(tp_sz.cx), y, chat.ghost_suffix,
                                 RGB(102, 178, 206), cright - 4);
            }
            y += kLineHeight + 2;
            if (has_chips) {
                if (small_font_) SelectObject(target_dc, small_font_);
                int chip_x = cx + kPad + 4;
                for (std::size_t ci = 0; ci < chat.autocomplete_matches.size(); ++ci) {
                    const std::string& cand = chat.autocomplete_matches[ci];
                    SIZE csz{};
                    GetTextExtentPoint32A(target_dc, cand.c_str(), static_cast<int>(cand.size()), &csz);
                    const int cw_chip = static_cast<int>(csz.cx) + 12;
                    if (chip_x + cw_chip > cright) break;
                    const bool act = (static_cast<int>(ci) == chat.autocomplete_index);
                    RECT crct{chip_x, y + 1, chip_x + cw_chip, y + kLineHeight - 2};
                    HBRUSH chbr = CreateSolidBrush(act ? RGB(26, 62, 82) : RGB(18, 26, 44));
                    FillRect(target_dc, &crct, chbr);
                    DeleteObject(chbr);
                    HPEN chpen = CreatePen(PS_SOLID, 1, act ? chat_col : RGB(58, 84, 114));
                    HGDIOBJ ocp = SelectObject(target_dc, chpen);
                    HGDIOBJ ocb = SelectObject(target_dc, GetStockObject(NULL_BRUSH));
                    Rectangle(target_dc, crct.left, crct.top, crct.right, crct.bottom);
                    SelectObject(target_dc, ocb);
                    SelectObject(target_dc, ocp);
                    DeleteObject(chpen);
                    draw_shadow_text(target_dc, chip_x + 6, y + 2, cand,
                                     act ? RGB(180, 252, 255) : RGB(176, 212, 240), crct.right - 2);
                    chip_x += cw_chip + 6;
                }
                if (font_) SelectObject(target_dc, font_);
                y += kLineHeight;
            }
            if (small_font_) SelectObject(target_dc, small_font_);
            draw_shadow_text(target_dc, cx + kPad + 4, y, chat.hint_line, RGB(176, 212, 240), cright);
            if (font_) SelectObject(target_dc, font_);
        }
        if (qmenu.open && !qmenu.items.empty()) {
            const std::size_t qtotal = qmenu.items.size();
            const std::size_t qmax = std::min<std::size_t>(qtotal, 14);
            std::size_t qchars = std::max(qmenu.title.size() + 4, qmenu.footer_hint.size() + 10);
            for (std::size_t idx = 0; idx < qtotal; ++idx) {
                std::size_t rlen = qmenu.items[idx].size() + (qmenu.notice ? 3 : 10);
                if (idx < qmenu.shortcuts.size() && !qmenu.shortcuts[idx].empty()) {
                    rlen += qmenu.shortcuts[idx].size() + 4;
                }
                qchars = std::max(qchars, rlen);
            }
            if (qmenu.steady) qchars = std::max<std::size_t>(qchars, 72);
            int qw = std::min(w - kMargin * 4, std::max(qmenu.notice ? 300 : 460, static_cast<int>(qchars) * 9 + kPad * 2 + 24));
            // Docked menus keep to the left 42% of the screen, so the middle stays clear
            if (qmenu.dock_left && !qmenu.notice) qw = std::min(qw, w * 42 / 100);
            // Group titles, when the whole list fits with them. A list that scrolls only gets lines.
            constexpr int kTitleHeight = 18;
            const int titles_h = qmenu.section_titles() * kTitleHeight;
            const int rows_h = (static_cast<int>(qmax) + (qmenu.subtitle.empty() ? 2 : 3)) * kLineHeight + kPad * 2 - 2 +
                               (qmenu.tabs.empty() ? 0 : kLineHeight + 4);
            const bool show_titles = titles_h > 0 && qtotal == qmax && rows_h + titles_h <= h - 64;
            // Space between the groups, and under their titles, when that fits too
            constexpr int kGroupGap = kLineHeight / 2;
            constexpr int kTitleGap = kLineHeight / 5;
            const int gaps_h = qmenu.section_gaps() * kGroupGap + qmenu.section_titles() * kTitleGap;
            const bool show_gaps = gaps_h > 0 && qtotal == qmax && (show_titles || titles_h == 0) &&
                                   rows_h + titles_h + gaps_h <= h - 64;
            // The rules pop-up is read, not picked from: a mark and a little space for each sentence
            constexpr int kNoteGap = kLineHeight / 3;
            const int note_indent = qmenu.notice ? 16 : 0;
            const int qh = rows_h + (show_titles ? titles_h : 0) + (show_gaps ? gaps_h : 0) +
                           (qmenu.notice ? qmenu.notice_gaps() * kNoteGap : 0);
            const int qx = qmenu.dock_left ? std::max(kMargin * 2, w * 4 / 100) : (w - qw) / 2;
            const int qy0 = qmenu.steady ? std::max(56, std::min((h - qh) / 2, h / 6)) : std::max(56, (h - qh) / 2);
            const int qright = qx + qw - kPad;
            draw_card(target_dc, qx, qy0, qw, qh, accent_rgb);
            int y = qy0 + kPad;
            RECT mband{qx + 4, y - 1, qx + qw - 1, y + kLineHeight + 1};
            HBRUSH mbr = CreateSolidBrush(header_tint);
            FillRect(target_dc, &mband, mbr);
            DeleteObject(mbr);
            draw_shadow_text(target_dc, qx + kPad + 4, y, qmenu.title, accent_rgb, qright);
            y += kLineHeight + 2;
            if (!qmenu.tabs.empty()) {
                if (small_font_) SelectObject(target_dc, small_font_);
                int tab_x = qx + kPad;
                for (std::size_t ti = 0; ti < qmenu.tabs.size(); ++ti) {
                    const std::string& tab = qmenu.tabs[ti];
                    const bool on = static_cast<int>(ti) == qmenu.tab_index;
                    SIZE tsz{};
                    GetTextExtentPoint32A(target_dc, tab.c_str(), static_cast<int>(tab.size()), &tsz);
                    const int tw = static_cast<int>(tsz.cx) + 14;
                    if (tab_x + tw > qright) break;
                    if (on) {
                        RECT tr{tab_x, y, tab_x + tw, y + kLineHeight};
                        HBRUSH tbr = CreateSolidBrush(RGB(28, 44, 62));
                        FillRect(target_dc, &tr, tbr);
                        DeleteObject(tbr);
                        RECT tl{tab_x, y + kLineHeight - 2, tab_x + tw, y + kLineHeight};
                        HBRUSH tlb = CreateSolidBrush(accent_rgb);
                        FillRect(target_dc, &tl, tlb);
                        DeleteObject(tlb);
                    }
                    draw_shadow_text(target_dc, tab_x + 7, y + 2, tab, on ? RGB(255, 255, 255) : RGB(142, 164, 190), qright);
                    tab_x += tw + 2;
                }
                RECT line{qx + kPad, y + kLineHeight, qright, y + kLineHeight + 1};
                HBRUSH lbr = CreateSolidBrush(RGB(54, 78, 106));
                FillRect(target_dc, &line, lbr);
                DeleteObject(lbr);
                if (font_) SelectObject(target_dc, font_);
                y += kLineHeight + 4;
            }
            if (!qmenu.subtitle.empty()) {
                if (small_font_) SelectObject(target_dc, small_font_);
                draw_shadow_text(target_dc, qx + kPad + 4, y + 1, qmenu.subtitle, RGB(188, 224, 250), qright);
                if (font_) SelectObject(target_dc, font_);
                y += kLineHeight;
            }
            std::size_t qstart = 0;
            if (qtotal > qmax) {
                const int sel_c = std::clamp(qmenu.selected_index, 0, static_cast<int>(qtotal) - 1);
                int s = sel_c - static_cast<int>(qmax) / 2;
                if (s < 0) s = 0;
                if (s + static_cast<int>(qmax) > static_cast<int>(qtotal)) {
                    s = static_cast<int>(qtotal) - static_cast<int>(qmax);
                }
                qstart = static_cast<std::size_t>(s);
            }
            const std::size_t qend = qstart + qmax;
            const int qlist_top = y;
            const int qtext_right = (qtotal > qmax) ? (qright - 12) : qright;
            for (std::size_t idx = qstart; idx < qend; ++idx) {
                const bool new_group = idx < qmenu.section_breaks.size() && !qmenu.section_breaks[idx].empty();
                const int gap = new_group && show_gaps && idx > 0 ? kGroupGap : 0;
                y += gap;
                const bool continued = qmenu.notice && qmenu.items[idx].rfind("  ", 0) == 0;
                if (qmenu.notice && !continued && idx > qstart) y += kNoteGap;
                if (new_group && show_titles && qmenu.section_breaks[idx].size() > 1) {
                    const std::string& group = qmenu.section_breaks[idx];
                    if (small_font_) SelectObject(target_dc, small_font_);
                    SIZE gsz{};
                    GetTextExtentPoint32A(target_dc, group.c_str(), static_cast<int>(group.size()), &gsz);
                    draw_shadow_text(target_dc, qx + kPad + 4, y + 3, group, accent_rgb, qtext_right);
                    if (font_) SelectObject(target_dc, font_);
                    RECT sdiv{qx + kPad + 10 + static_cast<int>(gsz.cx), y + 10, qtext_right, y + 11};
                    HBRUSH sdbr = CreateSolidBrush(RGB(54, 78, 106));
                    FillRect(target_dc, &sdiv, sdbr);
                    DeleteObject(sdbr);
                    y += kTitleHeight + (show_gaps ? kTitleGap : 0);
                } else if (new_group && idx > qstart) {
                    RECT sdiv{qx + kPad, y - 1 - gap / 2, qtext_right, y - gap / 2};
                    HBRUSH sdbr = CreateSolidBrush(RGB(54, 78, 106));
                    FillRect(target_dc, &sdiv, sdbr);
                    DeleteObject(sdbr);
                }
                const bool sel = (static_cast<int>(idx) == qmenu.selected_index);
                const bool is_confirm = (qmenu.items[idx].rfind("CONFIRM:", 0) == 0);
                if (sel) {
                    RECT hl{qx + kPad, y - 1, qtext_right, y + kLineHeight - 1};
                    HBRUSH hlbr = CreateSolidBrush(is_confirm ? RGB(74, 24, 28) : RGB(28, 44, 62));
                    FillRect(target_dc, &hl, hlbr);
                    DeleteObject(hlbr);
                    RECT hbar{qx + kPad, y - 1, qx + kPad + 3, y + kLineHeight - 1};
                    HBRUSH hbar_br = CreateSolidBrush(is_confirm ? RGB(255, 86, 86) : accent_rgb);
                    FillRect(target_dc, &hbar, hbar_br);
                    DeleteObject(hbar_br);
                } else if (idx % 2 == 1 && !qmenu.notice) {
                    RECT zhl{qx + kPad, y - 1, qtext_right, y + kLineHeight - 1};
                    HBRUSH zbr = CreateSolidBrush(RGB(15, 19, 32));
                    FillRect(target_dc, &zhl, zbr);
                    DeleteObject(zbr);
                }

                int row_right = qtext_right - 2;
                bool pill_shown = false;
                auto draw_win_pill = [&](const std::string& ptxt, COLORREF fg, COLORREF bg_fill, COLORREF bdr) {
                    if (small_font_) SelectObject(target_dc, small_font_);
                    SIZE psz{};
                    GetTextExtentPoint32A(target_dc, ptxt.c_str(), static_cast<int>(ptxt.size()), &psz);
                    const int pw = static_cast<int>(psz.cx) + 10;
                    if (row_right - pw > qx + kPad + 110) {
                        RECT pr{row_right - pw, y + 1, row_right, y + kLineHeight - 3};
                        HBRUSH pbr = CreateSolidBrush(bg_fill);
                        FillRect(target_dc, &pr, pbr);
                        DeleteObject(pbr);
                        HPEN ppen = CreatePen(PS_SOLID, 1, bdr);
                        HGDIOBJ opp = SelectObject(target_dc, ppen);
                        HGDIOBJ opb = SelectObject(target_dc, GetStockObject(NULL_BRUSH));
                        Rectangle(target_dc, pr.left, pr.top, pr.right, pr.bottom);
                        SelectObject(target_dc, opb);
                        SelectObject(target_dc, opp);
                        DeleteObject(ppen);
                        draw_shadow_text(target_dc, pr.left + 5, y + 2, ptxt, fg, pr.right - 2);
                        row_right = pr.left - 6;
                        pill_shown = true;
                    }
                    if (font_) SelectObject(target_dc, font_);
                };
                const bool state_badge = idx < qmenu.shortcuts.size() && is_state_badge(qmenu.shortcuts[idx]);
                if (idx < qmenu.shortcuts.size() && !qmenu.shortcuts[idx].empty() && !state_badge) {
                    draw_win_pill("[" + qmenu.shortcuts[idx] + "]",
                                  sel ? accent_rgb : RGB(192, 218, 242),
                                  RGB(20, 30, 50),
                                  sel ? accent_rgb : RGB(62, 86, 118));
                }
                const std::string& lbl = qmenu.items[idx];
                const QuickMenuRow row_view = quick_menu_row(state_badge ? lbl + ": " + qmenu.shortcuts[idx] : lbl);
                pill_shown = false;
                switch (row_view.tone) {
                    case QuickMenuRow::Tone::Locked: draw_win_pill(row_view.tag, RGB(255, 92, 92), RGB(56, 20, 24), RGB(220, 74, 74)); break;
                    case QuickMenuRow::Tone::Ready: draw_win_pill(row_view.tag, RGB(166, 255, 82), RGB(26, 52, 26), RGB(126, 224, 68)); break;
                    case QuickMenuRow::Tone::Active: draw_win_pill(row_view.tag, RGB(255, 218, 72), RGB(54, 44, 18), RGB(226, 184, 54)); break;
                    case QuickMenuRow::Tone::OnRisky: draw_win_pill(row_view.tag, RGB(255, 112, 82), RGB(56, 26, 22), RGB(226, 88, 66)); break;
                    case QuickMenuRow::Tone::On: draw_win_pill(row_view.tag, RGB(144, 255, 108), RGB(22, 48, 26), RGB(112, 216, 84)); break;
                    case QuickMenuRow::Tone::Off: draw_win_pill(row_view.tag, RGB(154, 174, 198), RGB(24, 30, 44), RGB(76, 92, 116)); break;
                    case QuickMenuRow::Tone::None: break;
                }

                const COLORREF col = is_confirm ? RGB(255, 96, 96)
                                                : (sel ? RGB(255, 255, 255) : RGB(214, 228, 244));
                const std::string num_pfx = (qmenu.show_row_numbers && idx < 9) ? (std::to_string(idx + 1) + ". ") : "";
                const std::string row = num_pfx + (pill_shown ? row_view.text : lbl).substr(continued ? 2 : 0);
                if (qmenu.notice && !continued) {
                    RECT mark{qx + kPad + 10, y + kLineHeight / 2 - 3, qx + kPad + 15, y + kLineHeight / 2 + 2};
                    HBRUSH mark_br = CreateSolidBrush(accent_rgb);
                    FillRect(target_dc, &mark, mark_br);
                    DeleteObject(mark_br);
                }
                draw_shadow_text(target_dc, qx + kPad + 10 + note_indent, y, row, col, row_right);
                y += kLineHeight;
            }
            if (qtotal > qmax) {
                const int sb_x = qright - 7;
                const int sb_h = static_cast<int>(qmax) * kLineHeight;
                RECT trk{sb_x, qlist_top, sb_x + 4, qlist_top + sb_h};
                HBRUSH tbr = CreateSolidBrush(RGB(26, 36, 60));
                FillRect(target_dc, &trk, tbr);
                DeleteObject(tbr);
                const int thumb_h = std::max(18, (sb_h * static_cast<int>(qmax)) / static_cast<int>(qtotal));
                const int max_scroll = static_cast<int>(qtotal - qmax);
                const int thumb_y = qlist_top + ((sb_h - thumb_h) * static_cast<int>(qstart)) / std::max(1, max_scroll);
                RECT thb{sb_x, thumb_y, sb_x + 4, thumb_y + thumb_h};
                HBRUSH thbr = CreateSolidBrush(accent_rgb);
                FillRect(target_dc, &thb, thbr);
                DeleteObject(thbr);
                if (small_font_) SelectObject(target_dc, small_font_);
                if (qstart > 0) draw_shadow_text(target_dc, sb_x - 2, qlist_top - 11, "^", accent_rgb);
                if (qend < qtotal) draw_shadow_text(target_dc, sb_x - 2, qlist_top + sb_h - 1, "v", accent_rgb);
                if (font_) SelectObject(target_dc, font_);
            }
            if (small_font_) SelectObject(target_dc, small_font_);
            std::string fstr = qmenu.footer_hint;
            if (qtotal > qmax) {
                fstr = "[" + std::to_string(qstart + 1) + "-" + std::to_string(qend) +
                       "/" + std::to_string(qtotal) + "] " + fstr;
            }
            draw_shadow_text(target_dc, qx + kPad + 4, y + 2, fstr, RGB(176, 212, 240), qright);
            if (font_) SelectObject(target_dc, font_);
        }
        if (qmenu.emote_wheel.open && !qmenu.emote_wheel.labels.empty()) {
            const auto& ew = qmenu.emote_wheel;
            const int n = static_cast<int>(ew.labels.size());
            const int outer_r = 104;
            const int inner_r = 42;
            const int wcx = w / 2;
            const int wcy = std::max(outer_r + 24, (h - 48) / 2);
            constexpr double kPi = 3.14159265358979323846;
            const double slice_rad = (2.0 * kPi) / static_cast<double>(n);

            const COLORREF sel_fill = RGB(
                (GetRValue(accent_rgb) * 35 + 14 * 65) / 100,
                (GetGValue(accent_rgb) * 35 + 20 * 65) / 100,
                (GetBValue(accent_rgb) * 35 + 36 * 65) / 100);
            HPEN ring_pen = CreatePen(PS_SOLID, 1, accent_rgb);
            HPEN dim_pen = CreatePen(PS_SOLID, 1, RGB(54, 72, 102));
            HBRUSH bg_br = CreateSolidBrush(RGB(14, 20, 36));
            HBRUSH sel_br = CreateSolidBrush(sel_fill);
            HBRUSH ptr_br = CreateSolidBrush(accent_rgb);
            HGDIOBJ op = SelectObject(target_dc, dim_pen);
            HGDIOBJ ob = SelectObject(target_dc, bg_br);
            Ellipse(target_dc, wcx - outer_r - 5, wcy - outer_r - 5, wcx + outer_r + 5, wcy + outer_r + 5);

            for (int i = 0; i < n; ++i) {
                const bool sel = (i == ew.selected_index);
                const double a0 = -kPi * 0.5 + (static_cast<double>(i) - 0.5) * slice_rad + 0.02;
                const double a1 = -kPi * 0.5 + (static_cast<double>(i) + 0.5) * slice_rad - 0.02;
                const double ro = sel ? static_cast<double>(outer_r + 3) : static_cast<double>(outer_r);
                POINT poly[10];
                for (int s = 0; s < 5; ++s) {
                    const double a = a0 + (a1 - a0) * (static_cast<double>(s) / 4.0);
                    poly[s] = {wcx + static_cast<int>(std::cos(a) * ro), wcy + static_cast<int>(std::sin(a) * ro)};
                }
                for (int s = 0; s < 5; ++s) {
                    const double a = a1 - (a1 - a0) * (static_cast<double>(s) / 4.0);
                    poly[5 + s] = {wcx + static_cast<int>(std::cos(a) * inner_r), wcy + static_cast<int>(std::sin(a) * inner_r)};
                }
                SelectObject(target_dc, sel ? ring_pen : dim_pen);
                SelectObject(target_dc, sel ? sel_br : bg_br);
                Polygon(target_dc, poly, 10);
            }

            HBRUSH hub_br = CreateSolidBrush(RGB(12, 16, 28));
            SelectObject(target_dc, ring_pen);
            SelectObject(target_dc, hub_br);
            Ellipse(target_dc, wcx - inner_r, wcy - inner_r, wcx + inner_r, wcy + inner_r);
            if (ew.selected_index >= 0 && ew.selected_index < n) {
                const double pa = -kPi * 0.5 + static_cast<double>(ew.selected_index) * slice_rad;
                POINT ptri[3] = {
                    {wcx + static_cast<int>(std::cos(pa) * (inner_r + 8)), wcy + static_cast<int>(std::sin(pa) * (inner_r + 8))},
                    {wcx + static_cast<int>(std::cos(pa - 0.18) * (inner_r - 2)), wcy + static_cast<int>(std::sin(pa - 0.18) * (inner_r - 2))},
                    {wcx + static_cast<int>(std::cos(pa + 0.18) * (inner_r - 2)), wcy + static_cast<int>(std::sin(pa + 0.18) * (inner_r - 2))},
                };
                SelectObject(target_dc, ptr_br);
                Polygon(target_dc, ptri, 3);
            }
            SelectObject(target_dc, op);
            SelectObject(target_dc, ob);
            DeleteObject(ring_pen);
            DeleteObject(dim_pen);
            DeleteObject(bg_br);
            DeleteObject(sel_br);
            DeleteObject(ptr_br);
            DeleteObject(hub_br);

            if (small_font_) SelectObject(target_dc, small_font_);
            auto draw_centered = [&](int cx_pt, int cy_pt, const std::string& txt, COLORREF col_pt) {
                SIZE tsz{};
                GetTextExtentPoint32A(target_dc, txt.c_str(), static_cast<int>(txt.size()), &tsz);
                draw_shadow_text(target_dc, cx_pt - static_cast<int>(tsz.cx) / 2, cy_pt - static_cast<int>(tsz.cy) / 2, txt, col_pt);
            };
            for (int i = 0; i < n; ++i) {
                const bool sel = (i == ew.selected_index);
                const double mid_a = -kPi * 0.5 + static_cast<double>(i) * slice_rad;
                const int lx = wcx + static_cast<int>(std::cos(mid_a) * 73.0);
                const int ly = wcy + static_cast<int>(std::sin(mid_a) * 73.0);
                draw_centered(lx, ly, ew.labels[static_cast<std::size_t>(i)], sel ? RGB(255, 255, 255) : RGB(204, 224, 244));
            }
            draw_centered(wcx, wcy - 14, "EMOTES", accent_rgb);
            const std::string short_cname = ew.character_name.size() > 10 ? ew.character_name.substr(0, 10) : ew.character_name;
            draw_centered(wcx, wcy, short_cname, RGB(238, 244, 255));
            if (ew.selected_index >= 0 && ew.selected_index < n) {
                draw_centered(wcx, wcy + 14, ew.labels[static_cast<std::size_t>(ew.selected_index)], RGB(255, 224, 96));
            }
            const int fy = wcy + outer_r + 12;
            const int qbw = std::min(w - kMargin * 4, 480);
            const int qbx = (w - qbw) / 2;
            RECT qbox{qbx, fy - 3, qbx + qbw, fy + 34};
            HBRUSH qbr = CreateSolidBrush(RGB(16, 22, 38));
            FillRect(target_dc, &qbox, qbr);
            DeleteObject(qbr);
            HPEN qpen = CreatePen(PS_SOLID, 1, accent_rgb);
            HGDIOBJ oqp = SelectObject(target_dc, qpen);
            HGDIOBJ oqb = SelectObject(target_dc, GetStockObject(NULL_BRUSH));
            Rectangle(target_dc, qbox.left, qbox.top, qbox.right, qbox.bottom);
            SelectObject(target_dc, oqb);
            SelectObject(target_dc, oqp);
            DeleteObject(qpen);
            if (ew.selected_index >= 0 && ew.selected_index < static_cast<int>(ew.subtitles.size())) {
                const std::string& sub_s = ew.subtitles[static_cast<std::size_t>(ew.selected_index)];
                COLORREF qcol = RGB(255, 240, 178);
                if (sub_s.find("[+2 HP Rally]") != std::string::npos) qcol = RGB(166, 255, 98);
                else if (sub_s.find("[Ping Beacon]") != std::string::npos) qcol = RGB(255, 224, 86);
                draw_shadow_text(target_dc, qbx + 8, fy, ew.character_name + ": \"" + sub_s + "\"", qcol, qbx + qbw - 6);
            }
            draw_shadow_text(target_dc, qbx + 8, fy + 16, ew.footer_hint, RGB(176, 212, 240), qbx + qbw - 6);
            if (font_) SelectObject(target_dc, font_);
        }

        // 6. BOTTOM-LEFT QUADRANT: Hotkey Strip Pill
        if (mp.visible && roster.empty() && !chat.open && !qmenu.open && !qmenu.emote_wheel.open && !mp.hotkey_strip.empty()) {
            if (small_font_) SelectObject(target_dc, small_font_);
            const int max_hw = std::max(200, w - ability_icons_width(w) - kMargin);
            SIZE hsz{};
            const std::string strip = fit_hotkeys(mp.hotkey_strip, [&](const std::string& keys) {
                GetTextExtentPoint32A(target_dc, keys.c_str(), static_cast<int>(keys.size()), &hsz);
                return static_cast<int>(hsz.cx) + 22 <= max_hw;
            });
            const int hw = std::min(max_hw, static_cast<int>(hsz.cx) + 22);
            const int hh = kLineHeight + 4;
            const int hy = std::max(kMargin, h - hh - kMargin);
            draw_card(target_dc, kMargin, hy, hw, hh, accent_rgb);
            int sx = kMargin + 10;
            const int hright = kMargin + hw - 6;
            std::size_t pos = 0;
            while (pos < strip.size() && sx < hright - 4) {
                const std::size_t lb = strip.find('[', pos);
                if (lb == std::string::npos) {
                    draw_shadow_text(target_dc, sx, hy + 4, strip.substr(pos), RGB(182, 206, 230), hright);
                    break;
                }
                if (lb > pos) {
                    const std::string pre = strip.substr(pos, lb - pos);
                    draw_shadow_text(target_dc, sx, hy + 4, pre, RGB(182, 206, 230), hright);
                    SIZE ssz{};
                    GetTextExtentPoint32A(target_dc, pre.c_str(), static_cast<int>(pre.size()), &ssz);
                    sx += static_cast<int>(ssz.cx);
                }
                const std::size_t rb = strip.find(']', lb);
                if (rb == std::string::npos) {
                    draw_shadow_text(target_dc, sx, hy + 4, strip.substr(lb), accent_rgb, hright);
                    break;
                }
                const std::string kc = strip.substr(lb, rb - lb + 1);
                draw_shadow_text(target_dc, sx, hy + 4, kc, accent_rgb, hright);
                SIZE ksz{};
                GetTextExtentPoint32A(target_dc, kc.c_str(), static_cast<int>(kc.size()), &ksz);
                sx += static_cast<int>(ksz.cx);
                pos = rb + 1;
            }
            if (font_) SelectObject(target_dc, font_);
        }

        if (old_font) SelectObject(target_dc, old_font);
        // Back to plain pixels before copying, or BitBlt would scale the picture a second time
        if (scaled) ModifyWorldTransform(target_dc, nullptr, MWT_IDENTITY);
        if (prev_graphics_mode != 0) SetGraphicsMode(target_dc, prev_graphics_mode);

    }

    Framerate framerate_;
    int counted_fps_ = 0; // only for count_frame()
    std::mutex mutex_;
    int fps_ = 0;
    std::string status_line_;
    std::deque<HudMessage> messages_;
    std::vector<std::string> roster_lines_;
    bool show_roster_ = false;
    ModeHudPanel mode_panel_;
    ChatOverlayState chat_overlay_;
    QuickMenuOverlayState quick_menu_;
    int ui_scale_percent_ = kUiScaleDefault;
    bool dirty_ = true;
    std::atomic<bool> in_frame_{false};
    Win32FrameBlit frame_; // only for draw_in_frame(), on the game's thread
    SIZE frame_size_{0, 0};
    IDirect3DDevice9* frame_device_ = nullptr;
    std::chrono::steady_clock::time_point frame_drawn_{};
    HWND overlay_hwnd_ = nullptr;
    HWND game_hwnd_ = nullptr;
    HWND explicit_game_hwnd_ = nullptr;
    HFONT font_ = nullptr;
    HFONT small_font_ = nullptr;
    int width_ = 460;
    int height_ = 64;
    int last_x_ = 14;
    int last_y_ = 14;
};

} // namespace psycoop

#endif // _WIN32
