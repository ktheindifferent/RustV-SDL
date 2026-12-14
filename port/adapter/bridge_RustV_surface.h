/* RustV-SDL ABI of RustV_surface.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"
#include "video/SDL_surface_c.h"

RV_CHECK_RECORD(SDL_Surface, 296, 8);
RV_CHECK_OFFSET(SDL_Surface, map, 120);
RV_CHECK_CALL(SDL_DuplicateSurface, SDL_Surface *, (SDL_Surface *));
