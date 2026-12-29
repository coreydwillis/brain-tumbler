#pragma once

// Minimal, zero-dependency OpenGL 2.1 2D HUD overlay for Linux & macOS.
// Renders a persistent top-left status banner plus fading multiplayer event lines
// directly before SDL_GL_SwapBuffers / -[NSOpenGLContext flushBuffer], so status
// text is visible on EVERY screen (intro, STMU Main Menu, loading, and in-game).

#if defined(__linux__) || defined(__APPLE__)

#include "ui/framerate.h"
#include "ui/hud_layout.h"
#include "ui/mode_hud_types.h"
#include "ui/ui_scale.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace psycoop {

class GlHudOverlay {
public:
    void set_status_line(const std::string& line) {
        std::lock_guard<std::mutex> lock(mutex_);
        status_line_ = line;
    }

    void set_roster_lines(const std::vector<std::string>& lines, bool visible) {
        std::lock_guard<std::mutex> lock(mutex_);
        roster_lines_ = lines;
        show_roster_ = visible;
    }

    void set_mode_panel(const ModeHudPanel& panel) {
        std::lock_guard<std::mutex> lock(mutex_);
        mode_panel_ = panel;
    }

    void set_chat_overlay(const ChatOverlayState& chat) {
        std::lock_guard<std::mutex> lock(mutex_);
        chat_overlay_ = chat;
    }

    void set_quick_menu(const QuickMenuOverlayState& menu) {
        std::lock_guard<std::mutex> lock(mutex_);
        quick_menu_ = menu;
    }

    // UI Scale in percent (src/ui/ui_scale.h). 100 follows the screen size.
    void set_ui_scale(int percent) {
        std::lock_guard<std::mutex> lock(mutex_);
        ui_scale_percent_ = valid_ui_scale(percent);
    }

    // Show Framerate, which the launcher's switch sets first
    void set_show_framerate(bool shown) { framerate_.set_shown(shown); }

