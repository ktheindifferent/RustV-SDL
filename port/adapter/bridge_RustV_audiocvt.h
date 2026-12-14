/* RustV-SDL ABI of RustV_audiocvt.rv. SPDX-License-Identifier: Zlib */
#include "rv_contract.h"
#include "audio/SDL_sysaudio.h"

RV_CHECK_RECORD(SDL_AudioStream, 232, 8);
RV_CHECK_OFFSET(SDL_AudioStream, queue, 96);
RV_CHECK_CALL(SDL_FlushAudioStream, bool, (SDL_AudioStream *));
