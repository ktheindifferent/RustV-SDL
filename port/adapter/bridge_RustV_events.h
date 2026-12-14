/* RustV-SDL ABI of RustV_events.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"

RV_CHECK_RECORD(SDL_Event, 128, 8);
RV_CHECK_OFFSET(SDL_Event, padding, 0);
RV_CHECK_CALL(SDL_HasEvent, bool, (Uint32));
