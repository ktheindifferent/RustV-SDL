/* RustV-SDL ABI of RustV_systime.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"

RV_CHECK_RECORD(SDL_DateTime, 36, 4);
RV_CHECK_OFFSET(SDL_DateTime, utc_offset, 32);
RV_CHECK_CALL(SDL_GetCurrentTime, bool, (SDL_Time *));
