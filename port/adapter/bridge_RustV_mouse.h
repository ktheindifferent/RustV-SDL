/* RustV-SDL ABI of RustV_mouse.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"

RV_CHECK_RECORD(SDL_MouseMotionEvent, 48, 8);
RV_CHECK_OFFSET(SDL_MouseMotionEvent, xrel, 36);
RV_CHECK_CALL(SDL_GetMouseFocus, SDL_Window *, (void));
