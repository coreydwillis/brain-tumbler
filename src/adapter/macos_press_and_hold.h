#pragma once

#ifdef __APPLE__
#include <objc/message.h>
#include <objc/runtime.h>

// Keep held gameplay keys from opening the macOS press-and-hold accent menu (#545).
// registerDefaults: lives only in memory for this process and never writes global prefs.
static inline void disable_macos_press_and_hold_for_process() {
    Class ud_cls = objc_getClass("NSUserDefaults");
    Class num_cls = objc_getClass("NSNumber");
    Class str_cls = objc_getClass("NSString");
    Class dict_cls = objc_getClass("NSDictionary");
    if (!ud_cls || !num_cls || !str_cls || !dict_cls) {
        return;
    }
    id ud = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend)(
        reinterpret_cast<id>(ud_cls), sel_registerName("standardUserDefaults"));
    id key = reinterpret_cast<id (*)(id, SEL, const char*)>(objc_msgSend)(
        reinterpret_cast<id>(str_cls), sel_registerName("stringWithUTF8String:"), "ApplePressAndHoldEnabled");
    id val = reinterpret_cast<id (*)(id, SEL, signed char)>(objc_msgSend)(
        reinterpret_cast<id>(num_cls), sel_registerName("numberWithBool:"), 0);
    if (!ud || !key || !val) {
        return;
    }
    id defaults = reinterpret_cast<id (*)(id, SEL, id, id)>(objc_msgSend)(
        reinterpret_cast<id>(dict_cls), sel_registerName("dictionaryWithObject:forKey:"), val, key);
    if (!defaults) {
        return;
    }
    reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend)(
        ud, sel_registerName("registerDefaults:"), defaults);
}
#endif
