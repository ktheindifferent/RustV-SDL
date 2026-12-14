/* RustV-SDL ABI of RustV_audioqueue.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"
#include "audio/SDL_audioqueue.h"

RV_CHECK_RECORD(SDL_AudioSpec, 12, 4);
RV_CHECK_OFFSET(SDL_AudioSpec, channels, 4);
RV_CHECK_CALL(SDL_FlushAudioQueue, void, (SDL_AudioQueue *));
