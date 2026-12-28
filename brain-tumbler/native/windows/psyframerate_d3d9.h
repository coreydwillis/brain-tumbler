/* Draws psyframerate.h's number over the game's picture with Direct3D 9.
 *
 * Everything the game had set is put back. Nothing is kept between frames, so the game can still reset its
 * device when the window changes. */
#ifndef PSYFRAMERATE_D3D9_H
#define PSYFRAMERATE_D3D9_H

#include <d3d9.h>
#include "../shared/psyframerate.h"

/* set_state is the device's own SetRenderState, so our hook on it doesn't take these for the game's */
typedef HRESULT (STDMETHODCALLTYPE *PsyFpsSetState)(IDirect3DDevice9 *, D3DRENDERSTATETYPE, DWORD);

static void psyfps_d3d9_draw(IDirect3DDevice9 *dev, PsyFpsSetState set_state, int fps) {
    struct Corner { float x, y, z, rhw; D3DCOLOR color; };
    static PsyRect rects[PSYFPS_MAX_RECTS];
    static Corner corners[PSYFPS_MAX_RECTS * 6];
    static const struct { D3DRENDERSTATETYPE state; DWORD value; } states[] = {
        {D3DRS_ZENABLE, D3DZB_FALSE}, {D3DRS_ZWRITEENABLE, FALSE}, {D3DRS_ALPHATESTENABLE, FALSE},
        {D3DRS_ALPHABLENDENABLE, TRUE}, {D3DRS_BLENDOP, D3DBLENDOP_ADD}, {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA},
        {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA}, {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
        {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_SHADEMODE, D3DSHADE_FLAT},
        {D3DRS_FOGENABLE, FALSE}, {D3DRS_LIGHTING, FALSE}, {D3DRS_STENCILENABLE, FALSE},
        {D3DRS_SCISSORTESTENABLE, FALSE}, {D3DRS_CLIPPLANEENABLE, 0}, {D3DRS_SRGBWRITEENABLE, FALSE},
        {D3DRS_COLORWRITEENABLE, 0xF}, {D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF},
    };
    IDirect3DSurface9 *picture = nullptr, *target = nullptr, *depth = nullptr;
    IDirect3DStateBlock9 *before = nullptr;
    D3DSURFACE_DESC size = {};

    if (fps <= 0 || !set_state) return;
    if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &picture)) && SUCCEEDED(picture->GetDesc(&size)) &&
        SUCCEEDED(dev->GetRenderTarget(0, &target)) && SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL, &before)) &&
        SUCCEEDED(dev->BeginScene())) {
        const int count = psyfps_rects(rects, fps, (int)size.Width, (int)size.Height);
        int used = 0;
        for (int i = 0; i < count; i++) {
            const D3DCOLOR color = i == 0 ? D3DCOLOR_ARGB(184, 10, 13, 28) : D3DCOLOR_ARGB(255, 255, 255, 255);
            /* Direct3D 9 has the middle of a pixel at a whole number, not its edge */
            const float l = rects[i].left - 0.5f, t = rects[i].top - 0.5f;
            const float r = rects[i].right - 0.5f, b = rects[i].bottom - 0.5f;
            const Corner quad[6] = {{l, t, 0, 1, color}, {r, t, 0, 1, color}, {r, b, 0, 1, color},
                                    {l, t, 0, 1, color}, {r, b, 0, 1, color}, {l, b, 0, 1, color}};
            for (const Corner &corner : quad) corners[used++] = corner;
        }
        dev->GetDepthStencilSurface(&depth); /* there may be none */
        dev->SetRenderTarget(0, picture);    /* the viewport becomes the whole picture too */
        dev->SetDepthStencilSurface(nullptr);
        for (const auto &wanted : states) set_state(dev, wanted.state, wanted.value);
        dev->SetVertexShader(nullptr);
        dev->SetPixelShader(nullptr);
        dev->SetTexture(0, nullptr);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        if (used) dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)used / 3, corners, sizeof(Corner));
        dev->EndScene();
        dev->SetRenderTarget(0, target);
        dev->SetDepthStencilSurface(depth);
        before->Apply();
    }
    if (before) before->Release();
    if (depth) depth->Release();
    if (target) target->Release();
    if (picture) picture->Release();
}

#endif
