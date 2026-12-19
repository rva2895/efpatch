#pragma once

#include "targetver.h"

//#define EFPATCH_MEMORY_DEBUG
//#define EFPATCH_USE_ATEXIT
#define EFPATCH_ENABLE_DEBUG_COMMANDS
//#define EFPATCH_ENABLE_VERBOSE_STATS
//#define EFPATCH_ENABLE_TIMING
//#define EFPATCH_ENABLE_DETERMINISTIC_RANDOM

// [RENDER-TIMING] the frame/stage measurement layer (rendertiming module:
// QPC buckets, per-second report, the deadlock-hunt trace). Comment out for
// production builds - the async present feature (presentasync.cpp) and the
// MT enhancements (P1/compose/clipmask/bandpool) stay.
#define EFPATCH_RENDER_TIMING

// [RENDER-VERIFY] the A/B frame verification layer - the ground-truth gates
// that diff our reimplementations against the engine: slpblit's BLIT_MODE_AB
// (asm-vs-ctx) and BLIT_MODE_REFAB (ref-vs-opt) harnesses + [P1-VERIFY]
// per-draw band-replay check, the spritereplay frame A/B diff + [GDI-VERIFY]
// / [SPEC-VERIFY], [COMPOSE-VERIFY] and [CM-VERIFY], plus the chat/env
// switches that arm them (ab/refab/verify/gdiv/sver). Comment out for
// production builds - the features (MT replay, compose, clipmask, async
// present) and the measurement layer stay. The ctx blitter's REF
// implementation stays in BOTH configurations: it is a selectable impl
// (EFPATCH_SLPBLIT_IMPL=ref), not only a verification reference.
#define EFPATCH_RENDER_VERIFY

#if defined(_DEBUG) && defined(EFPATCH_MEMORY_DEBUG)
#define _CRTDBG_MAP_ALLOC
#endif
#include <stdlib.h>
#if defined(_DEBUG) && defined(EFPATCH_MEMORY_DEBUG)
#include <crtdbg.h>
#endif

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <MMSystem.h>

#include <stdint.h>
#include <vector>
#include <string>
#include <array>
#include <map>

#include <stdio.h>

#include "consts.h"
#ifdef TARGET_VOOBLY
#include "iuserpatch.h"
#endif
#include "log.h"
#include "modulelog.h"
#include "registry.h"
#include "utf8.h"

#include "src\idb\idb_types.h"
#include "src\idb\idb_functions.h"

#include "structs.h"
#include "common.h"

#define ZLIB_WINAPI

#define EFPATCH_VERSION "EFPATCH for EF v1.5.6-rc10 (1.5.5.10) " __DATE__ " " __TIME__
