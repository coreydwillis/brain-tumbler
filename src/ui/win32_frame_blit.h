#pragma once

// Draws a GDI picture into the game's own frame with Direct3D 9. In exclusive fullscreen nothing can be
// put over the game's window, and switching it to a borderless one made the picture stutter (#494).

#ifdef _WIN32

#include <d3d9.h>
#include <windows.h>

#include <algorithm>
#include <cstdint>

namespace psycoop {

class Win32FrameBlit {
public:
    // The size to draw at for a picture of this size: no more than 1080 lines, so redrawing stays cheap
    static SIZE canvas_size(int screen_w, int screen_h) {
        if (screen_h <= 1080 || screen_h <= 0) return SIZE{screen_w, screen_h};
        return SIZE{static_cast<LONG>(static_cast<long long>(screen_w) * 1080 / screen_h), 1080};
    }

    // A memory DC of w by h to draw into before calling upload(). Null if it can't be made.
    HDC canvas(int w, int h) {
        if (dc_ && w == w_ && h == h_) return dc_;
        release_canvas();
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h; // top row first
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        dc_ = CreateCompatibleDC(nullptr);
        if (!dc_) return nullptr;
        bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits_), nullptr, 0);
        if (!bitmap_) {
            release_canvas();
            return nullptr;
        }
        previous_ = SelectObject(dc_, bitmap_);
        w_ = w;
        h_ = h;
        return dc_;
    }

    // Copies the canvas to the texture. Pixels of the key color are left clear, the rest get this alpha.
    bool upload(IDirect3DDevice9* device, COLORREF key, std::uint8_t alpha) {
        used_ = RECT{0, 0, 0, 0};
        if (!bits_ || !ensure_texture(device)) return false;
        GdiFlush();
        const std::uint32_t clear = (static_cast<std::uint32_t>(GetRValue(key)) << 16) |
                                    (static_cast<std::uint32_t>(GetGValue(key)) << 8) | GetBValue(key);
        D3DLOCKED_RECT locked{};
        if (FAILED(texture_->LockRect(0, &locked, nullptr, 0))) return false;
        int left = w_, top = h_, right = 0, bottom = 0;
        for (int y = 0; y < h_; ++y) {
            const std::uint32_t* from = bits_ + static_cast<std::size_t>(y) * w_;
            auto* to = reinterpret_cast<std::uint32_t*>(static_cast<std::uint8_t*>(locked.pBits) + y * locked.Pitch);
            for (int x = 0; x < w_; ++x) {
                const std::uint32_t rgb = from[x] & 0x00FFFFFFu;
                if (rgb == clear) {
                    to[x] = 0;
                    continue;
                }
                to[x] = rgb | (static_cast<std::uint32_t>(alpha) << 24);
                left = std::min(left, x);
                right = std::max(right, x + 1);
                top = std::min(top, y);
                bottom = y + 1;
            }
        }
        if (FAILED(texture_->UnlockRect(0))) return false;
        if (right > left) used_ = RECT{left, top, right, bottom};
        return true;
    }

    // Draws the last upload over the whole back buffer. Leaves the device as it was.
    void draw(IDirect3DDevice9* device) {
        if (device != device_ || !texture_ || used_.right <= used_.left) return;
        IDirect3DSurface9* back = nullptr;
        if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return;
        D3DSURFACE_DESC desc{};
        IDirect3DStateBlock9* state = nullptr;
        if (SUCCEEDED(back->GetDesc(&desc)) && SUCCEEDED(device->CreateStateBlock(D3DSBT_ALL, &state)) && state) {
            IDirect3DSurface9* target = nullptr;
            IDirect3DSurface9* depth = nullptr;
            device->GetRenderTarget(0, &target);
            device->GetDepthStencilSurface(&depth);
            device->SetRenderTarget(0, back);
            device->SetDepthStencilSurface(nullptr);
            if (SUCCEEDED(device->BeginScene())) {
                draw_quad(device, static_cast<float>(desc.Width), static_cast<float>(desc.Height));
                device->EndScene();
            }
            if (target) {
                device->SetRenderTarget(0, target);
                target->Release();
            }
            device->SetDepthStencilSurface(depth);
            if (depth) depth->Release();
            state->Apply(); // after the targets, which reset the viewport
            state->Release();
        }
        back->Release();
    }

    // Nothing is released at exit: the device may be gone by then
    ~Win32FrameBlit() { release_canvas(); }

private:
    bool ensure_texture(IDirect3DDevice9* device) {
        if (texture_ && device == device_ && texture_w_ == w_ && texture_h_ == h_) return true;
        if (texture_) texture_->Release();
        texture_ = nullptr;
        device_ = device;
        // Managed, so it lives through a device reset
        if (FAILED(device->CreateTexture(w_, h_, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture_, nullptr))) {
            texture_ = nullptr;
            return false;
        }
        texture_w_ = w_;
        texture_h_ = h_;
        return true;
    }

    void draw_quad(IDirect3DDevice9* device, float screen_w, float screen_h) {
        device->SetVertexShader(nullptr);
        device->SetPixelShader(nullptr);
        device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        const D3DVIEWPORT9 viewport{0, 0, static_cast<DWORD>(screen_w), static_cast<DWORD>(screen_h), 0.0f, 1.0f};
        device->SetViewport(&viewport);
        device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
        device->SetRenderState(D3DRS_LIGHTING, FALSE);
        device->SetRenderState(D3DRS_FOGENABLE, FALSE);
        device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        device->SetTexture(0, texture_);
        device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);

        const float sx = screen_w / static_cast<float>(w_), sy = screen_h / static_cast<float>(h_);
        const float u0 = static_cast<float>(used_.left) / w_, u1 = static_cast<float>(used_.right) / w_;
        const float v0 = static_cast<float>(used_.top) / h_, v1 = static_cast<float>(used_.bottom) / h_;
        const float x0 = used_.left * sx - 0.5f, x1 = used_.right * sx - 0.5f;
        const float y0 = used_.top * sy - 0.5f, y1 = used_.bottom * sy - 0.5f;
        struct Vertex {
            float x, y, z, rhw, u, v;
        };
        const Vertex quad[4] = {{x0, y0, 0, 1, u0, v0}, {x1, y0, 0, 1, u1, v0}, {x0, y1, 0, 1, u0, v1}, {x1, y1, 0, 1, u1, v1}};
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
    }

    void release_canvas() {
        if (dc_ && previous_) SelectObject(dc_, previous_);
        if (bitmap_) DeleteObject(bitmap_);
        if (dc_) DeleteDC(dc_);
        dc_ = nullptr;
        bitmap_ = nullptr;
        previous_ = nullptr;
        bits_ = nullptr;
        w_ = h_ = 0;
    }

    HDC dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ previous_ = nullptr;
    std::uint32_t* bits_ = nullptr;
    int w_ = 0, h_ = 0;
    IDirect3DDevice9* device_ = nullptr;
    IDirect3DTexture9* texture_ = nullptr;
    int texture_w_ = 0, texture_h_ = 0;
    RECT used_{0, 0, 0, 0};
};

} // namespace psycoop

#endif // _WIN32
