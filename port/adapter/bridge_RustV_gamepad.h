/* RustV-SDL ABI of RustV_gamepad.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"

RV_CHECK_RECORD(SDL_GamepadButtonEvent, 24, 8);
RV_CHECK_OFFSET(SDL_GamepadButtonEvent, down, 21);
RV_CHECK_CALL(SDL_HasGamepad, bool, (void));
