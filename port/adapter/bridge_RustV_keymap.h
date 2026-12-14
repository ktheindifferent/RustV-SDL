/* RustV-SDL ABI of RustV_keymap.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"
#include "events/SDL_keymap_c.h"

RV_CHECK_RECORD(SDL_Keymap, 32, 8);
RV_CHECK_OFFSET(SDL_Keymap, next_reserved_scancode, 16);
RV_CHECK_CALL(SDL_GetKeyName, const char *, (SDL_Keycode));
