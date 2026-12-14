/* RustV-SDL ABI of RustV_rotate.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"
#include "video/SDL_rotate.h"

RV_CHECK_RECORD(SDL_FPoint, 8, 4);
RV_CHECK_OFFSET(SDL_FPoint, y, 4);
RV_CHECK_CALL(SDLgfx_rotozoomSurfaceSizeTrig, void, (int, int, double, const SDL_FPoint *, SDL_Rect *, double *, double *));