    void push_message(const std::string& msg, float duration_sec = 10.0f) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto now = std::chrono::steady_clock::now();
        messages_.push_front(HudMessage{msg, now, duration_sec});
        while (messages_.size() > 6) {
            messages_.pop_back();
        }
    }

    // Draws through these functions instead of OpenGL's, by their OpenGL names (triangle_recorder.h).
    // Set it before the first frame.
    void draw_with(void* (*find)(const char* name)) { find_gl_ = find; }

    void render_if_available() {
        int fps = framerate_.count_frame();
        if (!ensure_gl_loaded()) {
            return;
        }

        std::string status;
        struct ActiveToast {
            std::string text;
            float alpha = 1.0f;
            float slide_x = 0.0f;
            float life_frac = 1.0f;
        };
        std::vector<ActiveToast> active_msgs;
        std::vector<std::string> roster;
        ModeHudPanel mode_panel;
        ChatOverlayState chat_overlay;
        QuickMenuOverlayState quick_menu;
        int ui_scale_percent = kUiScaleDefault;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            status = status_line_;
            mode_panel = mode_panel_;
            chat_overlay = chat_overlay_;
            quick_menu = quick_menu_;
            ui_scale_percent = ui_scale_percent_;
            if (show_roster_) {
                roster = roster_lines_;
            }
            const auto now = std::chrono::steady_clock::now();
            while (!messages_.empty()) {
                const float age = std::chrono::duration<float>(now - messages_.back().created).count();
                if (age > messages_.back().duration_sec) {
                    messages_.pop_back();
                } else {
                    break;
                }
            }
            for (const auto& m : messages_) {
                const float age = std::max(0.0f, std::chrono::duration<float>(now - m.created).count());
                const float remaining = m.duration_sec - age;
                if (remaining > 0.0f) {
                    const float raw_in = std::min(1.0f, age / 0.20f);
                    const float inv_in = 1.0f - raw_in;
                    const float in_eased = 1.0f - inv_in * inv_in * inv_in; // cubic ease-out
                    const float out_t = std::min(1.0f, remaining / 1.25f);
                    const float alpha = std::min(in_eased, out_t);
                    const float enter_dx = (1.0f - in_eased) * -14.0f;
                    const float exit_dx = (1.0f - out_t) * -8.0f;
                    const float life_frac = (m.duration_sec > 0.01f) ? std::clamp(remaining / m.duration_sec, 0.0f, 1.0f) : 0.0f;
                    active_msgs.push_back(ActiveToast{m.text, alpha, enter_dx + exit_dx, life_frac});
                }
            }
        }

        if (mode_panel.photo_mode) {
            fps = 0;
            status.clear();
            active_msgs.clear();
            roster.clear();
            const bool keep_leave_alert = (mode_panel.center_alert.rfind("PRESS ", 0) == 0);
            if (!keep_leave_alert) {
                mode_panel.visible = false;
                mode_panel.center_alert.clear();
            } else {
                mode_panel.visible = true;
                mode_panel.title.clear();
                mode_panel.subtitle.clear();
                mode_panel.role_banner.clear();
                mode_panel.scoreboard_lines.clear();
                mode_panel.progress_fraction = -1.0f;
            }
            mode_panel.show_radar = false;
            mode_panel.hotkey_strip.clear();
        }

        if (fps <= 0 && status.empty() && active_msgs.empty() && roster.empty() && !mode_panel.visible &&
            !chat_overlay.open && !quick_menu.open && !quick_menu.emote_wheel.open) {
            return;
        }

        int vp[4] = {0, 0, 0, 0};
        glGetIntegerv_(kGlViewport, vp);
        if (vp[2] < 64 || vp[3] < 64) {
            return;
        }

        int prev_prog = 0;
        if (glUseProgram_) {
            glGetIntegerv_(kGlCurrentProgram, &prev_prog);
            if (prev_prog != 0) {
                glUseProgram_(0);
            }
        }

        bool prev_arb_vp = false;
        bool prev_arb_fp = false;
        if (has_arb_vp_ && glIsEnabled_ && glIsEnabled_(kGlVertexProgramArb)) {
            prev_arb_vp = true;
            glDisable_(kGlVertexProgramArb);
        }
        if (has_arb_fp_ && glIsEnabled_ && glIsEnabled_(kGlFragmentProgramArb)) {
            prev_arb_fp = true;
            glDisable_(kGlFragmentProgramArb);
        }

        int prev_active_tex = static_cast<int>(kGlTexture0);
        if (glActiveTexture_) {
            glGetIntegerv_(kGlActiveTexture, &prev_active_tex);
        }

        glPushAttrib_(kGlAllAttribBits);
        if (glPushClientAttrib_) {
            glPushClientAttrib_(kGlClientAllAttribBits);
        }

        if (glActiveTexture_) {
            const unsigned max_u = max_tex_units_ > 0 ? std::min<unsigned>(8, max_tex_units_) : 4;
            for (unsigned unit = 0; unit < max_u; ++unit) {
                glActiveTexture_(kGlTexture0 + unit);
                glDisable_(kGlTexture1D);
                glDisable_(kGlTexture2D);
                glDisable_(kGlTexture3D);
                glDisable_(kGlTextureCubeMap);
                if (has_tex_rect_) {
                    glDisable_(kGlTextureRectArb);
                }
            }
            glActiveTexture_(kGlTexture0);
        } else {
            glDisable_(kGlTexture1D);
            glDisable_(kGlTexture2D);
            glDisable_(kGlTexture3D);
        }

        glDisable_(kGlDepthTest);
        glDisable_(kGlCullFace);
        glDisable_(kGlScissorTest);
        glDisable_(kGlLighting);
        glDisable_(kGlFog);
        glDisable_(kGlStencilTest);
        glDisable_(kGlAlphaTest);
        glDisable_(kGlColorLogicOp);
        glEnable_(kGlBlend);
        if (glBlendEquation_) {
            glBlendEquation_(kGlFuncAdd);
        }
        glBlendFunc_(kGlSrcAlpha, kGlOneMinusSrcAlpha);
        if (glColorMask_) {
            glColorMask_(1, 1, 1, 1);
        }
        if (glPolygonMode_) {
            glPolygonMode_(kGlFrontAndBack, kGlFill);
        }

        // Save GL_PROJECTION_MATRIX via glGetFloatv instead of glPushMatrix (OpenGL 2.1 projection stack min depth is 2)
        float prev_proj[16] = {};
        const bool saved_proj = (glGetFloatv_ != nullptr && glLoadMatrixf_ != nullptr);
        glMatrixMode_(kGlProjection);
        if (saved_proj) {
            glGetFloatv_(kGlProjectionMatrix, prev_proj);
        } else {
            glPushMatrix_();
        }
        glLoadIdentity_();
        // Everything below is laid out for a 1280x720 screen and drawn scaled to the real one, so it
        // grows with higher resolutions, shrinks with lower ones, and follows the UI Scale setting.
        const float ui_scale = ui_scale_factor(vp[2], vp[3], ui_scale_percent);
        const float vw = static_cast<float>(vp[2]) / ui_scale;
        const float vh = static_cast<float>(vp[3]) / ui_scale;
        glOrtho_(0.0, static_cast<double>(vw), static_cast<double>(vh), 0.0, -1.0, 1.0);

        glMatrixMode_(kGlModelview);
        glPushMatrix_();
        glLoadIdentity_();

        // The 5x7 font at 2 layout pixels a dot, so 3 real pixels at 1080p and 6 at 4K
        const float px = 2.0f;
        const float char_w = 6.0f * px;
        const float line_h = 10.0f * px;
        const float pad = 8.0f * px / 2.0f;
        const float x0 = 14.0f;
        const float y0 = 14.0f;
        const float anim_t = std::chrono::duration<float>(
                                 std::chrono::steady_clock::now().time_since_epoch())
                                 .count();
        const float pulse = 0.60f + 0.40f * std::sin(anim_t * 5.0f);

        float ar = 0.65f, ag = 1.0f, ab = 0.30f; // Lime
        if (mode_panel.visible) {
            if (mode_panel.accent == ModeHudAccent::Red) {
                ar = 1.0f; ag = 0.28f; ab = 0.28f;
            } else if (mode_panel.accent == ModeHudAccent::Cyan) {
                ar = 0.30f; ag = 0.90f; ab = 1.0f;
            } else if (mode_panel.accent == ModeHudAccent::Gold) {
                ar = 1.0f; ag = 0.82f; ab = 0.22f;
            }
        }

        // Pre-compute top-right Gamemode Card width so top-left pills & toasts NEVER collide on 720p..4K
        float right_card_w = 0.0f;
        float right_card_h = 0.0f;
        if (mode_panel.visible && !mode_panel.title.empty()) {
            std::size_t mchars = mode_panel.title.size();
            mchars = std::max(mchars, mode_panel.subtitle.size());
            mchars = std::max(mchars, mode_panel.role_banner.size());
            if (mode_panel.progress_fraction >= 0.0f) {
                mchars = std::max(mchars, mode_panel.progress_label.size() + 4);
            }
            for (const auto& sline : mode_panel.scoreboard_lines) {
                mchars = std::max(mchars, sline.size());
            }
            right_card_w = std::max(190.0f, static_cast<float>(mchars) * char_w + pad * 2.0f + 8.0f);
            const std::size_t body_lines = (mode_panel.subtitle.empty() ? 0 : 1) +
                                           (mode_panel.role_banner.empty() ? 0 : 1) +
                                           mode_panel.scoreboard_lines.size();
            right_card_h = line_h + pad * 2.55f + static_cast<float>(body_lines) * line_h +
                           (mode_panel.progress_fraction >= 0.0f ? line_h * 0.92f + 6.0f : 0.0f) +
                           (mode_panel.scoreboard_lines.empty() ? 0.0f : 6.0f);
        }
        const float left_max_w = (right_card_w > 0.0f)
                                     ? std::max(220.0f, vw - right_card_w - 42.0f)
                                     : std::max(260.0f, vw - 28.0f);

        auto fit_text = [](const std::string& s, float max_px_w, float cw) -> std::string {
            if (cw <= 0.0f) return s;
            const std::size_t max_c = static_cast<std::size_t>(std::max(8.0f, max_px_w / cw));
            if (s.size() <= max_c) return s;
            return s.substr(0, max_c > 3 ? (max_c - 3) : max_c) + "...";
        };

        // 1. Top-Left Session Status Pill + Color-Coded Event Toast Feed
        float feed_y = y0;
        const auto anim_now = std::chrono::steady_clock::now();
        auto modal_ease = [&](bool is_open, bool& prev_open, std::chrono::steady_clock::time_point& opened_at) -> float {
            if (is_open && !prev_open) {
                opened_at = anim_now;
            }
            prev_open = is_open;
            if (!is_open) return 0.0f;
            const float elapsed = std::max(0.0f, std::chrono::duration<float>(anim_now - opened_at).count());
            const float t = std::min(1.0f, elapsed / 0.12f);
            const float inv = 1.0f - t;
            return 1.0f - inv * inv * inv;
        };
        const float roster_ease = modal_ease(!roster.empty(), prev_roster_open_, roster_open_at_);
        const float chat_ease = modal_ease(chat_overlay.open, prev_chat_open_, chat_open_at_);
        const float menu_ease = modal_ease(quick_menu.open && !quick_menu.items.empty(), prev_menu_open_, menu_open_at_);
        const float wheel_ease = modal_ease(quick_menu.emote_wheel.open && !quick_menu.emote_wheel.labels.empty(), prev_wheel_open_, wheel_open_at_);

        float status_right_edge = x0;
        float status_bottom_edge = y0;
        float status_x = x0;
        // First, so a wide mode panel can cover the end of the status but not this. It has room for 3 digits, so the
        // status stays where it is.
        if (fps > 0) {
            const std::string fps_text = Framerate::text(fps);
            const float fps_w = static_cast<float>(std::max<std::size_t>(fps_text.size(), 7)) * char_w + pad * 2.0f;
            const float fps_h = line_h + pad * 1.6f;
            draw_panel(x0, y0, fps_w, fps_h, 0.72f, 0.80f, 0.90f, 0.92f);
            draw_string_shadow(x0 + pad + 2.0f, y0 + pad * 0.8f, px, fps_text, 0.95f, 0.97f, 1.0f, 1.0f);
            status_right_edge = x0 + fps_w;
            status_bottom_edge = y0 + fps_h;
            feed_y = status_bottom_edge + 6.0f;
            status_x = status_right_edge + 6.0f;
        }
        if (!status.empty()) {
            const float dot_space = px * 4.5f;
            const float status_max_w = left_max_w - (status_x - x0);
            const std::string fitted_status = fit_text(status, status_max_w - pad * 2.0f - dot_space, char_w);
            const float sbox_w = static_cast<float>(fitted_status.size()) * char_w + pad * 2.0f + dot_space;
            const float sbox_h = line_h + pad * 1.6f;

            // Live status indicator dot color (lime = active, gold = connecting, gray = standby)
            float dr = 0.65f, dg = 1.0f, db = 0.30f;
            if (status.find("CONNECTING") != std::string::npos) {
                dr = 1.0f; dg = 0.78f; db = 0.22f;
            } else if (status.find("STANDBY") != std::string::npos) {
                dr = 0.60f; dg = 0.68f; db = 0.78f;
            }

            draw_panel(status_x, y0, sbox_w, sbox_h, dr, dg, db, 0.92f);
            const float dot_r = std::max(3.0f, px * 1.35f);
            const float dot_cx = status_x + pad + dot_r;
            const float dot_cy = y0 + sbox_h * 0.5f;
            draw_filled_circle(dot_cx, dot_cy, dot_r * 1.45f, dr, dg, db, 0.25f * pulse, 14);
            draw_filled_circle(dot_cx, dot_cy, dot_r, dr, dg, db, 0.98f, 14);
            draw_string_shadow(status_x + pad + dot_space, y0 + pad * 0.8f, px, fitted_status, dr, dg, db, 1.0f);
            status_right_edge = status_x + sbox_w;
            status_bottom_edge = y0 + sbox_h;
            feed_y = y0 + sbox_h + 6.0f;
        }

        // The size of the chat box, which the radar moves up for while it's open
        const float cpx = std::max(1.75f, std::min(3.0f, px * 0.90f));
        const float ccw = 6.0f * cpx;
        const float clh = 9.5f * cpx;
        const float cpad = pad * 0.95f;
        const float cw = std::max(320.0f, std::min(920.0f, vw - 14.0f - ability_ammo_width(vw)));
        const std::size_t log_rows = std::max<std::size_t>(1, chat_overlay.recent_lines.size());
        const bool has_chips = !chat_overlay.mask_input && !chat_overlay.autocomplete_matches.empty();
        const float header_h = clh + cpad * 0.9f;
        const float input_h = clh + cpad * 1.1f;
        const float chips_h = has_chips ? (clh * 0.96f + 4.0f) : 0.0f;
        const float hint_h = clh * 0.95f + 4.0f;
        const float ch = header_h + static_cast<float>(log_rows) * clh + input_h + chips_h + hint_h + cpad * 1.4f;
        const float chat_top = std::max(14.0f, vh - ch - 14.0f);

        // The radar, at the left edge above the game's speech box. The game's abilities and ammo are at the right.
        const float r_size = std::max(124.0f, std::min(212.0f, vh * 0.165f));
        const float r_footer_h = line_h + 6.0f;
        const float speech_top = speech_box_top(vh);
        const float ry0 = radar_top(chat_overlay.open ? std::min(chat_top, speech_top) : speech_top, r_size + r_footer_h);
        const bool radar_drawn = radar_shown(mode_panel, quick_menu) && ry0 >= feed_y + static_cast<float>(kMessageRoom) &&
                                 !card_reaches_radar(vw - 14.0f - right_card_w, 14.0f + right_card_h, 14.0f + r_size, ry0);

        float toast_max_y = chat_overlay.open ? (vh * 0.52f) : (vh - 54.0f);
        if (radar_drawn) toast_max_y = std::min(toast_max_y, ry0 - 6.0f);
        for (const auto& toast : active_msgs) {
            float mr = 0.95f, mg = 0.97f, mb = 1.0f;
            classify_feed_color(toast.text, mr, mg, mb);
            const float fpx = std::max(1.75f, px * 0.92f);
            const float fcw = 6.0f * fpx;
            const float flh = 9.0f * fpx;
            const float fpad = pad * 0.72f;
            const std::string fitted_msg = fit_text(toast.text, left_max_w - fpad * 2.0f - 4.0f, fcw);
            const float fw = static_cast<float>(fitted_msg.size()) * fcw + fpad * 2.0f + 4.0f;
            const float fh = flh + fpad * 1.25f;
            if (feed_y + fh > toast_max_y) break;
            const float tx = x0 + toast.slide_x;

            draw_rect(tx, feed_y, fw, fh, 0.04f, 0.05f, 0.10f, 0.78f * toast.alpha);
            draw_rect(tx, feed_y, 2.5f * px / 2.0f, fh, mr, mg, mb, 0.95f * toast.alpha);
            // Subtle bottom lifetime progress hairline
            draw_rect(tx, feed_y + fh - 1.5f, fw, 1.5f, mr, mg, mb, 0.14f * toast.alpha);
            draw_rect(tx, feed_y + fh - 1.5f, fw * toast.life_frac, 1.5f, mr, mg, mb, 0.58f * toast.alpha);
            draw_string_shadow(tx + fpad + 3.0f, feed_y + fpad * 0.65f, fpx, fitted_msg, mr, mg, mb, toast.alpha);
            feed_y += fh + 3.0f;
        }

        // 2. Top-Right Gamemode Card, Progress Bar, Top-Center Urgent Banner, Radar & Bottom-Left Hotkey Strip
        if (mode_panel.visible && (!mode_panel.title.empty() || !mode_panel.center_alert.empty())) {
            float mx = vw;
            float my = 14.0f;
            float mh = 0.0f;
            if (!mode_panel.title.empty()) {
                std::size_t mchars = mode_panel.title.size();
                mchars = std::max(mchars, mode_panel.subtitle.size());
                mchars = std::max(mchars, mode_panel.role_banner.size());
                if (mode_panel.progress_fraction >= 0.0f) {
                    mchars = std::max(mchars, mode_panel.progress_label.size() + 4);
                }
                for (const auto& sline : mode_panel.scoreboard_lines) {
                    mchars = std::max(mchars, sline.size());
                }
                const bool has_bar = mode_panel.progress_fraction >= 0.0f;
                const bool has_board = !mode_panel.scoreboard_lines.empty();
                const float header_h = line_h + pad * 1.15f;
                const float bar_h = has_bar ? (line_h * 0.92f + 6.0f) : 0.0f;
                const float div_h = has_board ? 6.0f : 0.0f;
                const float mw = std::min(vw - 28.0f,
                                          std::max(190.0f, static_cast<float>(mchars) * char_w + pad * 2.0f + 8.0f));
                const float mode_text_w = std::max(60.0f, mw - pad * 2.0f - 8.0f);
                mh = right_card_h;
                mx = std::max(x0, vw - mw - 14.0f);

                draw_panel(mx, my, mw, mh, ar, ag, ab, 0.96f);
                // Accent-tinted header strip
                draw_rect(mx + 3.0f, my + 1.0f, mw - 4.0f, header_h, ar, ag, ab, 0.16f);
                draw_rect(mx + 3.0f, my + header_h, mw - 4.0f, 1.0f, ar, ag, ab, 0.42f);

                float cy = my + pad * 0.65f;
                draw_string_shadow(mx + pad + 4.0f, cy, px, fit_text(mode_panel.title, mode_text_w, char_w), ar, ag, ab, 1.0f);
                cy = my + header_h + pad * 0.55f;

                if (!mode_panel.subtitle.empty()) {
                    draw_string_shadow(mx + pad + 4.0f, cy, px, fit_text(mode_panel.subtitle, mode_text_w, char_w), 0.95f, 0.97f, 1.0f, 1.0f);
                    cy += line_h;
                }
                if (!mode_panel.role_banner.empty()) {
                    draw_string_shadow(mx + pad + 4.0f, cy, px, fit_text(mode_panel.role_banner, mode_text_w, char_w), ar, ag, ab, 1.0f);
                    cy += line_h;
                }
                if (has_bar) {
                    const float bx = mx + pad + 4.0f;
                    const float bw = mw - pad * 2.0f - 8.0f;
                    const float bh = line_h * 0.80f;
                    const float frac = std::max(0.0f, std::min(1.0f, mode_panel.progress_fraction));
                    // Track + glowing progress fill + crisp border
                    draw_rect(bx, cy + 1.0f, bw, bh, 0.08f, 0.11f, 0.19f, 0.92f);
                    if (frac > 0.005f) {
                        draw_rect(bx, cy + 1.0f, bw * frac, bh, ar, ag, ab, 0.72f);
                        draw_rect(bx, cy + 1.0f, bw * frac, 2.0f, 1.0f, 1.0f, 1.0f, 0.35f);
                    }
                    draw_border_rect(bx, cy + 1.0f, bw, bh, ar, ag, ab, 0.55f);
                    if (!mode_panel.progress_label.empty()) {
                        const float lpx = std::max(1.5f, px * 0.78f);
                        const std::string flbl = fit_text(mode_panel.progress_label, std::max(30.0f, bw - 12.0f), 6.0f * lpx);
                        const float lw = static_cast<float>(flbl.size()) * 6.0f * lpx;
                        const float lx = bx + std::max(4.0f, (bw - lw) * 0.5f);
                        const float ly = cy + (bh - 7.0f * lpx) * 0.5f + 1.0f;
                        // Dark contrast pill behind progress label so text stays legible over bright lime/gold fills
                        draw_rect(lx - 4.0f, cy + 2.0f, std::min(bw - 4.0f, lw + 8.0f), bh - 2.0f, 0.03f, 0.04f, 0.09f, 0.58f);
                        draw_string_shadow(lx, ly, lpx, flbl, 1.0f, 1.0f, 1.0f, 0.98f);
                    }
                    cy += bar_h;
                }
                if (has_board) {
                    draw_rect(mx + pad + 2.0f, cy, mw - pad * 2.0f - 4.0f, 1.0f, 0.55f, 0.68f, 0.82f, 0.28f);
                    cy += div_h;
                    for (std::size_t idx = 0; idx < mode_panel.scoreboard_lines.size(); ++idx) {
                        const auto& sline = mode_panel.scoreboard_lines[idx];
                        const bool is_local = (static_cast<int>(idx) == mode_panel.local_rank_index);
                        if (is_local) {
                            draw_rect(mx + 4.0f, cy - 2.0f, mw - 8.0f, line_h - 1.0f, ar, ag, ab, 0.14f);
                        }
                        float sr = 0.86f, sg = 0.93f, sb = 1.0f;
                        if (sline.rfind("1. ", 0) == 0) {
                            sr = 1.0f; sg = 0.86f; sb = 0.30f; // Gold #1
                        } else if (sline.rfind("2. ", 0) == 0) {
                            sr = 0.85f; sg = 0.90f; sb = 0.96f; // Silver #2
                        } else if (sline.rfind("3. ", 0) == 0) {
                            sr = 0.92f; sg = 0.68f; sb = 0.44f; // Bronze #3
                        } else if (is_local) {
                            sr = 0.96f; sg = 1.0f; sb = 0.92f;
                        }
                        draw_string_shadow(mx + pad + 4.0f, cy, px, fit_text(sline, mode_text_w, char_w), sr, sg, sb, 0.98f);
                        cy += line_h;
                    }
                }
            }

            // Left Psychic Compass Radar (rotates with local yaw; up = forward)
            if (radar_drawn) {
                const float r_pad = pad;
                const float footer_h = r_footer_h;
                const float rx0 = 14.0f;
                const float rcx = rx0 + r_size * 0.5f;
                const float rcy = ry0 + r_size * 0.5f;
                const float rad = r_size * 0.43f;

                // Framed dark compass card + top accent + circular range rings + subtle 90-deg FOV cone + crosshairs
                draw_rect(rx0, ry0, r_size, r_size + footer_h, 0.04f, 0.05f, 0.10f, 0.86f);
                draw_border_rect(rx0, ry0, r_size, r_size + footer_h, ar, ag, ab, 0.44f);
                draw_rect(rx0, ry0, r_size, 2.5f, ar, ag, ab, 0.95f);
                draw_filled_circle(rcx, rcy, rad, 0.06f, 0.09f, 0.16f, 0.55f, 32);
                // Translucent forward viewing wedge (45 deg left to 45 deg right)
                glColor4f_(ar, ag, ab, 0.09f);
                glBegin_(kGlTriangles);
                constexpr float kRadarPi = 3.14159265358979323846f;
                for (int s = 0; s < 8; ++s) {
                    const float a0 = -kRadarPi * 0.75f + (kRadarPi * 0.5f) * (static_cast<float>(s) / 8.0f);
                    const float a1 = -kRadarPi * 0.75f + (kRadarPi * 0.5f) * (static_cast<float>(s + 1) / 8.0f);
                    glVertex2f_(rcx, rcy);
                    glVertex2f_(rcx + std::cos(a0) * rad, rcy + std::sin(a0) * rad);
                    glVertex2f_(rcx + std::cos(a1) * rad, rcy + std::sin(a1) * rad);
                }
                glEnd_();
                draw_circle_ring(rcx, rcy, rad, ar, ag, ab, 0.42f, 32);
                draw_circle_ring(rcx, rcy, rad * 0.52f, 0.45f, 0.62f, 0.78f, 0.28f, 28);
                draw_rect(rcx - rad + 2.0f, rcy - 0.5f, rad * 2.0f - 4.0f, 1.0f, 0.40f, 0.58f, 0.72f, 0.28f);
                draw_rect(rcx - 0.5f, rcy - rad + 2.0f, 1.0f, rad * 2.0f - 4.0f, 0.40f, 0.58f, 0.72f, 0.28f);

                // Forward facing caret + compact 24M scale tag
                const float f_px = std::max(1.4f, px * 0.65f);
                draw_string_shadow(rcx - 2.5f * f_px, ry0 + 4.0f, f_px, "^", ar, ag, ab, 0.90f);
                draw_string_shadow(rx0 + r_size - 21.0f * f_px, ry0 + 5.0f, std::max(1.2f, f_px * 0.85f), "24M",
                                   0.64f, 0.78f, 0.90f, 0.78f);

                // The triangle shows the character's facing relative to the camera.
                const float lp = std::max(4.0f, px * 1.9f);
                const float hx = mode_panel.radar_heading_x, hy = mode_panel.radar_heading_y;
                glColor4f_(0.68f, 1.0f, 0.34f, 1.0f);
                glBegin_(kGlTriangles);
                glVertex2f_(rcx + hx * lp * 1.25f, rcy - hy * lp * 1.25f);
                glVertex2f_(rcx + (-hx * 0.85f - hy * 0.85f) * lp, rcy + (hy * 0.85f - hx * 0.85f) * lp);
                glVertex2f_(rcx + (-hx * 0.85f + hy * 0.85f) * lp, rcy + (hy * 0.85f + hx * 0.85f) * lp);
                glEnd_();

                // Teammate (circle), Seeker/Bomb (warning triangle), & Objective/Ping (diamond) blips
                const float b_lbl_px = std::max(1.25f, px * 0.55f);
                const bool show_ally_tags = (mode_panel.radar_blips.size() <= 5);
                for (const auto& blip : mode_panel.radar_blips) {
                    const float bx = rcx + blip.rel_x * rad;
                    const float by = rcy - blip.rel_y * rad; // positive rel_y = forward = UP on screen
                    const float br = blip.is_ping ? (lp * 0.86f) : (blip.is_seeker ? (lp * 0.84f) : (lp * 0.65f));
                    const float mag = std::sqrt(blip.rel_x * blip.rel_x + blip.rel_y * blip.rel_y);
                    if (blip.is_ping || blip.is_seeker) {
                        const float halo_r = br * (1.55f + 0.45f * pulse);
                        draw_filled_circle(bx, by, halo_r, blip.r, blip.g, blip.b, 0.24f * pulse, 16);
                        draw_circle_ring(bx, by, halo_r, blip.r, blip.g, blip.b, 0.75f * pulse, 18);
                    }
                    if (blip.is_ping) {
                        // Objective / Ping Diamond
                        glColor4f_(blip.r, blip.g, blip.b, 1.0f);
                        glBegin_(kGlQuads);
                        glVertex2f_(bx, by - br * 1.15f);
                        glVertex2f_(bx + br * 1.15f, by);
                        glVertex2f_(bx, by + br * 1.15f);
                        glVertex2f_(bx - br * 1.15f, by);
                        glEnd_();
                        glColor4f_(1.0f, 1.0f, 1.0f, 0.65f);
                        glBegin_(kGlLineLoop);
                        glVertex2f_(bx, by - br * 1.15f);
                        glVertex2f_(bx + br * 1.15f, by);
                        glVertex2f_(bx, by + br * 1.15f);
                        glVertex2f_(bx - br * 1.15f, by);
                        glEnd_();
                    } else if (blip.is_seeker) {
                        // Seeker / Tagger / Bomb Warning Triangle
                        glColor4f_(blip.r, blip.g, blip.b, 1.0f);
                        glBegin_(kGlTriangles);
                        glVertex2f_(bx, by - br * 1.25f);
                        glVertex2f_(bx - br * 1.05f, by + br * 0.90f);
                        glVertex2f_(bx + br * 1.05f, by + br * 0.90f);
                        glEnd_();
                        glColor4f_(1.0f, 1.0f, 1.0f, 0.65f);
                        glBegin_(kGlLineLoop);
                        glVertex2f_(bx, by - br * 1.25f);
                        glVertex2f_(bx - br * 1.05f, by + br * 0.90f);
                        glVertex2f_(bx + br * 1.05f, by + br * 0.90f);
                        glEnd_();
                    } else {
                        draw_filled_circle(bx, by, br, blip.r, blip.g, blip.b, 1.0f, 14);
                        draw_circle_ring(bx, by, br, 1.0f, 1.0f, 1.0f, 0.45f, 14);
                    }
                    // Out-of-range edge-clamping tick on outer compass ring
                    if (mag >= 0.89f) {
                        const float nx = blip.rel_x / mag;
                        const float ny = -blip.rel_y / mag;
                        glColor4f_(blip.r, blip.g, blip.b, 0.92f);
                        glBegin_(kGlLines);
                        glVertex2f_(rcx + nx * (rad - 1.0f), rcy + ny * (rad - 1.0f));
                        glVertex2f_(rcx + nx * (rad + 4.0f), rcy + ny * (rad + 4.0f));
                        glEnd_();
                    }
                    if (!blip.label.empty() && (blip.is_ping || blip.is_seeker || show_ally_tags)) {
                        const std::size_t max_len = (blip.is_ping || blip.is_seeker) ? 6u : 3u;
                        const std::string tag = blip.label.size() > max_len ? blip.label.substr(0, max_len) : blip.label;
                        const float tag_w = static_cast<float>(tag.size()) * 6.0f * b_lbl_px;
                        const float lbl_x = std::max(rx0 + 4.0f, std::min(bx + br + 3.0f, rx0 + r_size - tag_w - 4.0f));
                        const float lbl_y = std::max(ry0 + 10.0f, std::min(by - 3.5f * b_lbl_px, ry0 + r_size - 7.0f * b_lbl_px - 3.0f));
                        draw_string_shadow(lbl_x, lbl_y, b_lbl_px, tag,
                                           blip.r, blip.g, blip.b, (blip.is_ping || blip.is_seeker) ? 0.96f : 0.78f);
                    }
                }

                // Footer strip showing distance to active objective or nearest teammate
                draw_rect(rx0 + 1.0f, ry0 + r_size, r_size - 2.0f, footer_h - 1.0f, ar, ag, ab, 0.12f);
                draw_rect(rx0 + 1.0f, ry0 + r_size, r_size - 2.0f, 1.0f, ar, ag, ab, 0.35f);
                const std::string& foot = mode_panel.radar_footer.empty() ? "RADAR" : mode_panel.radar_footer;
                const float fpx = std::max(1.5f, px * 0.82f);
                draw_string_shadow(rx0 + r_pad * 0.7f, ry0 + r_size + 4.0f, fpx,
                                   fit_text(foot, std::max(40.0f, r_size - r_pad * 1.4f), 6.0f * fpx),
                                   ar, ag, ab, 0.98f);
            }

            // First person's crosshair: four short lines around the middle, and a bar under it while dusting
            if (mode_panel.crosshair > 0 && !quick_menu.open && !chat_overlay.open) {
                const float cx = vw * 0.5f, cy = vh * 0.5f;
                const bool ready = mode_panel.crosshair == 2;
                const float cr = 1.0f, cg = ready ? 0.82f : 1.0f, cb = ready ? 0.22f : 1.0f;
                const float gap = ready ? 3.0f : 4.0f, len = 5.0f, half = 0.75f;
                const auto bar = [&](float x, float y, float bw, float bh) {
                    draw_rect(x - 0.75f, y - 0.75f, bw + 1.5f, bh + 1.5f, 0.0f, 0.0f, 0.0f, 0.55f);
                    draw_rect(x, y, bw, bh, cr, cg, cb, 0.95f);
                };
                bar(cx - gap - len, cy - half, len, half * 2.0f);
                bar(cx + gap, cy - half, len, half * 2.0f);
                bar(cx - half, cy - gap - len, half * 2.0f, len);
                bar(cx - half, cy + gap, half * 2.0f, len);
                if (mode_panel.crosshair_fill > 0.0f) {
                    draw_rect(cx - 16.0f, cy + 16.0f, 32.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.55f);
                    draw_rect(cx - 16.0f, cy + 16.0f, 32.0f * mode_panel.crosshair_fill, 3.0f, cr, cg, cb, 0.95f);
                }
            }

            // Urgent Top-Center Action Banner, over the radar if they meet (pulsing glow border for Seeker freeze, IT, Contested, Winner)
            if (!mode_panel.center_alert.empty()) {
                const float apx = std::min(5.0f, px * 1.25f);
                const float acw = 6.0f * apx;
                const float alh = 10.0f * apx;
                const float apad = 6.0f * apx / 2.0f;
                const float aw = std::min(vw - 28.0f,
                                          static_cast<float>(mode_panel.center_alert.size()) * acw + apad * 2.4f);
                const float ah = alh + apad * 1.9f;
                const float ax = std::max(14.0f, (vw - aw) * 0.5f);
                const bool overlaps_card = (mh > 0.0f && (ax + aw) > (mx - 12.0f));
                const bool overlaps_left = (status_right_edge > x0 && ax < (status_right_edge + 12.0f));
                float ay = std::max(18.0f, vh * 0.09f);
                if (overlaps_card) {
                    ay = std::max(ay, my + mh + 12.0f);
                }
                if (overlaps_left) {
                    ay = std::max(ay, status_bottom_edge + 10.0f);
                }
                draw_rect(ax - 3.0f, ay - 3.0f, aw + 6.0f, ah + 6.0f, ar, ag, ab, 0.16f * pulse);
                draw_rect(ax, ay, aw, ah, 0.05f, 0.06f, 0.12f, 0.90f);
                draw_rect(ax, ay, aw, 2.5f * apx / 2.0f, ar, ag, ab, 0.98f * pulse);
                draw_rect(ax, ay + ah - 2.0f, aw, 2.0f, ar, ag, ab, 0.72f * pulse);
                draw_border_rect(ax, ay, aw, ah, ar, ag, ab, 0.65f * pulse);
                const std::string fitted_alert = fit_text(mode_panel.center_alert, std::max(40.0f, aw - apad * 2.4f), acw);
                const float alert_tx = ax + std::max(apad * 1.2f, (aw - static_cast<float>(fitted_alert.size()) * acw) * 0.5f);
                draw_string_shadow(alert_tx, ay + apad + 1.0f, apx, fitted_alert, ar, ag, ab, 1.0f);
            }

            // Bottom-Left Subtle Hotkey Strip with accented [KEY] keycaps & token trimming, clear of the game's ability icons
            if (roster.empty() && !chat_overlay.open && !quick_menu.open && !quick_menu.emote_wheel.open &&
                !mode_panel.hotkey_strip.empty()) {
                const float hpx = std::max(1.5f, px * 0.76f);
                const float hcw = 6.0f * hpx;
                const float hlh = 8.0f * hpx;
                const float hpad = pad * 0.70f;
                const float hx = 14.0f;
                const float max_strip_w = vw - ability_icons_width(vw) - hx;
                auto strip_fits = [&](const std::string& keys) {
                    return static_cast<float>(keys.size()) * hcw + hpad * 2.0f <= max_strip_w;
                };
                std::string strip = fit_hotkeys(mode_panel.hotkey_strip, strip_fits);
                if (!strip_fits(strip)) strip = fit_text(strip, std::max(40.0f, max_strip_w - hpad * 2.0f), hcw);
                const float hw = std::min(max_strip_w, static_cast<float>(strip.size()) * hcw + hpad * 2.0f);
                const float hh = hlh + hpad * 1.4f;
                const float hy = vh - hh - 14.0f;
                if (hw >= 60.0f && !strip.empty()) {
                    draw_rect(hx, hy, hw, hh, 0.04f, 0.05f, 0.10f, 0.74f);
                    draw_border_rect(hx, hy, hw, hh, ar, ag, ab, 0.30f);
                    float sx = hx + hpad;
                    const float sy = hy + hpad * 0.65f;
                    std::size_t pos = 0;
                    while (pos < strip.size()) {
                        const std::size_t lb = strip.find('[', pos);
                        if (lb == std::string::npos) {
                            const std::string seg = strip.substr(pos);
                            draw_string_shadow(sx, sy, hpx, seg, 0.84f, 0.91f, 0.98f, 0.92f);
                            break;
                        }
                        if (lb > pos) {
                            const std::string pre = strip.substr(pos, lb - pos);
                            draw_string_shadow(sx, sy, hpx, pre, 0.84f, 0.91f, 0.98f, 0.92f);
                            sx += static_cast<float>(pre.size()) * hcw;
                        }
                        const std::size_t rb = strip.find(']', lb);
                        if (rb == std::string::npos) {
                            const std::string rest = strip.substr(lb);
                            draw_string_shadow(sx, sy, hpx, rest, ar, ag, ab, 0.98f);
                            break;
                        }
                        const std::string keycap = strip.substr(lb, rb - lb + 1);
                        const float kw = static_cast<float>(keycap.size()) * hcw;
                        draw_rect(sx - 1.5f, sy - 2.0f, kw + 3.0f, hlh + 3.0f, ar, ag, ab, 0.15f);
                        draw_string_shadow(sx, sy, hpx, keycap, ar, ag, ab, 0.98f);
                        sx += kw;
                        pos = rb + 1;
                    }
                }
            }
        }

        // 3. Centered TAB / F9 Player Roster & Scoreboard Modal Overlay
        if (!roster.empty()) {
            std::size_t rchars = 36;
            for (const auto& rl : roster) {
                rchars = std::max(rchars, rl.size());
            }
            float rpx = std::max(2.0f, std::min(3.5f, px * 0.98f));
            const float max_rh = vh - 48.0f;
            while (rpx > 1.5f && (static_cast<float>(roster.size()) * (10.5f * rpx) + pad * 3.0f) > max_rh) {
                rpx -= 0.2f;
            }
            const float rcw = 6.0f * rpx;
            const float rlh = 10.5f * rpx;
            const float rpad = pad * 1.25f;
            const float rw = std::min(vw - 28.0f,
                                      static_cast<float>(rchars) * rcw + rpad * 2.2f);
            const float rh = static_cast<float>(roster.size()) * rlh + rpad * 2.4f;
            const float rx = std::max(14.0f, (vw - rw) * 0.5f);
            const float ry = std::max(24.0f, (vh - rh) * 0.5f) + (1.0f - roster_ease) * 6.0f;

            // Subtle full-screen dim + framed modal card
            draw_rect(0.0f, 0.0f, vw, vh, 0.02f, 0.03f, 0.06f, 0.32f * roster_ease);
            draw_panel(rx, ry, rw, rh, ar, ag, ab, 0.98f * roster_ease);
            draw_rect(rx + 3.0f, ry + 1.0f, rw - 4.0f, rlh + rpad * 0.7f, ar, ag, ab, 0.18f * roster_ease);
            draw_rect(rx + 3.0f, ry + rlh + rpad * 0.7f, rw - 4.0f, 1.0f, ar, ag, ab, 0.45f * roster_ease);

            float cy = ry + rpad * 0.75f;
            const float roster_text_w = std::max(80.0f, rw - rpad * 2.0f);
            for (std::size_t idx = 0; idx < roster.size(); ++idx) {
                const bool is_header = (idx == 0);
                const bool is_footer = (idx + 1 == roster.size() && roster.size() > 1);
                if (is_footer) {
                    const float rfpx = std::max(1.5f, rpx * 0.86f);
                    draw_rect(rx + rpad * 0.6f, cy - 3.0f, rw - rpad * 1.2f, 1.0f, 0.55f, 0.70f, 0.85f, 0.30f * roster_ease);
                    draw_string_shadow(rx + rpad, cy + 2.0f, rfpx,
                                       fit_text(roster[idx], roster_text_w, 6.0f * rfpx),
                                       0.72f, 0.88f, 1.0f, 0.92f * roster_ease);
                } else if (is_header) {
                    draw_string_shadow(rx + rpad, cy, rpx, fit_text(roster[idx], roster_text_w, rcw), ar, ag, ab, 1.0f * roster_ease);
                    cy += rpad * 0.35f;
                } else {
                    const bool is_you = (roster[idx].find("[YOU]") != std::string::npos);
                    if (is_you) {
                        draw_rect(rx + 5.0f, cy - 2.0f, rw - 10.0f, rlh - 1.0f, ar, ag, ab, 0.16f * roster_ease);
                        draw_rect(rx + 5.0f, cy - 2.0f, 3.0f, rlh - 1.0f, ar, ag, ab, 0.95f * roster_ease);
                    } else if (idx % 2 == 0) {
                        draw_rect(rx + 5.0f, cy - 2.0f, rw - 10.0f, rlh - 1.0f, 1.0f, 1.0f, 1.0f, 0.04f * roster_ease);
                    }
                    draw_string_shadow(rx + rpad, cy, rpx, fit_text(roster[idx], roster_text_w, rcw),
                                       is_you ? 1.0f : 0.92f, is_you ? 1.0f : 0.96f, is_you ? 0.94f : 1.0f, 0.98f * roster_ease);
                }
                cy += rlh;
            }
        }

        // 4. Interactive Bottom-Left In-Game Chat & Slash-Command Console (F3 / OPT+3 / '/')
        if (chat_overlay.open) {
            const float cx = 14.0f;
            const float cy0 = chat_top + (1.0f - chat_ease) * 6.0f;

            const bool is_pw = chat_overlay.mask_input;
            const bool is_cmd = !is_pw && !chat_overlay.input_text.empty() && chat_overlay.input_text[0] == '/';
            const float cr = is_pw ? 1.0f : (is_cmd ? 0.30f : ar);
            const float cg = is_pw ? 0.72f : (is_cmd ? 0.92f : ag);
            const float cb = is_pw ? 0.22f : (is_cmd ? 1.0f : ab);

            draw_panel(cx, cy0, cw, ch, cr, cg, cb, 0.98f * chat_ease);
            draw_rect(cx + 3.0f, cy0 + 1.0f, cw - 4.0f, header_h, cr, cg, cb, 0.16f * chat_ease);
            draw_rect(cx + 3.0f, cy0 + header_h, cw - 4.0f, 1.0f, cr, cg, cb, 0.42f * chat_ease);

            const std::string title = !chat_overlay.prompt_title.empty()
                                          ? chat_overlay.prompt_title
                                          : (is_cmd ? "SLASH COMMAND CONSOLE" : "IN-GAME CHAT & COMMANDS");
            draw_string_shadow(cx + cpad + 4.0f, cy0 + cpad * 0.45f, cpx, title, cr, cg, cb, 1.0f * chat_ease);

            float y = cy0 + header_h + cpad * 0.45f;
            const float text_max_w = cw - cpad * 2.0f - 10.0f;
            if (chat_overlay.recent_lines.empty()) {
                draw_string_shadow(cx + cpad + 4.0f, y, cpx,
                                   fit_text("No recent messages. Type to chat or /help for commands.", text_max_w, ccw),
                                   0.66f, 0.74f, 0.84f, 0.88f * chat_ease);
                y += clh;
            } else {
                for (const auto& line : chat_overlay.recent_lines) {
                    float lr = 0.92f, lg = 0.96f, lb = 1.0f;
                    classify_feed_color(line, lr, lg, lb);
                    draw_string_shadow(cx + cpad + 4.0f, y, cpx, fit_text(line, text_max_w, ccw),
                                       lr, lg, lb, 0.96f * chat_ease);
                    y += clh;
                }
            }

            // Highlighted input field with blinking caret, empty placeholder, and inline ghost completion
            const float ibx = cx + cpad;
            const float ibw = cw - cpad * 2.0f;
            const float iby = y + 2.0f;
            const float ibh = clh + cpad * 0.75f;
            draw_rect(ibx, iby, ibw, ibh, 0.08f, 0.11f, 0.20f, 0.95f * chat_ease);
            draw_border_rect(ibx, iby, ibw, ibh, cr, cg, cb, 0.72f * chat_ease);

            const bool caret_on = (std::fmod(anim_t, 1.0f) < 0.55f);
            const std::string shown_in = is_pw ? std::string(chat_overlay.input_text.size(), '*') : chat_overlay.input_text;
            std::string prompt = "> " + shown_in + (caret_on ? "_" : " ");
            const std::size_t max_in_chars = static_cast<std::size_t>(std::max(10.0f, (ibw - 14.0f) / ccw));
            const bool clipped_left = (prompt.size() > max_in_chars);
            if (clipped_left) {
                prompt = "> " + prompt.substr(prompt.size() - (max_in_chars - 2));
            }
            const float in_ty = iby + cpad * 0.35f;
            draw_string_shadow(ibx + 6.0f, in_ty, cpx, prompt,
                               is_cmd ? 0.55f : 1.0f, is_cmd ? 0.98f : 1.0f, 1.0f, 1.0f * chat_ease);
            if (chat_overlay.input_text.empty()) {
                const std::string ph = is_pw ? "ENTER SERVER PASSWORD..." : "TYPE MESSAGE OR /COMMAND...";
                const float ph_x = ibx + 6.0f + static_cast<float>(prompt.size()) * ccw + 2.0f;
                const float ph_avail = (ibx + ibw - 6.0f) - ph_x;
                if (ph_avail > 40.0f) {
                    draw_string_shadow(ph_x, in_ty, cpx, fit_text(ph, ph_avail, ccw),
                                       0.56f, 0.66f, 0.78f, 0.56f * chat_ease);
                }
            } else if (!is_pw && !clipped_left && !chat_overlay.ghost_suffix.empty()) {
                const float gx = ibx + 6.0f + static_cast<float>(2 + shown_in.size()) * ccw;
                const float g_avail = (ibx + ibw - 6.0f) - gx;
                if (g_avail > ccw * 2.0f) {
                    draw_string_shadow(gx, in_ty, cpx, fit_text(chat_overlay.ghost_suffix, g_avail, ccw),
                                       0.45f, 0.80f, 0.92f, 0.50f * chat_ease);
                }
            }

            // Live slash-command autocomplete chip strip
            float hint_y = iby + ibh + 5.0f;
            if (has_chips) {
                const float chpx = std::max(1.40f, cpx * 0.74f);
                const float chcw = 6.0f * chpx;
                const float chh = 7.0f * chpx + 5.0f;
                float chip_x = cx + cpad + 2.0f;
                const float chip_y = iby + ibh + 4.0f;
                const float chip_max_x = cx + cw - cpad - 4.0f;
                for (std::size_t ci = 0; ci < chat_overlay.autocomplete_matches.size(); ++ci) {
                    const std::string& cand = chat_overlay.autocomplete_matches[ci];
                    const float chip_w = static_cast<float>(cand.size()) * chcw + 10.0f;
                    if (chip_x + chip_w > chip_max_x) break;
                    const bool active_chip = (static_cast<int>(ci) == chat_overlay.autocomplete_index);
                    draw_rect(chip_x, chip_y, chip_w, chh,
                              active_chip ? 0.14f : 0.08f, active_chip ? 0.28f : 0.12f, active_chip ? 0.36f : 0.20f,
                              (active_chip ? 0.94f : 0.76f) * chat_ease);
                    draw_border_rect(chip_x, chip_y, chip_w, chh, cr, cg, cb, (active_chip ? 0.85f : 0.32f) * chat_ease);
                    draw_string_shadow(chip_x + 5.0f, chip_y + 2.5f, chpx, cand,
                                       active_chip ? 0.65f : 0.76f, active_chip ? 1.0f : 0.88f, 1.0f,
                                       (active_chip ? 1.0f : 0.86f) * chat_ease);
                    chip_x += chip_w + 5.0f;
                }
                hint_y = chip_y + chh + 4.0f;
            }

            // Hint strip
            const float hpx = std::max(1.45f, cpx * 0.78f);
            draw_string_shadow(cx + cpad + 4.0f, hint_y, hpx,
                               fit_text(chat_overlay.hint_line, text_max_w, 6.0f * hpx),
                               0.72f, 0.86f, 0.96f, 0.90f * chat_ease);
        }

        // 5. Centered Interactive Quick-Action Menu Modal (F2 / OPT+2)
        if (quick_menu.open && !quick_menu.items.empty()) {
            const bool has_sub = !quick_menu.subtitle.empty();
            std::size_t qchars = std::max<std::size_t>(quick_menu.notice ? 30 : 42, quick_menu.title.size() + (quick_menu.notice ? 1 : 4));
            qchars = std::max(qchars, quick_menu.subtitle.size() + 2);
            const std::size_t footer_extra = (quick_menu.items.size() > 16) ? 12u : 0u;
            qchars = std::max(qchars, quick_menu.footer_hint.size() + footer_extra);
            for (std::size_t idx = 0; idx < quick_menu.items.size(); ++idx) {
                std::size_t row_len = quick_menu.items[idx].size() + (quick_menu.notice ? 3 : 14); // "> 1. " + state pill room
                if (idx < quick_menu.shortcuts.size() && !quick_menu.shortcuts[idx].empty()) {
                    row_len += quick_menu.shortcuts[idx].size() + 5;
                }
                qchars = std::max(qchars, row_len);
            }
            if (quick_menu.steady) qchars = std::max<std::size_t>(qchars, 72);
            const float qpx = std::max(2.0f, std::min(3.1f, px * 0.92f));
            const float qcw = 6.0f * qpx;
            const float qlh = 10.5f * qpx;
            const float qpad = pad * 1.15f;
            float qw = std::min(vw - 28.0f,
                                static_cast<float>(qchars) * qcw + qpad * 2.2f);
            // Docked menus keep to the left 42% of the screen, so the middle stays clear
            if (quick_menu.dock_left && !quick_menu.notice) qw = std::min(qw, vw * 0.42f);
            const float spx = std::max(1.5f, qpx * 0.78f);
            const float tabs_h = quick_menu.tabs.empty() ? 0.0f : 8.5f * spx + 8.0f;
            const float header_h = qlh + tabs_h + (has_sub ? (8.5f * spx + 4.0f) : 0.0f) + qpad * 0.85f;
            const float footer_h = qlh + qpad * 0.5f;
            const std::size_t total_items = quick_menu.items.size();
            const int avail_rows = std::max(6, static_cast<int>((vh - header_h - footer_h - qpad * 2.5f - 48.0f) / qlh));
            const std::size_t max_vis = std::min<std::size_t>(total_items, static_cast<std::size_t>(std::min(avail_rows, 16)));
            std::size_t win_start = 0;
            if (total_items > max_vis) {
                const int sel_clamped = std::clamp(quick_menu.selected_index, 0, static_cast<int>(total_items) - 1);
                const int half = static_cast<int>(max_vis) / 2;
                int start_i = sel_clamped - half;
                if (start_i < 0) start_i = 0;
                if (start_i + static_cast<int>(max_vis) > static_cast<int>(total_items)) {
                    start_i = static_cast<int>(total_items) - static_cast<int>(max_vis);
                }
                win_start = static_cast<std::size_t>(start_i);
            }
            const std::size_t win_end = win_start + max_vis;
            // Group titles, when the whole list fits with them. A list that scrolls only gets lines.
            const float title_text_h = qlh * 0.86f;
            const float titles_h = static_cast<float>(quick_menu.section_titles()) * title_text_h;
            const bool show_titles = titles_h > 0.0f && total_items == max_vis &&
                                     static_cast<float>(max_vis) * qlh + titles_h <= static_cast<float>(avail_rows) * qlh;
            // Space between the groups, and under their titles, when that fits too
            const float group_gap = qlh * 0.5f;
            const float title_gap = qlh * 0.2f;
            const float gaps_h = static_cast<float>(quick_menu.section_gaps()) * group_gap +
                                 static_cast<float>(quick_menu.section_titles()) * title_gap;
            const bool show_gaps = gaps_h > 0.0f && total_items == max_vis && (show_titles || titles_h <= 0.0f) &&
                                   static_cast<float>(max_vis) * qlh + titles_h + gaps_h <= static_cast<float>(avail_rows) * qlh;
            const float title_h = title_text_h + (show_gaps ? title_gap : 0.0f);
            // The rules pop-up is read, not picked from: a mark and a little space for each sentence
            const float note_gap = quick_menu.notice ? qlh * 0.35f : 0.0f;
            const float note_indent = quick_menu.notice ? qcw * 1.7f : 0.0f;
            const float notes_h = static_cast<float>(quick_menu.notice_gaps()) * note_gap;
            const float qh = notes_h + header_h + static_cast<float>(max_vis) * qlh + (show_titles ? titles_h : 0.0f) +
                             (show_gaps ? gaps_h : 0.0f) + footer_h + qpad * 1.1f;
            const float qx = quick_menu.dock_left ? std::max(14.0f, vw * 0.04f) : std::max(14.0f, (vw - qw) * 0.5f);
            const float middle = (vh - qh) * 0.5f;
            const float qy = std::max(24.0f, quick_menu.steady ? std::min(middle, vh / 6.0f) : middle) + (1.0f - menu_ease) * 6.0f;

            if (!quick_menu.dock_left) draw_rect(0.0f, 0.0f, vw, vh, 0.02f, 0.03f, 0.06f, 0.38f * menu_ease);
            draw_panel(qx, qy, qw, qh, ar, ag, ab, 0.98f * menu_ease);
            draw_rect(qx + 3.0f, qy + 1.0f, qw - 4.0f, header_h, ar, ag, ab, 0.18f * menu_ease);
            draw_rect(qx + 3.0f, qy + header_h, qw - 4.0f, 1.0f, ar, ag, ab, 0.45f * menu_ease);
            const float row_max_w = qw - qpad * 2.0f - 8.0f;
            draw_string_shadow(qx + qpad + 2.0f, qy + qpad * 0.50f, qpx,
                               fit_text(quick_menu.title, row_max_w, qcw), ar, ag, ab, 1.0f * menu_ease);
            if (!quick_menu.tabs.empty()) {
                const float ty = qy + qpad * 0.50f + qlh * 0.95f;
                float tx = qx + qpad;
                for (std::size_t ti = 0; ti < quick_menu.tabs.size(); ++ti) {
                    const std::string& tab = quick_menu.tabs[ti];
                    const bool on = static_cast<int>(ti) == quick_menu.tab_index;
                    const float tw = static_cast<float>(tab.size()) * 6.0f * spx + 12.0f;
                    if (tx + tw > qx + qw - qpad * 0.6f) break;
                    if (on) {
                        draw_rect(tx, ty - 3.0f, tw, 8.5f * spx + 4.0f, ar, ag, ab, 0.20f * menu_ease);
                        draw_rect(tx, ty + 8.5f * spx - 1.0f, tw, 2.0f, ar, ag, ab, 0.95f * menu_ease);
                    }
                    const float shade = on ? 1.0f : 0.64f;
                    draw_string_shadow(tx + 6.0f, ty, spx, tab, shade, shade, on ? 1.0f : 0.76f, menu_ease);
                    tx += tw + 2.0f;
                }
            }
            if (has_sub) {
                draw_string_shadow(qx + qpad + 2.0f, qy + qpad * 0.50f + qlh * 0.95f + tabs_h, spx,
                                   fit_text(quick_menu.subtitle, row_max_w, 6.0f * spx),
                                   0.78f, 0.90f, 1.0f, 0.94f * menu_ease);
            }

            float cy = qy + header_h + qpad * 0.45f;
            const float bpx = std::max(1.45f, qpx * 0.76f);
            const float bcw = 6.0f * bpx;
            const float sb_reserve = (total_items > max_vis) ? 12.0f : 0.0f;
            for (std::size_t idx = win_start; idx < win_end; ++idx) {
                const bool new_group = idx < quick_menu.section_breaks.size() && !quick_menu.section_breaks[idx].empty();
                const float gap = new_group && show_gaps && idx > 0 ? group_gap : 0.0f;
                cy += gap;
                const bool continued = quick_menu.notice && quick_menu.items[idx].rfind("  ", 0) == 0;
                if (quick_menu.notice && !continued && idx > win_start) cy += note_gap;
                if (new_group && show_titles && quick_menu.section_breaks[idx].size() > 1) {
                    const std::string& group = quick_menu.section_breaks[idx];
                    draw_string_shadow(qx + qpad, cy + title_text_h - 8.0f * bpx - 1.0f, bpx, group, ar, ag, ab, 0.80f * menu_ease);
                    const float line_x = qx + qpad + static_cast<float>(group.size()) * bcw + 6.0f;
                    draw_rect(line_x, cy + title_text_h - 4.5f * bpx - 1.0f, qx + qw - qpad * 0.6f - line_x, 1.0f,
                              ar, ag, ab, 0.28f * menu_ease);
                    cy += title_h;
                } else if (new_group && idx > win_start) {
                    draw_rect(qx + qpad * 0.6f, cy - 2.5f - gap * 0.5f, qw - qpad * 1.2f - sb_reserve, 1.0f,
                              ar, ag, ab, 0.28f * menu_ease);
                }
                const bool sel = (static_cast<int>(idx) == quick_menu.selected_index);
                const bool is_confirm = (quick_menu.items[idx].rfind("CONFIRM:", 0) == 0);
                if (sel) {
                    const float hr = is_confirm ? 1.0f : ar;
                    const float hg = is_confirm ? 0.30f : ag;
                    const float hb = is_confirm ? 0.30f : ab;
                    draw_rect(qx + 5.0f, cy - 2.0f, qw - 10.0f - sb_reserve, qlh - 1.0f, hr, hg, hb, 0.24f * menu_ease);
                    draw_rect(qx + 5.0f, cy - 2.0f, 3.0f, qlh - 1.0f, hr, hg, hb, 0.98f * menu_ease);
                } else if (idx % 2 == 1 && !quick_menu.notice) {
                    draw_rect(qx + 5.0f, cy - 2.0f, qw - 10.0f - sb_reserve, qlh - 1.0f, 1.0f, 1.0f, 1.0f, 0.03f * menu_ease);
                }

                float badge_reserve = sb_reserve;
                const float bh = 7.0f * bpx + 5.0f;
                const float by = cy + (qlh - bh) * 0.35f - 1.5f;
                const bool state_badge = idx < quick_menu.shortcuts.size() && is_state_badge(quick_menu.shortcuts[idx]);
                if (idx < quick_menu.shortcuts.size() && !quick_menu.shortcuts[idx].empty() && !state_badge) {
                    const std::string badge = "[" + quick_menu.shortcuts[idx] + "]";
                    const float bw = static_cast<float>(badge.size()) * bcw + 10.0f;
                    const float bx = qx + qw - qpad - bw - badge_reserve;
                    draw_rect(bx, by, bw, bh, 0.08f, 0.12f, 0.20f, (sel ? 0.92f : 0.72f) * menu_ease);
                    draw_border_rect(bx, by, bw, bh, ar, ag, ab, (sel ? 0.65f : 0.30f) * menu_ease);
                    draw_string_shadow(bx + 5.0f, by + 2.5f, bpx, badge,
                                       sel ? ar : 0.76f, sel ? ag : 0.86f, sel ? ab : 0.96f, 0.96f * menu_ease);
                    badge_reserve += bw + 8.0f;
                }

                // Color-coded state pill (ON, OFF, READY, LOCKED, ACTIVE)
                const std::string& lbl = quick_menu.items[idx];
                const QuickMenuRow row = quick_menu_row(state_badge ? lbl + ": " + quick_menu.shortcuts[idx] : lbl);
                float sr = 0.60f, sg = 0.68f, sb = 0.78f;
                switch (row.tone) {
                    case QuickMenuRow::Tone::Locked: sr = 1.0f; sg = 0.34f; sb = 0.34f; break;
                    case QuickMenuRow::Tone::Ready: sr = 0.65f; sg = 1.0f; sb = 0.32f; break;
                    case QuickMenuRow::Tone::Active: sr = 1.0f; sg = 0.85f; sb = 0.28f; break;
                    case QuickMenuRow::Tone::OnRisky: sr = 1.0f; sg = 0.42f; sb = 0.30f; break;
                    case QuickMenuRow::Tone::On: sr = 0.56f; sg = 1.0f; sb = 0.42f; break;
                    default: break;
                }
                bool pill_shown = false;
                if (!row.tag.empty()) {
                    const std::string& pill = row.tag;
                    const float pw = static_cast<float>(pill.size()) * bcw + 10.0f;
                    const float px_pill = qx + qw - qpad - pw - badge_reserve;
                    if (px_pill > qx + qpad + 120.0f) {
                        draw_rect(px_pill, by, pw, bh, sr, sg, sb, 0.16f * menu_ease);
                        draw_border_rect(px_pill, by, pw, bh, sr, sg, sb, 0.65f * menu_ease);
                        draw_string_shadow(px_pill + 5.0f, by + 2.5f, bpx, pill, sr, sg, sb, 0.98f * menu_ease);
                        badge_reserve += pw + 8.0f;
                        pill_shown = true;
                    }
                }

                const std::string num_pfx = (quick_menu.show_row_numbers && idx < 9) ? (std::to_string(idx + 1) + ". ") : "";
                const std::string row_text = num_pfx + (pill_shown ? row.text : lbl).substr(continued ? 2 : 0);
                if (quick_menu.notice && !continued) {
                    const float mark = std::max(3.0f, qpx * 2.0f);
                    draw_rect(qx + qpad + 1.0f, cy + 3.5f * qpx - mark * 0.5f, mark, mark, ar, ag, ab, 0.95f * menu_ease);
                }
                float tr = 0.88f, tg = 0.93f, tb = 1.0f;
                if (is_confirm) {
                    tr = 1.0f; tg = 0.38f; tb = 0.38f;
                } else if (sel) {
                    tr = 1.0f; tg = 1.0f; tb = 1.0f;
                }
                draw_string_shadow(qx + qpad + note_indent, cy, qpx,
                                   fit_text(row_text, std::max(80.0f, row_max_w - badge_reserve - note_indent), qcw),
                                   tr, tg, tb, 1.0f * menu_ease);
                cy += qlh;
            }

            if (total_items > max_vis) {
                const float sb_x = qx + qw - 9.0f;
                const float sb_y = qy + header_h + qpad * 0.35f;
                const float sb_h = static_cast<float>(max_vis) * qlh;
                draw_rect(sb_x, sb_y, 4.0f, sb_h, 0.10f, 0.14f, 0.24f, 0.85f * menu_ease);
                const float vis_ratio = static_cast<float>(max_vis) / static_cast<float>(total_items);
                const float thumb_h = std::max(18.0f, sb_h * vis_ratio);
                const float scroll_denom = static_cast<float>(total_items - max_vis);
                const float scroll_frac = (scroll_denom > 0.0f) ? (static_cast<float>(win_start) / scroll_denom) : 0.0f;
                const float thumb_y = sb_y + (sb_h - thumb_h) * scroll_frac;
                draw_rect(sb_x, thumb_y, 4.0f, thumb_h, ar, ag, ab, 0.88f * menu_ease);
                if (win_start > 0) {
                    glColor4f_(ar, ag, ab, 0.92f * menu_ease);
                    glBegin_(kGlTriangles);
                    glVertex2f_(sb_x + 2.0f, sb_y - 6.0f);
                    glVertex2f_(sb_x - 2.0f, sb_y - 1.0f);
                    glVertex2f_(sb_x + 6.0f, sb_y - 1.0f);
                    glEnd_();
                }
                if (win_end < total_items) {
                    glColor4f_(ar, ag, ab, 0.92f * menu_ease);
                    glBegin_(kGlTriangles);
                    glVertex2f_(sb_x + 2.0f, sb_y + sb_h + 6.0f);
                    glVertex2f_(sb_x - 2.0f, sb_y + sb_h + 1.0f);
                    glVertex2f_(sb_x + 6.0f, sb_y + sb_h + 1.0f);
                    glEnd_();
                }
            }

            draw_rect(qx + qpad * 0.6f, cy + 2.0f, qw - qpad * 1.2f, 1.0f, 0.55f, 0.70f, 0.85f, 0.30f * menu_ease);
            const float fpx = std::max(1.5f, qpx * 0.82f);
            std::string footer_str = quick_menu.footer_hint;
            if (total_items > max_vis) {
                footer_str = "[" + std::to_string(win_start + 1) + "-" + std::to_string(win_end) +
                             "/" + std::to_string(total_items) + "] " + footer_str;
            }
            draw_string_shadow(qx + qpad, cy + 7.0f, fpx,
                               fit_text(footer_str, row_max_w, 6.0f * fpx),
                               0.72f, 0.88f, 1.0f, 0.94f * menu_ease);
        }

        // 6. Centered 8-Slice Radial Emote Wheel (B key or Quick Menu -> Emote Wheel)
        if (quick_menu.emote_wheel.open && !quick_menu.emote_wheel.labels.empty()) {
            const auto& ew = quick_menu.emote_wheel;
            const int n = static_cast<int>(ew.labels.size());
            const float wcx = vw * 0.5f;
            const float wcy = vh * 0.5f;
            const float w_scale = 0.93f + 0.07f * wheel_ease;
            const float outer_r = std::max(128.0f, std::min(215.0f, std::min(vw, vh) * 0.24f)) * w_scale;
            const float inner_r = outer_r * 0.39f;
            const float mid_r = (outer_r + inner_r) * 0.50f;
            constexpr float kPi = 3.14159265358979323846f;
            const float slice_rad = (2.0f * kPi) / static_cast<float>(n);

            // Subtle vignette + dark radial disc backdrop
            draw_rect(0.0f, 0.0f, vw, vh, 0.02f, 0.03f, 0.06f, 0.34f * wheel_ease);
            draw_filled_circle(wcx, wcy, outer_r + 8.0f, 0.04f, 0.05f, 0.11f, 0.90f * wheel_ease, 48);

            // Draw each annular wedge (slot 0 centered at 12 o'clock / -PI/2)
            for (int i = 0; i < n; ++i) {
                const bool sel = (i == ew.selected_index);
                const float a0 = -kPi * 0.5f + (static_cast<float>(i) - 0.5f) * slice_rad + 0.025f;
                const float a1 = -kPi * 0.5f + (static_cast<float>(i) + 0.5f) * slice_rad - 0.025f;
                const float r_out = sel ? (outer_r + 4.0f) : outer_r;
                const int segs = 8;
                if (sel) {
                    glColor4f_(ar, ag, ab, (0.34f + 0.10f * pulse) * wheel_ease);
                } else {
                    glColor4f_(0.10f, 0.14f, 0.24f, 0.86f * wheel_ease);
                }
                glBegin_(kGlQuads);
                for (int s = 0; s < segs; ++s) {
                    const float t0 = a0 + (a1 - a0) * (static_cast<float>(s) / static_cast<float>(segs));
                    const float t1 = a0 + (a1 - a0) * (static_cast<float>(s + 1) / static_cast<float>(segs));
                    glVertex2f_(wcx + std::cos(t0) * inner_r, wcy + std::sin(t0) * inner_r);
                    glVertex2f_(wcx + std::cos(t0) * r_out,   wcy + std::sin(t0) * r_out);
                    glVertex2f_(wcx + std::cos(t1) * r_out,   wcy + std::sin(t1) * r_out);
                    glVertex2f_(wcx + std::cos(t1) * inner_r, wcy + std::sin(t1) * inner_r);
                }
                glEnd_();
                if (sel) {
                    glColor4f_(ar, ag, ab, 0.96f * wheel_ease);
                    glBegin_(kGlLines);
                    for (int s = 0; s < segs; ++s) {
                        const float t0 = a0 + (a1 - a0) * (static_cast<float>(s) / static_cast<float>(segs));
                        const float t1 = a0 + (a1 - a0) * (static_cast<float>(s + 1) / static_cast<float>(segs));
                        glVertex2f_(wcx + std::cos(t0) * r_out, wcy + std::sin(t0) * r_out);
                        glVertex2f_(wcx + std::cos(t1) * r_out, wcy + std::sin(t1) * r_out);
                        glVertex2f_(wcx + std::cos(t0) * (inner_r + 1.0f), wcy + std::sin(t0) * (inner_r + 1.0f));
                        glVertex2f_(wcx + std::cos(t1) * (inner_r + 1.0f), wcy + std::sin(t1) * (inner_r + 1.0f));
                    }
                    glEnd_();
                }
            }

            // Outer ring, radial spoke dividers, inner hub disc, and active directional pointer notch
            draw_circle_ring(wcx, wcy, outer_r + 8.0f, ar, ag, ab, 0.55f * wheel_ease, 48);
            glColor4f_(ar, ag, ab, 0.24f * wheel_ease);
            glBegin_(kGlLines);
            for (int i = 0; i < n; ++i) {
                const float spoke_a = -kPi * 0.5f + (static_cast<float>(i) - 0.5f) * slice_rad;
                glVertex2f_(wcx + std::cos(spoke_a) * inner_r, wcy + std::sin(spoke_a) * inner_r);
                glVertex2f_(wcx + std::cos(spoke_a) * outer_r, wcy + std::sin(spoke_a) * outer_r);
            }
            glEnd_();
            draw_filled_circle(wcx, wcy, inner_r - 2.0f, 0.06f, 0.08f, 0.16f, 0.96f * wheel_ease, 36);
            draw_circle_ring(wcx, wcy, inner_r - 2.0f, ar, ag, ab, 0.78f * wheel_ease, 36);
            if (ew.selected_index >= 0 && ew.selected_index < n) {
                const float pa = -kPi * 0.5f + static_cast<float>(ew.selected_index) * slice_rad;
                const float px_tip = wcx + std::cos(pa) * (inner_r + 9.0f);
                const float py_tip = wcy + std::sin(pa) * (inner_r + 9.0f);
                const float px_l = wcx + std::cos(pa - 0.16f) * (inner_r - 3.0f);
                const float py_l = wcy + std::sin(pa - 0.16f) * (inner_r - 3.0f);
                const float px_r = wcx + std::cos(pa + 0.16f) * (inner_r - 3.0f);
                const float py_r = wcy + std::sin(pa + 0.16f) * (inner_r - 3.0f);
                glColor4f_(ar, ag, ab, 0.98f * wheel_ease);
                glBegin_(kGlTriangles);
                glVertex2f_(px_tip, py_tip);
                glVertex2f_(px_l, py_l);
                glVertex2f_(px_r, py_r);
                glEnd_();
            }

            // Stacked keycap number pill + centered emote label per slice (prevents spoke crowding on 3/9 o'clock)
            const float lpx = std::max(1.55f, std::min(2.35f, px * 0.80f));
            const float lcw = 6.0f * lpx;
            const float llh = 8.0f * lpx;
            for (int i = 0; i < n; ++i) {
                const bool sel = (i == ew.selected_index);
                const float mid_a = -kPi * 0.5f + static_cast<float>(i) * slice_rad;
                const float lx = wcx + std::cos(mid_a) * mid_r;
                const float ly = wcy + std::sin(mid_a) * mid_r;
                const std::string& elbl = ew.labels[static_cast<std::size_t>(i)];
                const float tw = static_cast<float>(elbl.size()) * lcw;
                draw_string_shadow(lx - tw * 0.5f, ly - llh * 0.45f, lpx, elbl,
                                   sel ? 1.0f : 0.86f, sel ? 1.0f : 0.93f, 1.0f, 1.0f * wheel_ease);
            }

            // Center Hub: Title + Active Character + Fitted Selected Emote
            const float hpx = std::max(1.5f, lpx * 0.86f);
            const float hub_max_w = (inner_r - 10.0f) * 1.85f;
            const std::string hdr = "EMOTES";
            draw_string_shadow(wcx - static_cast<float>(hdr.size()) * 3.0f * hpx, wcy - 14.0f * hpx, hpx,
                               hdr, ar, ag, ab, 1.0f * wheel_ease);
            const std::string cname = fit_text(ew.character_name, hub_max_w, 6.0f * hpx);
            draw_string_shadow(wcx - static_cast<float>(cname.size()) * 3.0f * hpx, wcy - 3.5f * hpx, hpx,
                               cname, 0.95f, 0.97f, 1.0f, 0.98f * wheel_ease);
            if (ew.selected_index >= 0 && ew.selected_index < n) {
                const std::string active_lbl = fit_text(ew.labels[static_cast<std::size_t>(ew.selected_index)], hub_max_w, 6.0f * hpx);
                draw_string_shadow(wcx - static_cast<float>(active_lbl.size()) * 3.0f * hpx, wcy + 7.0f * hpx, hpx,
                                   active_lbl, 1.0f, 0.88f, 0.35f, 1.0f * wheel_ease);
            }

            // Bottom Quote + Footer Hint pill below wheel
            const float fpx = std::max(1.5f, lpx * 0.84f);
            const float fcw = 6.0f * fpx;
            const std::string raw_sub = (ew.selected_index >= 0 && ew.selected_index < static_cast<int>(ew.subtitles.size()))
                                            ? ew.subtitles[static_cast<std::size_t>(ew.selected_index)]
                                            : "";
            const std::string quote = raw_sub.empty() ? "" : ("\"" + raw_sub + "\"");
            const std::string foot = ew.footer_hint;
            const float box_w = std::min(vw - 28.0f,
                                         std::max(static_cast<float>(quote.size()), static_cast<float>(foot.size())) * fcw + 26.0f);
            const float box_h = (quote.empty() ? 1.0f : 2.1f) * (9.0f * fpx) + 14.0f;
            const float bx = wcx - box_w * 0.5f;
            const float by = std::min(vh - box_h - 10.0f, wcy + outer_r + 18.0f);
            draw_panel(bx, by, box_w, box_h, ar, ag, ab, 0.94f * wheel_ease);
            float fy = by + 6.0f;
            const float pill_max_w = std::max(80.0f, box_w - 20.0f);
            if (!quote.empty()) {
                const std::string fq = fit_text(quote, pill_max_w, fcw);
                float qr = 1.0f, qg = 0.95f, qb = 0.72f;
                if (raw_sub.find("[+2 HP Rally]") != std::string::npos) { qr = 0.68f; qg = 1.0f; qb = 0.42f; }
                else if (raw_sub.find("[Ping Beacon]") != std::string::npos) { qr = 1.0f; qg = 0.88f; qb = 0.34f; }
                draw_string_shadow(wcx - static_cast<float>(fq.size()) * 3.0f * fpx, fy, fpx, fq,
                                   qr, qg, qb, 0.98f * wheel_ease);
                fy += 9.5f * fpx;
            }
            const std::string ff = fit_text(foot, pill_max_w, fcw);
            draw_string_shadow(wcx - static_cast<float>(ff.size()) * 3.0f * fpx, fy, fpx, ff,
                               0.72f, 0.88f, 1.0f, 0.94f * wheel_ease);
        }

        glMatrixMode_(kGlModelview);
        glPopMatrix_();
        glMatrixMode_(kGlProjection);
        if (saved_proj) {
            glLoadMatrixf_(prev_proj);
        } else {
            glPopMatrix_();
        }

        if (glPopClientAttrib_) {
            glPopClientAttrib_();
        }
        glPopAttrib_();

        if (glActiveTexture_) {
            glActiveTexture_(static_cast<unsigned>(prev_active_tex));
        }
        if (prev_arb_vp) {
            glEnable_(kGlVertexProgramArb);
        }
        if (prev_arb_fp) {
            glEnable_(kGlFragmentProgramArb);
        }
        if (glUseProgram_ && prev_prog != 0) {
            glUseProgram_(prev_prog);
        }

        if (!first_render_recorded_) {
            first_render_recorded_ = true;
            const unsigned err = glGetError_ ? glGetError_() : 0;
            first_render_diag_ =
                "[multiplayer] GlHudOverlay active (viewport=" + std::to_string(vp[2]) + "x" +
                std::to_string(vp[3]) + ", prev_glsl=" + std::to_string(prev_prog) +
                ", arb_vp=" + (prev_arb_vp ? "1" : "0") +
                ", arb_fp=" + (prev_arb_fp ? "1" : "0") +
                ", gl_err=" + std::to_string(err) + ")";
        }
    }

    std::string take_first_render_diagnostic() {
        std::string out;
        out.swap(first_render_diag_);
        return out;
    }

