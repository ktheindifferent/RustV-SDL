/* RustV-SDL ABI of RustV_pen.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"
#include "events/SDL_pen_c.h"

RV_CHECK_RECORD(SDL_PenMotionEvent, 40, 8);
RV_CHECK_OFFSET(SDL_PenMotionEvent, pen_state, 24);
RV_CHECK_CALL(SDL_InitPen, bool, (void));
