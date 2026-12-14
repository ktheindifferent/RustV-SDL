/* RustV-SDL ABI of RustV_touch.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"

RV_CHECK_RECORD(SDL_TouchFingerEvent, 56, 8);
RV_CHECK_OFFSET(SDL_TouchFingerEvent, fingerID, 24);
RV_CHECK_CALL(SDL_GetTouchDeviceType, SDL_TouchDeviceType, (SDL_TouchID));
