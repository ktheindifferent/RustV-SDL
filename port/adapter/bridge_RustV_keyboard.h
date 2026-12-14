/* RustV-SDL ABI of RustV_keyboard.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"

RV_CHECK_RECORD(SDL_KeyboardEvent, 40, 8);
RV_CHECK_OFFSET(SDL_KeyboardEvent, scancode, 24);
RV_CHECK_CALL(SDL_GetKeyboardFocus, SDL_Window *, (void));
