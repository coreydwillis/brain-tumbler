/* Checks that psysymbols.h finds names that the program doesn't export, as the game's may be. */
#define _GNU_SOURCE
#include <stdio.h>

#include "../../native/shared/psysymbols.h"

__attribute__((visibility("hidden"), noinline)) int hidden_function(void) { return 42; }
__attribute__((visibility("hidden"))) int hidden_variable = 7;

int main(void) {
    if (dlsym(RTLD_DEFAULT, "hidden_function")) return puts("FAILED: the test symbol is exported"), 1;
    if (psy_find_symbol("hidden_function") != (void *)hidden_function) return puts("FAILED: function"), 1;
    if (psy_find_symbol("hidden_variable") != (void *)&hidden_variable) return puts("FAILED: variable"), 1;
    if (psy_find_symbol("no_such_symbol_here")) return puts("FAILED: found a missing symbol"), 1;
    puts("Symbol lookup passed");
    return hidden_function() == 42 ? 0 : 1;
}
