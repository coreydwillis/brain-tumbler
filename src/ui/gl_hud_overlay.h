#pragma once

// Minimal, zero-dependency OpenGL 2.1 2D HUD overlay for Linux & macOS.
// Renders a persistent top-left status banner plus fading multiplayer event lines
// directly before SDL_GL_SwapBuffers / -[NSOpenGLContext flushBuffer], so status
// text is visible on EVERY screen (intro, STMU Main Menu, loading, and in-game).

#if defined(__linux__) || defined(__APPLE__)

#include "ui/mode_hud_types.h"

#include <algorithm>
#include <chrono>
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

    void push_message(const std::string& msg, float duration_sec = 10.0f) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto now = std::chrono::steady_clock::now();
        messages_.push_front(HudMessage{msg, now, duration_sec});
        while (messages_.size() > 6) {
            messages_.pop_back();
        }
    }

    void render_if_available() {
        if (!ensure_gl_loaded()) {
            return;
        }

        std::string status;
        std::vector<std::pair<std::string, float>> active_msgs;
        std::vector<std::string> roster;
        ModeHudPanel mode_panel;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            status = status_line_;
            mode_panel = mode_panel_;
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
                const float age = std::chrono::duration<float>(now - m.created).count();
                const float remaining = m.duration_sec - age;
                if (remaining > 0.0f) {
                    const float alpha = std::min(1.0f, remaining / 1.5f);
                    active_msgs.emplace_back(m.text, alpha);
                }
            }
        }

        if (status.empty() && active_msgs.empty() && roster.empty() && !mode_panel.visible) {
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
        glOrtho_(0.0, static_cast<double>(vp[2]), static_cast<double>(vp[3]), 0.0, -1.0, 1.0);

        glMatrixMode_(kGlModelview);
        glPushMatrix_();
        glLoadIdentity_();

        // Scale crisp 5x7 font proportionally for 720p..4K displays
        const float px = std::max(2.0f, std::min(4.0f, static_cast<float>(vp[3]) / 360.0f));
        const float char_w = 6.0f * px;
        const float line_h = 10.0f * px;
        const float pad = 8.0f * px / 2.0f;
        const float x0 = 14.0f;
        const float y0 = 14.0f;

        std::size_t max_chars = status.size();
        for (const auto& [txt, _] : active_msgs) {
            max_chars = std::max(max_chars, txt.size());
        }
        for (const auto& rline : roster) {
            max_chars = std::max(max_chars, rline.size());
        }
        const std::size_t line_count = (status.empty() ? 0 : 1) + active_msgs.size() + roster.size();
        if (line_count > 0) {
            const float box_w = static_cast<float>(max_chars) * char_w + pad * 2.0f;
            const float box_h = static_cast<float>(line_count) * line_h + pad * 2.0f;

            // Translucent dark backdrop + subtle accent left border
            draw_rect(x0, y0, box_w, box_h, 0.05f, 0.06f, 0.11f, 0.78f);
            draw_rect(x0, y0, 3.0f * px / 2.0f, box_h, 0.65f, 1.0f, 0.30f, 0.95f);

            float cy = y0 + pad;
            if (!status.empty()) {
                draw_string(x0 + pad, cy, px, status, 0.65f, 1.0f, 0.30f, 1.0f);
                cy += line_h;
            }
            for (const auto& [txt, alpha] : active_msgs) {
                draw_string(x0 + pad, cy, px, txt, 0.95f, 0.97f, 1.0f, alpha);
                cy += line_h;
            }
            for (const auto& rline : roster) {
                draw_string(x0 + pad, cy, px, rline, 0.72f, 0.92f, 1.0f, 1.0f);
                cy += line_h;
            }
        }

        // Top-right Gamemode Rules & Live Scoreboard Panel + Top-Center Urgent Banner + Teammate Radar
        if (mode_panel.visible && (!mode_panel.title.empty() || !mode_panel.center_alert.empty())) {
            float ar = 0.65f, ag = 1.0f, ab = 0.30f; // Lime
            if (mode_panel.accent == ModeHudAccent::Red) {
                ar = 1.0f; ag = 0.28f; ab = 0.28f;
            } else if (mode_panel.accent == ModeHudAccent::Cyan) {
                ar = 0.30f; ag = 0.90f; ab = 1.0f;
            } else if (mode_panel.accent == ModeHudAccent::Gold) {
                ar = 1.0f; ag = 0.82f; ab = 0.22f;
            }

            float my = 14.0f;
            float mh = 0.0f;
            if (!mode_panel.title.empty()) {
                std::size_t mchars = mode_panel.title.size();
                mchars = std::max(mchars, mode_panel.subtitle.size());
                mchars = std::max(mchars, mode_panel.role_banner.size());
                for (const auto& sline : mode_panel.scoreboard_lines) {
                    mchars = std::max(mchars, sline.size());
                }
                const std::size_t mlines = 1 + (mode_panel.subtitle.empty() ? 0 : 1) +
                                           (mode_panel.role_banner.empty() ? 0 : 1) +
                                           mode_panel.scoreboard_lines.size();
                const float mw = static_cast<float>(mchars) * char_w + pad * 2.0f + 4.0f;
                mh = static_cast<float>(mlines) * line_h + pad * 2.0f;
                const float mx = std::max(x0, static_cast<float>(vp[2]) - mw - 14.0f);

                draw_rect(mx, my, mw, mh, 0.05f, 0.06f, 0.12f, 0.82f);
                draw_rect(mx, my, 3.5f * px / 2.0f, mh, ar, ag, ab, 0.98f);

                float cy = my + pad;
                draw_string(mx + pad + 3.0f, cy, px, mode_panel.title, ar, ag, ab, 1.0f);
                cy += line_h;
                if (!mode_panel.subtitle.empty()) {
                    draw_string(mx + pad + 3.0f, cy, px, mode_panel.subtitle, 0.95f, 0.97f, 1.0f, 1.0f);
                    cy += line_h;
                }
                if (!mode_panel.role_banner.empty()) {
                    draw_string(mx + pad + 3.0f, cy, px, mode_panel.role_banner, ar, ag, ab, 1.0f);
                    cy += line_h;
                }
                for (const auto& sline : mode_panel.scoreboard_lines) {
                    draw_string(mx + pad + 3.0f, cy, px, sline, 0.86f, 0.93f, 1.0f, 0.96f);
                    cy += line_h;
                }
            }

            // Urgent Top-Center Action Banner (e.g. Seeker freeze, IT alert, Round Winner)
            if (!mode_panel.center_alert.empty()) {
                const float apx = std::min(5.0f, px * 1.25f);
                const float acw = 6.0f * apx;
                const float alh = 10.0f * apx;
                const float apad = 5.0f * apx / 2.0f;
                const float aw = static_cast<float>(mode_panel.center_alert.size()) * acw + apad * 2.0f;
                const float ah = alh + apad * 2.0f;
                const float ax = std::max(14.0f, (static_cast<float>(vp[2]) - aw) * 0.5f);
                const float ay = std::max(my + mh + 12.0f, static_cast<float>(vp[3]) * 0.11f);
                draw_rect(ax, ay, aw, ah, 0.06f, 0.07f, 0.13f, 0.88f);
                draw_rect(ax, ay, aw, 2.5f * apx / 2.0f, ar, ag, ab, 0.98f);
                draw_string(ax + apad, ay + apad + 2.0f, apx, mode_panel.center_alert, ar, ag, ab, 1.0f);
            }

            // Bottom-Right Psychic Teammate Radar & Ping Compass (rotates with local yaw; up = forward)
            if (mode_panel.show_radar && !mode_panel.radar_blips.empty()) {
                const float r_size = std::max(108.0f, std::min(196.0f, static_cast<float>(vp[3]) * 0.15f));
                const float r_pad = pad;
                const float footer_h = line_h + 4.0f;
                const float rx0 = static_cast<float>(vp[2]) - r_size - 16.0f;
                const float ry0 = static_cast<float>(vp[3]) - r_size - footer_h - 16.0f;
                const float rcx = rx0 + r_size * 0.5f;
                const float rcy = ry0 + r_size * 0.5f;
                const float rad = r_size * 0.44f;

                // Dark psychic radar box + border + inner crosshairs
                draw_rect(rx0, ry0, r_size, r_size + footer_h, 0.04f, 0.06f, 0.11f, 0.80f);
                draw_rect(rx0, ry0, r_size, 2.5f, ar, ag, ab, 0.92f);
                draw_rect(rx0 + 4.0f, rcy - 0.75f, r_size - 8.0f, 1.5f, 0.35f, 0.50f, 0.62f, 0.35f);
                draw_rect(rcx - 0.75f, ry0 + 4.0f, 1.5f, r_size - 8.0f, 0.35f, 0.50f, 0.62f, 0.35f);

                // Local player center marker (upward pointer)
                const float lp = std::max(3.0f, px * 1.6f);
                draw_rect(rcx - lp * 0.5f, rcy - lp * 0.5f, lp, lp, 0.65f, 1.0f, 0.30f, 1.0f);
                draw_rect(rcx - lp * 0.25f, rcy - lp * 1.15f, lp * 0.5f, lp * 0.65f, 0.95f, 1.0f, 0.75f, 0.95f);

                // Teammate & Ping blips
                for (const auto& blip : mode_panel.radar_blips) {
                    const float bx = rcx + blip.rel_x * rad;
                    const float by = rcy - blip.rel_y * rad; // positive rel_y = forward = UP on screen
                    const float bs = blip.is_ping ? (lp * 1.45f) : (blip.is_seeker ? (lp * 1.35f) : (lp * 1.15f));
                    if (blip.is_ping || blip.is_seeker) {
                        draw_rect(bx - bs * 0.85f, by - bs * 0.85f, bs * 1.7f, bs * 1.7f, blip.r, blip.g, blip.b, 0.35f);
                    }
                    draw_rect(bx - bs * 0.5f, by - bs * 0.5f, bs, bs, blip.r, blip.g, blip.b, 1.0f);
                }

                // Footer showing nearest teammate distance or active ping
                const std::string& foot = mode_panel.radar_footer.empty() ? "RADAR" : mode_panel.radar_footer;
                const float fpx = std::max(1.5f, px * 0.85f);
                draw_string(rx0 + r_pad * 0.6f, ry0 + r_size + 2.0f, fpx, foot, ar, ag, ab, 0.98f);
            }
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
                "[psycoopdx] GlHudOverlay active (viewport=" + std::to_string(vp[2]) + "x" +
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
    static T load_gl_sym(void* handle, const char* name) {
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
#ifdef __APPLE__
            handle = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_NOLOAD);
            if (!handle) {
                handle = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY);
            }
#else
            handle = dlopen("libGL.so.1", RTLD_LAZY | RTLD_NOLOAD);
#endif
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
            case '*': set(0x00, 0x15, 0x0E, 0x1F, 0x0E, 0x15, 0x00); break;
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

    std::mutex mutex_;
    std::string status_line_;
    std::deque<HudMessage> messages_;
    std::vector<std::string> roster_lines_;
    bool show_roster_ = false;
    ModeHudPanel mode_panel_;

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
