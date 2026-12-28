#pragma once

// Lets the emote wheel and the panels see the game's DirectInput mouse and keyboard, and its XInput
// controllers, before the game does. Psychonauts reads the mouse with GetDeviceData, the keyboard
// with GetDeviceState and controllers with XInputGetState.
// All devices can share one vtable, so each call is matched to its device by pointer.

#include "ui/overlay_mouse.h"
#include "ui/pad_input.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>

namespace psycoop::win32_input {

// IDirectInput8 and IDirectInputDevice8 vtable slots
constexpr std::size_t kCreateDevice = 3;
constexpr std::size_t kGetDeviceState = 9;
constexpr std::size_t kGetDeviceData = 10;
constexpr DWORD kPeek = 1; // DIGDD_PEEK

using CreateDeviceFn = HRESULT(WINAPI*)(void*, REFGUID, void**, void*);
using GetDeviceStateFn = HRESULT(WINAPI*)(void*, DWORD, void*);
using GetDeviceDataFn = HRESULT(WINAPI*)(void*, DWORD, void*, DWORD*, DWORD);

inline void* real_create_device = nullptr;
inline void* real_get_device_state = nullptr;
inline void* real_get_device_data = nullptr;
inline std::atomic<void*> mouse_device{nullptr};
inline std::atomic<void*> keyboard_device{nullptr};

inline void patch(void*& real, void* object, std::size_t index, void* hook) {
    void** address = &(*static_cast<void***>(object))[index];
    if (*address == hook) return;
    DWORD protection = 0;
    if (!VirtualProtect(address, sizeof(void*), PAGE_READWRITE, &protection)) return;
    real = *address;
    *address = hook;
    VirtualProtect(address, sizeof(void*), protection, &protection);
}

inline HRESULT WINAPI hooked_get_device_state(void* device, DWORD size, void* data) {
    const auto real = reinterpret_cast<GetDeviceStateFn>(real_get_device_state);
    const HRESULT result = real(device, size, data);
    if (device == keyboard_device.load() && size == 256 && data && SUCCEEDED(result)) {
        static KeyboardStateFilter filter;
        filter.apply(overlay_mouse().capturing(), static_cast<std::uint8_t*>(data));
    }
    return result;
}

inline HRESULT WINAPI hooked_get_device_data(void* device, DWORD size, void* events, DWORD* count, DWORD flags) {
    const auto real = reinterpret_cast<GetDeviceDataFn>(real_get_device_data);
    const HRESULT result = real(device, size, events, count, flags);
    if (device == mouse_device.load() && events && count && size >= 8 && SUCCEEDED(result) && !(flags & kPeek)) {
        *count = filter_dinput_mouse_events(overlay_mouse(), static_cast<std::uint8_t*>(events), size, *count);
    }
    return result;
}

inline HRESULT WINAPI hooked_create_device(void* input, REFGUID guid, void** device, void* outer) {
    // GUID_SysMouse and GUID_SysKeyboard
    static constexpr GUID kMouse{0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0, 0}};
    static constexpr GUID kKeyboard{0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0, 0}};
    const HRESULT result = reinterpret_cast<CreateDeviceFn>(real_create_device)(input, guid, device, outer);
    if (FAILED(result) || !device || !*device) return result;
    if (std::memcmp(&guid, &kMouse, sizeof(GUID)) == 0) {
        mouse_device = *device;
        patch(real_get_device_data, *device, kGetDeviceData, reinterpret_cast<void*>(&hooked_get_device_data));
    } else if (std::memcmp(&guid, &kKeyboard, sizeof(GUID)) == 0) {
        keyboard_device = *device;
        patch(real_get_device_state, *device, kGetDeviceState, reinterpret_cast<void*>(&hooked_get_device_state));
    }
    return result;
}

// The game imports XInputGetState by number, so it isn't found by name in the import table.
constexpr WORD kXInputGetStateOrdinal = 2;
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, void*);
inline void* real_xinput_get_state = nullptr;

inline DWORD WINAPI hooked_xinput_get_state(DWORD user, void* state) {
    static XInputFilter filters[PadInput::kPads];
    const auto real = reinterpret_cast<XInputGetStateFn>(real_xinput_get_state);
    const DWORD result = real ? real(user, state) : ERROR_DEVICE_NOT_CONNECTED;
    if (user >= PadInput::kPads) return result;
    if (result != ERROR_SUCCESS || !state) {
        pad_input().set(user, 0);
        pad_input().set_look(user, 0, 0, false);
        filters[user] = {}; // a controller plugged in again starts fresh
        return result;
    }
    auto* bytes = static_cast<std::uint8_t*>(state);
    std::uint32_t packet = 0;
    XInputFilter::Gamepad pad{};
    static_assert(sizeof(pad) == 12);
    std::memcpy(&packet, bytes, sizeof(packet));
    std::memcpy(&pad, bytes + sizeof(packet), sizeof(pad));
    pad_input().set(user, XInputFilter::read(pad));
    XInputFilter::read_look(pad_input(), user, pad);
    filters[user].apply(overlay_mouse().capturing(), packet, pad, overlay_mouse().looking());
    std::memcpy(bytes, &packet, sizeof(packet));
    std::memcpy(bytes + sizeof(packet), &pad, sizeof(pad));
    return result;
}

inline void hook_direct_input(void* input) {
    patch(real_create_device, input, kCreateDevice, reinterpret_cast<void*>(&hooked_create_device));
}

} // namespace psycoop::win32_input
