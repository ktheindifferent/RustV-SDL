/* RustV-SDL ABI of RustV_windowevents.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"
#include "events/SDL_windowevents_c.h"

RV_CHECK_RECORD(SDL_WindowEvent, 32, 8);
RV_CHECK_OFFSET(SDL_WindowEvent, data2, 24);
RV_CHECK_CALL(SDL_InitWindowEventWatch, void, (void));
