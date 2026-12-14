/* RustV-SDL ABI of RustV_timer.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"

RV_CHECK_RECORD(SDL_AtomicInt, 4, 4);
RV_CHECK_OFFSET(SDL_AtomicInt, value, 0);
RV_CHECK_CALL(SDL_GetTicks, Uint64, (void));
