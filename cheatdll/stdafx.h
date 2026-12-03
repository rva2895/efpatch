#pragma once

#include "targetver.h"

//#define EFPATCH_MEMORY_DEBUG
//#define EFPATCH_USE_ATEXIT
#define EFPATCH_ENABLE_DEBUG_COMMANDS
//#define EFPATCH_ENABLE_VERBOSE_STATS
//#define EFPATCH_ENABLE_TIMING
#define EFPATCH_ENABLE_DETERMINISTIC_RANDOM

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
#include "x87_nan.h"
#ifdef TARGET_VOOBLY
#include "iuserpatch.h"
#endif
#include "log.h"
#include "registry.h"
#include "utf8.h"

// THE CONVERSION GUARDS (DECOMP_CPP_MIGRATION.md sec 3b as amended,
// owner-approved 2026-12-04): idb_types.h wraps each converted struct's
// definition in #ifdef X_CONVERTED (the twin X) - the guard macros below
// select the TWIN branch for the 15.7 type-identity asserts; everything else
// (the idb_functions.h constants, the Vtbl params, the unconverted siblings'
// pointer fields) resolves to the CLASS - zero boundary casts. The forward
// declarations make the class names legal before their headers parse.
// The by-value member ei (LOS_ExploreInfo, 36 B @+0x90) still requires the
// idb definitions FIRST (the class headers follow idb_types.h).
// REGEN RITUAL: the guards are project text inside a regenerated file -
// re-apply via src/tools/inject_conversion_guards.ps1 after every IDB
// regen; a regen without guards = C2011 duplicate definition = the compile
// gate hard-stops (loud, never silent). BY-VALUE-EMBED GATE: before adding
// a tier below, grep idb_types.h for the class embedded by value in another
// struct (none of the current eight; the class's deleted copies / user
// ctors would propagate to the embedder).
class RGE_Static_Object;
class TRIBE_Tree_Object;
class RGE_Animated_Object;
class RGE_Doppleganger_Object;
class RGE_Moving_Object;
class RGE_Action_Object;
class RGE_Combat_Object;
class RGE_Missile_Object;
class TRIBE_Combat_Object;
class TRIBE_Building_Object;
#define RGE_Static_Object_CONVERTED
#define TRIBE_Tree_Object_CONVERTED
#define RGE_Animated_Object_CONVERTED
#define RGE_Doppleganger_Object_CONVERTED
#define RGE_Moving_Object_CONVERTED
#define RGE_Action_Object_CONVERTED
#define RGE_Combat_Object_CONVERTED
#define RGE_Missile_Object_CONVERTED
#define TRIBE_Combat_Object_CONVERTED
#define TRIBE_Building_Object_CONVERTED
#include "src\idb\idb_types.h"
#include "src\engine\object\RGE_Static_Object.h"
#include "src\engine\object\RGE_Animated_Object.h"
#include "src\engine\object\RGE_Doppleganger_Object.h"
#include "src\engine\object\RGE_Moving_Object.h"
#include "src\engine\object\RGE_Action_Object.h"
#include "src\engine\object\RGE_Combat_Object.h"
#include "src\engine\object\RGE_Missile_Object.h"
#include "src\engine\object\TRIBE_Tree_Object.h"
#include "src\engine\object\TRIBE_Combat_Object.h"
#include "src\engine\object\TRIBE_Building_Object.h"
#include "src\idb\idb_functions.h"

#include "structs.h"
#include "common.h"

#define ZLIB_WINAPI

#define EFPATCH_VERSION "EFPATCH for EF v1.5.6-rc10 (1.5.5.10) " __DATE__ " " __TIME__