private:
    struct HudMessage {
        std::string text;
        std::chrono::steady_clock::time_point created;
        float duration_sec;
    };

    // GL constants (identical across Linux & macOS OpenGL 2.1)
    static constexpr unsigned kGlExtensions = 0x1F03;
    static constexpr unsigned kGlViewport = 0x0BA2;
    static constexpr unsigned kGlProjectionMatrix = 0x0BA7;
    static constexpr unsigned kGlMaxTextureUnits = 0x84E2;
    static constexpr unsigned kGlCurrentProgram = 0x8B8D;
    static constexpr unsigned kGlActiveTexture = 0x84E0;
    static constexpr unsigned kGlTexture0 = 0x84C0;
    static constexpr unsigned kGlVertexProgramArb = 0x8620;
    static constexpr unsigned kGlFragmentProgramArb = 0x8804;
    static constexpr unsigned kGlTexture1D = 0x0DE0;
    static constexpr unsigned kGlTexture2D = 0x0DE1;
    static constexpr unsigned kGlTexture3D = 0x806F;
    static constexpr unsigned kGlTextureCubeMap = 0x8513;
    static constexpr unsigned kGlTextureRectArb = 0x84F5;
    static constexpr unsigned kGlFrontAndBack = 0x0408;
    static constexpr unsigned kGlFill = 0x1B02;
    static constexpr unsigned kGlAllAttribBits = 0x000FFFFF;
    static constexpr unsigned kGlClientAllAttribBits = 0xFFFFFFFF;
    static constexpr unsigned kGlDepthTest = 0x0B71;
    static constexpr unsigned kGlCullFace = 0x0B44;
    static constexpr unsigned kGlScissorTest = 0x0C11;
    static constexpr unsigned kGlLighting = 0x0B50;
    static constexpr unsigned kGlFog = 0x0B60;
    static constexpr unsigned kGlStencilTest = 0x0B90;
    static constexpr unsigned kGlAlphaTest = 0x0BC0;
    static constexpr unsigned kGlColorLogicOp = 0x0BF2;
    static constexpr unsigned kGlBlend = 0x0BE2;
    static constexpr unsigned kGlFuncAdd = 0x8006;
    static constexpr unsigned kGlSrcAlpha = 0x0302;
    static constexpr unsigned kGlOneMinusSrcAlpha = 0x0303;
    static constexpr unsigned kGlProjection = 0x1701;
    static constexpr unsigned kGlModelview = 0x1700;
    static constexpr unsigned kGlLines = 0x0001;
    static constexpr unsigned kGlLineLoop = 0x0002;
    static constexpr unsigned kGlTriangles = 0x0004;
    static constexpr unsigned kGlQuads = 0x0007;

    using GlGetStringFn = const unsigned char* (*)(unsigned);
    using GlGetErrorFn = unsigned (*)();
    using GlIsEnabledFn = unsigned char (*)(unsigned);
    using GlActiveTextureFn = void (*)(unsigned);
    using GlColorMaskFn = void (*)(unsigned char, unsigned char, unsigned char, unsigned char);
    using GlPolygonModeFn = void (*)(unsigned, unsigned);
    using GlGetIntegervFn = void (*)(unsigned, int*);
    using GlGetFloatvFn = void (*)(unsigned, float*);
    using GlLoadMatrixfFn = void (*)(const float*);
    using GlBlendEquationFn = void (*)(unsigned);
    using GlUseProgramFn = void (*)(unsigned);
    using GlPushAttribFn = void (*)(unsigned);
    using GlPopAttribFn = void (*)();
    using GlPushClientAttribFn = void (*)(unsigned);
    using GlPopClientAttribFn = void (*)();
    using GlEnableDisableFn = void (*)(unsigned);
    using GlBlendFuncFn = void (*)(unsigned, unsigned);
    using GlMatrixModeFn = void (*)(unsigned);
    using GlPushPopMatrixFn = void (*)();
    using GlLoadIdentityFn = void (*)();
    using GlOrthoFn = void (*)(double, double, double, double, double, double);
    using GlColor4fFn = void (*)(float, float, float, float);
    using GlBeginFn = void (*)(unsigned);
    using GlEndFn = void (*)();
    using GlVertex2fFn = void (*)(float, float);

    template <typename T>
    T load_gl_sym(void* handle, const char* name) const {
        if (find_gl_) return reinterpret_cast<T>(find_gl_(name));
        void* p = dlsym(RTLD_DEFAULT, name);
        if (!p && handle) {
            p = dlsym(handle, name);
        }
        return reinterpret_cast<T>(p);
    }

    bool ensure_gl_loaded() {
        if (!gl_checked_) {
            gl_checked_ = true;
            void* handle = nullptr;
            if (!find_gl_) {
#ifdef __APPLE__
                handle = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_NOLOAD);
                if (!handle) {
                    handle = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY);
                }
#else
                handle = dlopen("libGL.so.1", RTLD_LAZY | RTLD_NOLOAD);
#endif
            }
            glGetString_        = load_gl_sym<GlGetStringFn>(handle, "glGetString");
            glGetError_         = load_gl_sym<GlGetErrorFn>(handle, "glGetError");
            glIsEnabled_        = load_gl_sym<GlIsEnabledFn>(handle, "glIsEnabled");
            glActiveTexture_    = load_gl_sym<GlActiveTextureFn>(handle, "glActiveTexture");
            if (!glActiveTexture_) {
                glActiveTexture_ = load_gl_sym<GlActiveTextureFn>(handle, "glActiveTextureARB");
            }
            glColorMask_        = load_gl_sym<GlColorMaskFn>(handle, "glColorMask");
            glPolygonMode_      = load_gl_sym<GlPolygonModeFn>(handle, "glPolygonMode");
            glGetIntegerv_      = load_gl_sym<GlGetIntegervFn>(handle, "glGetIntegerv");
            glGetFloatv_        = load_gl_sym<GlGetFloatvFn>(handle, "glGetFloatv");
            glLoadMatrixf_      = load_gl_sym<GlLoadMatrixfFn>(handle, "glLoadMatrixf");
            glBlendEquation_    = load_gl_sym<GlBlendEquationFn>(handle, "glBlendEquation");
            glUseProgram_       = load_gl_sym<GlUseProgramFn>(handle, "glUseProgram");
            glPushAttrib_       = load_gl_sym<GlPushAttribFn>(handle, "glPushAttrib");
            glPopAttrib_        = load_gl_sym<GlPopAttribFn>(handle, "glPopAttrib");
            glPushClientAttrib_ = load_gl_sym<GlPushClientAttribFn>(handle, "glPushClientAttrib");
            glPopClientAttrib_  = load_gl_sym<GlPopClientAttribFn>(handle, "glPopClientAttrib");
            glEnable_           = load_gl_sym<GlEnableDisableFn>(handle, "glEnable");
            glDisable_          = load_gl_sym<GlEnableDisableFn>(handle, "glDisable");
            glBlendFunc_        = load_gl_sym<GlBlendFuncFn>(handle, "glBlendFunc");
            glMatrixMode_       = load_gl_sym<GlMatrixModeFn>(handle, "glMatrixMode");
            glPushMatrix_       = load_gl_sym<GlPushPopMatrixFn>(handle, "glPushMatrix");
            glPopMatrix_        = load_gl_sym<GlPushPopMatrixFn>(handle, "glPopMatrix");
            glLoadIdentity_     = load_gl_sym<GlLoadIdentityFn>(handle, "glLoadIdentity");
            glOrtho_            = load_gl_sym<GlOrthoFn>(handle, "glOrtho");
            glColor4f_          = load_gl_sym<GlColor4fFn>(handle, "glColor4f");
            glBegin_            = load_gl_sym<GlBeginFn>(handle, "glBegin");
            glEnd_              = load_gl_sym<GlEndFn>(handle, "glEnd");
            glVertex2f_         = load_gl_sym<GlVertex2fFn>(handle, "glVertex2f");

            gl_ready_ = glGetIntegerv_ && glPushAttrib_ && glPopAttrib_ &&
                        glEnable_ && glDisable_ && glBlendFunc_ &&
                        glMatrixMode_ && glPushMatrix_ && glPopMatrix_ &&
                        glLoadIdentity_ && glOrtho_ && glColor4f_ &&
                        glBegin_ && glEnd_ && glVertex2f_;
        }

        if (gl_ready_ && !exts_checked_ && glGetString_) {
            if (const char* exts = reinterpret_cast<const char*>(glGetString_(kGlExtensions))) {
                exts_checked_ = true;
                has_arb_vp_ = std::strstr(exts, "GL_ARB_vertex_program") != nullptr;
                has_arb_fp_ = std::strstr(exts, "GL_ARB_fragment_program") != nullptr;
                has_tex_rect_ = std::strstr(exts, "GL_ARB_texture_rectangle") != nullptr ||
                                std::strstr(exts, "GL_EXT_texture_rectangle") != nullptr;
                int units = 4;
                glGetIntegerv_(kGlMaxTextureUnits, &units);
                if (units > 0) {
                    max_tex_units_ = static_cast<unsigned>(units);
                }
            }
        }
        return gl_ready_;
    }

    void draw_rect(float x, float y, float w, float h, float r, float g, float b, float a) {
        glColor4f_(r, g, b, a);
        glBegin_(kGlQuads);
        glVertex2f_(x, y);
        glVertex2f_(x + w, y);
        glVertex2f_(x + w, y + h);
        glVertex2f_(x, y + h);
        glEnd_();
    }

    void draw_border_rect(float x, float y, float w, float h, float r, float g, float b, float a) {
        glColor4f_(r, g, b, a);
        glBegin_(kGlLineLoop);
        glVertex2f_(x + 0.5f, y + 0.5f);
        glVertex2f_(x + w - 0.5f, y + 0.5f);
        glVertex2f_(x + w - 0.5f, y + h - 0.5f);
        glVertex2f_(x + 0.5f, y + h - 0.5f);
        glEnd_();
    }

    void draw_panel(float x, float y, float w, float h, float ar, float ag, float ab, float accent_alpha) {
        draw_rect(x, y, w, h, 0.04f, 0.05f, 0.11f, 0.84f);
        draw_rect(x + 1.0f, y + 1.0f, w - 2.0f, 1.5f, 1.0f, 1.0f, 1.0f, 0.07f);
        draw_border_rect(x, y, w, h, ar, ag, ab, accent_alpha * 0.42f);
        draw_rect(x, y, 3.5f, h, ar, ag, ab, accent_alpha);
    }

    void draw_circle_ring(float cx, float cy, float radius, float r, float g, float b, float a, int segs) {
        constexpr float kTwoPi = 6.2831853f;
        glColor4f_(r, g, b, a);
        glBegin_(kGlLineLoop);
        for (int i = 0; i < segs; ++i) {
            const float ang = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
            glVertex2f_(cx + std::cos(ang) * radius, cy + std::sin(ang) * radius);
        }
        glEnd_();
    }

    void draw_filled_circle(float cx, float cy, float radius, float r, float g, float b, float a, int segs) {
        constexpr float kTwoPi = 6.2831853f;
        glColor4f_(r, g, b, a);
        glBegin_(kGlTriangles);
        for (int i = 0; i < segs; ++i) {
            const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
            const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segs);
            glVertex2f_(cx, cy);
            glVertex2f_(cx + std::cos(a0) * radius, cy + std::sin(a0) * radius);
            glVertex2f_(cx + std::cos(a1) * radius, cy + std::sin(a1) * radius);
        }
        glEnd_();
    }

    static void classify_feed_color(const std::string& text, float& r, float& g, float& b) {
        std::string low;
        low.reserve(text.size());
        for (unsigned char c : text) low.push_back(static_cast<char>(std::tolower(c)));
        if (low.find("[whisper ") != std::string::npos ||
            low.rfind("[from ", 0) == 0 ||
            low.rfind("[to ", 0) == 0) {
            r = 0.88f; g = 0.56f; b = 1.0f; // Private Whisper Violet
        } else if (low.find("low on mental health") != std::string::npos ||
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
            r = 1.0f; g = 0.38f; b = 0.38f; // Alert Red
        } else if (low.find("win") != std::string::npos ||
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
            r = 1.0f; g = 0.86f; b = 0.28f; // Celebration Gold
        } else if (low.find("joined") != std::string::npos ||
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
            r = 0.38f; g = 0.94f; b = 1.0f; // Psychic Cyan
        } else {
            r = 0.95f; g = 0.97f; b = 1.0f; // Crisp White
        }
    }

    void draw_string_shadow(float x, float y, float px, const std::string& text,
                            float r, float g, float b, float a) {
        const float off = std::max(1.0f, px * 0.45f);
        draw_string(x + off, y + off, px, text, 0.0f, 0.0f, 0.0f, a * 0.72f);
        draw_string(x, y, px, text, r, g, b, a);
    }

    // Compact 5x7 uppercase/ASCII bitmap glyph lookup (5 columns x 7 rows packed as 7 rows of 5 bits)
    static void glyph_5x7(char c, std::uint8_t rows[7]) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
        static const std::uint8_t kSpace[7] = {0, 0, 0, 0, 0, 0, 0};
        auto set = [&](std::uint8_t r0, std::uint8_t r1, std::uint8_t r2, std::uint8_t r3,
                       std::uint8_t r4, std::uint8_t r5, std::uint8_t r6) {
            rows[0] = r0; rows[1] = r1; rows[2] = r2; rows[3] = r3;
            rows[4] = r4; rows[5] = r5; rows[6] = r6;
        };
        switch (c) {
            case 'A': set(0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11); break;
            case 'B': set(0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E); break;
            case 'C': set(0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E); break;
            case 'D': set(0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C); break;
            case 'E': set(0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F); break;
            case 'F': set(0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10); break;
            case 'G': set(0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F); break;
            case 'H': set(0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11); break;
            case 'I': set(0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E); break;
            case 'J': set(0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C); break;
            case 'K': set(0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11); break;
            case 'L': set(0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F); break;
            case 'M': set(0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11); break;
            case 'N': set(0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11); break;
            case 'O': set(0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E); break;
            case 'P': set(0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10); break;
            case 'Q': set(0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D); break;
            case 'R': set(0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11); break;
            case 'S': set(0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E); break;
            case 'T': set(0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04); break;
            case 'U': set(0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E); break;
            case 'V': set(0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04); break;
            case 'W': set(0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11); break;
            case 'X': set(0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11); break;
            case 'Y': set(0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04); break;
            case 'Z': set(0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F); break;
            case '0': set(0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E); break;
            case '1': set(0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E); break;
            case '2': set(0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F); break;
            case '3': set(0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E); break;
            case '4': set(0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02); break;
            case '5': set(0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E); break;
            case '6': set(0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E); break;
            case '7': set(0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08); break;
            case '8': set(0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E); break;
            case '9': set(0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E); break;
            case ':': set(0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00); break;
            case '.': set(0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C); break;
            case ',': set(0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08); break;
            case '!': set(0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04); break;
            case '-': set(0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00); break;
            case '_': set(0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F); break;
            case '/': set(0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10); break;
            case '|': set(0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04); break;
            case '[': set(0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E); break;
            case ']': set(0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E); break;
            case '(': set(0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02); break;
            case ')': set(0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08); break;
            case '\'': set(0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00); break;
            case '=': set(0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00); break;
            case '+': set(0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00); break;
            case '#': set(0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A); break;
            case '@': set(0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E); break;
            case '&': set(0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D); break;
            case '?': set(0x0E, 0x11, 0x02, 0x04, 0x04, 0x00, 0x04); break;
            case '>': set(0x10, 0x08, 0x04, 0x02, 0x04, 0x08, 0x10); break;
            case '<': set(0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02); break;
            case '^': set(0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00); break;
            case '%': set(0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03); break;
            case '*': set(0x00, 0x15, 0x0E, 0x1F, 0x0E, 0x15, 0x00); break;
            case '"': set(0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00); break;
            case ';': set(0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x08); break;
            case '$': set(0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04); break;
            default: std::memcpy(rows, kSpace, 7); break;
        }
    }

    void draw_string(float x, float y, float px, const std::string& text, float r, float g, float b, float a) {
        glColor4f_(r, g, b, a);
        glBegin_(kGlQuads);
        float cx = x;
        for (char c : text) {
            std::uint8_t rows[7];
            glyph_5x7(c, rows);
            for (int row = 0; row < 7; ++row) {
                const std::uint8_t bits = rows[row];
                if (!bits) continue;
                for (int col = 0; col < 5; ++col) {
                    if (bits & (1u << (4 - col))) {
                        const float x1 = cx + static_cast<float>(col) * px;
                        const float y1 = y + static_cast<float>(row) * px;
                        glVertex2f_(x1, y1);
                        glVertex2f_(x1 + px, y1);
                        glVertex2f_(x1 + px, y1 + px);
                        glVertex2f_(x1, y1 + px);
                    }
                }
            }
            cx += 6.0f * px;
        }
        glEnd_();
    }

    Framerate framerate_;
    std::mutex mutex_;
    std::string status_line_;
    std::deque<HudMessage> messages_;
    std::vector<std::string> roster_lines_;
    bool show_roster_ = false;
    ModeHudPanel mode_panel_;
    ChatOverlayState chat_overlay_;
    QuickMenuOverlayState quick_menu_;
    int ui_scale_percent_ = kUiScaleDefault;
    bool prev_roster_open_ = false;
    bool prev_chat_open_ = false;
    bool prev_menu_open_ = false;
    bool prev_wheel_open_ = false;
    std::chrono::steady_clock::time_point roster_open_at_{};
    std::chrono::steady_clock::time_point chat_open_at_{};
    std::chrono::steady_clock::time_point menu_open_at_{};
    std::chrono::steady_clock::time_point wheel_open_at_{};

    void* (*find_gl_)(const char*) = nullptr;
    bool gl_checked_ = false;
    bool exts_checked_ = false;
    bool gl_ready_ = false;
    bool has_arb_vp_ = false;
    bool has_arb_fp_ = false;
    bool has_tex_rect_ = false;
    unsigned max_tex_units_ = 4;
    bool first_render_recorded_ = false;
    std::string first_render_diag_;
    GlGetStringFn glGetString_ = nullptr;
    GlGetErrorFn glGetError_ = nullptr;
    GlIsEnabledFn glIsEnabled_ = nullptr;
    GlActiveTextureFn glActiveTexture_ = nullptr;
    GlColorMaskFn glColorMask_ = nullptr;
    GlPolygonModeFn glPolygonMode_ = nullptr;
    GlGetIntegervFn glGetIntegerv_ = nullptr;
    GlGetFloatvFn glGetFloatv_ = nullptr;
    GlLoadMatrixfFn glLoadMatrixf_ = nullptr;
    GlBlendEquationFn glBlendEquation_ = nullptr;
    GlUseProgramFn glUseProgram_ = nullptr;
    GlPushAttribFn glPushAttrib_ = nullptr;
    GlPopAttribFn glPopAttrib_ = nullptr;
    GlPushClientAttribFn glPushClientAttrib_ = nullptr;
    GlPopClientAttribFn glPopClientAttrib_ = nullptr;
    GlEnableDisableFn glEnable_ = nullptr;
    GlEnableDisableFn glDisable_ = nullptr;
    GlBlendFuncFn glBlendFunc_ = nullptr;
    GlMatrixModeFn glMatrixMode_ = nullptr;
    GlPushPopMatrixFn glPushMatrix_ = nullptr;
    GlPushPopMatrixFn glPopMatrix_ = nullptr;
    GlLoadIdentityFn glLoadIdentity_ = nullptr;
    GlOrthoFn glOrtho_ = nullptr;
    GlColor4fFn glColor4f_ = nullptr;
    GlBeginFn glBegin_ = nullptr;
    GlEndFn glEnd_ = nullptr;
    GlVertex2fFn glVertex2f_ = nullptr;
};

} // namespace psycoop

#endif // __linux__ || __APPLE__
