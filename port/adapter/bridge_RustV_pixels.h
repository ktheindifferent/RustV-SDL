/* RustV-SDL ABI of RustV_pixels.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"

RV_CHECK_RECORD(SDL_PixelFormatDetails, 32, 4);
RV_CHECK_OFFSET(SDL_PixelFormatDetails, Rmask, 8);
RV_CHECK_CALL(SDL_GetPixelFormatName, const char *, (SDL_PixelFormat));
