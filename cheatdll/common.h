#pragma once
#include "stdafx.h"

#define VOOBLY_NAME_SUFFIX L""
#define VOOBLY_DATA_MOD_NAME L"Expanding Fronts Data" VOOBLY_NAME_SUFFIX
#define VOOBLY_ASSETS_MOD_NAME L"EF Assets" VOOBLY_NAME_SUFFIX
#define VOOBLY_EXT_ASSETS_MOD_NAME L"EF Extra Assets" VOOBLY_NAME_SUFFIX
#define VOOBLY_LOCAL_MOD_PATH L"Voobly Mods\\SWBGCC\\Local Mods\\"
#define VOOBLY_ASSETS_ARCHIVE_NAME L"ef_assets.zip.001"
#define VOOBLY_EXT_ASSETS_ARCHIVE_NAME L"ef_assets.zip.002"
#ifdef VOOBLY_EF
#define VOOBLY_EXE_MOD_NAME L"EF EXE Patch" VOOBLY_NAME_SUFFIX
#else
#define VOOBLY_EXE_MOD_NAME L"EXE Patch" VOOBLY_NAME_SUFFIX
#endif

#ifdef VOOBLY_EF
#define DATA_FOLDER_PREFIX_FROM_ROOT L"Voobly Mods\\SWBGCC\\Data Mods\\" VOOBLY_DATA_MOD_NAME L"\\Data\\" 
#define DATA_FOLDER_PREFIX_FROM_DATA L"..\\Voobly Mods\\SWBGCC\\Data Mods\\" VOOBLY_DATA_MOD_NAME L"\\Data\\"
#else
#define DATA_FOLDER_PREFIX_FROM_ROOT L"data\\"
#define DATA_FOLDER_PREFIX_FROM_DATA L""
#endif

#ifdef TARGET_VOOBLY
#define DLL_NAME L"userpatch.dll"
#else
#define DLL_NAME L"efpatch.dll"
#endif

#define noop ((void)0)

#define MAX_LOADSTRING 0x1000
#define POINT_AT_TEXT_BUFFER_SIZE 0x1000

#ifdef EFPATCH_USE_ATEXIT
#define efpatch_atexit(p) atexit(p)
#else
#define efpatch_atexit(p) noop
#endif

#define WM_APP_STATUS_DRS           (WM_APP + 1)
#define WM_APP_STATUS_SLP           (WM_APP + 2)
#define WM_APP_STATUS_PROGRESS      (WM_APP + 3)
#define WM_APP_STATUS_CURRENT_FILE  (WM_APP + 4)
#define WM_APP_UPDATE_SETTINGS      (WM_APP + 5)
#define WM_APP_ITEMCACHE_FILE       (WM_APP + 6)
#define WM_APP_ITEMCACHE_STOP       (WM_APP + 7)
#define WM_APP_ITEMCACHE_UPDATE_BK  (WM_APP + 8)

void __cdecl writeByte(DWORD addr, BYTE val);
void __cdecl writeWord(DWORD addr, WORD val);
void __cdecl writeDword(DWORD addr, DWORD val);
void __cdecl writeNops(DWORD addr, size_t len);
void __cdecl writeByteF(DWORD addr, BYTE val);
void __cdecl writeDwordF(DWORD addr, DWORD val);
void __cdecl setHook(void* addr, void* newAddr);
void __cdecl setHookCall(void* addr, void* newAddr);
void __cdecl writeData(DWORD addr, const void* data, size_t len);
//void __cdecl setHookRestorable (void* addr, void* newAddr, void* oldData);
//void __cdecl restoreHook (void* addr, void* oldData);

size_t strlcpy(char* dst, const char* src, size_t siz);
char* make_str_copy(const char* src);

void trySetProcessDPIAware();
HMODULE __stdcall efpatch_LoadStringTable(LPCSTR lpLibFileName);
HMODULE __stdcall efpatch_LoadStringTable(LPCWSTR lpLibFileName);

unsigned int get_worldtime();

struct BYTE_ASSIGN
{
    DWORD  addr;
    BYTE val;
};

const char* __stdcall get_string(int id);
bool __stdcall file_exists(const char* filename);
bool __stdcall file_exists(const wchar_t* filename);
void __stdcall sendChat(const char* s, int p);
void __cdecl chat(const char* format, ...);

void __stdcall load_ids_from_txt(
    const wchar_t* prefix,
    const wchar_t* filename,
    __int16** list,
    int* n,
    bool* flag,
    void (__cdecl* install_func)(),
    const wchar_t* desc);

bool __stdcall is_id_in_list(__int16 id, __int16* list, int n);

void __stdcall findfirst_callback(
    const wchar_t* filename,
    void (__cdecl* callback)(const wchar_t* filename, void* param),
    void* param);

extern CONFIG_DATA cd;

extern RGE_Base_Game** const base_game;
extern TPanelSystem* const panel_system;
extern int* const world_update_counter;

extern TCommunications_Handler** const comm;
extern TChat** const tchat;

extern RGE_Obstruction_Manager** const OBSystem_Land;
extern RGE_Airspace_Manager** const OBSystem_Air;

extern ObsRecord** const obSystemCollisions;   // 0x006AD0C4 - dd 19h dup(?) = 25 ObsRecord* entries (the owner's .data listing correction 2026-11-19: "ObsRecord **obSystemCollisions")
extern int* const numberObSystemCollisions;
extern int* const numberObSystemIntersections;

extern int* const OBSystem_Ignore_Scratch_Tile2;   // 0x006AD134 - passableTile2's persistent ignore-id scratch
extern int* const OBSystem_Ignore_Scratch_Tile;    // 0x006AD0AC - passableTile's persistent ignore-id scratch
extern TMousePointer** const MouseSystem;          // 0x006ACCF0 - the game's mouse-pointer slot (RGE_Player_Object_List::Update's 90-object poll)
extern int* const VisibleUnitList_Size;            // 0x007A1C8C - the VUM per-player-list result counts (int[5])
extern VISIBLE_UNIT_REC** const VisibleUnitList;   // 0x007A1CA0 - the VUM per-player-list result buffers (VISIBLE_UNIT_REC*[5])
extern Visible_Unit_Manager** const VisibleUnitManager;   // 0x007A1CB8 - the singleton slot (the ctor stores, the dtor zeroes)
extern RGE_Static_Object*** const VIS_UNIT_objects; // 0x007A1CB4 - THE WORLD'S id->object registry: the SLOT holds the RGE_Static_Object** array base (the RGE_Game_World ctor 0x61AD15 binds it to world+0xAC); access = (*VIS_UNIT_objects)[id] - the asm's two-load form (slot load + 4-scaled index)
extern int** const NormalLOS;                      // 0x0069E41C - the LOS descriptor-slot array base (the {los,colLo,colHi} int triples)
extern int** const off_69E46C;                     // 0x0069E46C - the walk-end slot (INCLUSIVE - the asm's cmp/jle)
extern int* const ignoreList_3;                    // 0x006ACE98 - canQuickPath's persistent ignore-id scratch

extern PathingSystem* const pathSystem;

extern HINSTANCE* const hInstance_dll;

extern int* const VIEW_MAP_CheckVis;
extern int* const VIEW_TileFoggedMask;
extern int* const VIEW_TileVisibleMask;;
extern DClipInfo_List** SDI_List;

extern int** const unified_map_offsets;
extern int* const map_current_x;
extern int* const map_current_y;

extern int* const SDI_Draw_Level;
extern int* const SDI_Object_ID;
extern int* const SDI_Capture_Info;
extern int* const SDI_Draw_Line;

extern bool* const VIEW_Enable_Occlusion;
extern bool* const VIEW_Object_Occludes_Others;
extern int* const VIEW_Occlusion_Color;
extern int* const VIEW_map_scr_x_offset;
extern int* const VIEW_map_scr_y_offset;

extern int* const Global_Draw_Flags;

extern int* const UC_Target_Obj;
extern int* const UC_Save_Last_Obj;

extern void* (__cdecl* const malloc_internal)(size_t Size);
extern void* (__cdecl* const calloc_internal)(size_t number, size_t size);
extern void* (__cdecl* const operator_new_internal)(size_t size);
extern void (__cdecl* const operator_delete_internal)(void* ptr);
extern void (__cdecl* const free_internal)(void* memory);
extern int (__cdecl* const rand_internal)();
extern void (__cdecl* const srand_internal)(unsigned int seed);
extern int (__cdecl* const read_internal)(int handle, void* buffer, int size);
extern int (__cdecl* const write_internal)(int handle, void* buffer, int size);
extern int (__cdecl* const tell_internal)(int handle);
extern int (__cdecl* const lseek_internal)(int handle, int distance, int orig);
extern FILE* (__cdecl* const fopen_internal)(const char* Filename, const char* Mode);
extern __int32 (__cdecl* const ftell_internal)(FILE* File);
extern int (__cdecl* const fseek_internal)(FILE* File, __int32 Offset, int Origin);
extern size_t (__cdecl* const fread_internal)(void* DstBuf, size_t ElementSize, size_t Count, FILE* File);
extern size_t (__cdecl* const fwrite_internal)(const void* Str, size_t Size, size_t Count, FILE* File);
extern int (__cdecl* const fscanf_internal)(FILE* File, const char* Format, ...);
extern char* (__cdecl* const fgets_internal)(char* Buf, int MaxCount, FILE* File);
extern char* (__cdecl* const mbsupr_internal)(char* str);
extern int (__cdecl* const vsprintf_internal)(char* Dest, const char* Format, va_list Args);
extern int (__cdecl* const fprintf_internal)(FILE* File, const char* Format, ...);

// --- the owned pathing scratch globals -------------------------------------
// The reference set (verified closed, the .lst global-access scan):
// doIntelligentMovementUpdate, BMotion::updateMovement, addToIgnoreList,
// resetIgnoreList - all owned. The game's original .data slots
// (0x6ACEA4 / 0x6AD170 / 0x6AD578) have no other readers or writers.
extern int ignoreUnits[128];      // the game's 0x6ACEA4 ignore list (dd 80h dup) - the units-to-ignore ids we build and hand to findLowLevelPath/findObSystemCollisions
extern int collisionUnits[256];   // the game's 0x6AD170 collision-results array (bounded by &numberObSystemCollisions @0x6AD570) - the blocker ids the OBSystem arms collect
extern int ignoreListSize;        // the game's 0x6AD578 ignore-count mirror (written at every ignoreUnits append)

// --- the pathing config globals (the game's tuning block, read-only for us) -
extern int* const dword_689564;   // 0x689564 - the doIntelligentMovementUpdate/BMotion::updateMovement findLowLevelPath arm gate (== 1 enables)
extern int* const dword_689568;   // 0x689568 - the map-analysis smooth-path arm gate (== 1 enables)
extern int* const dword_68956C;   // 0x68956C - the findTilePath arm gate (== 1 enables)
extern float* const flt_68F494;   // 0x68F494 - the map-analysis arm's distance threshold
extern int* const walk_tile_particles_enabled;   // 0x68957C - gates the extra-terrain walk_tile_sprite_id particle spawning (RGE_Moving_Object::teleport's same-terrain grounded arm)

// --- the RGE_Static_Object::logDebug debug globals (the game's trace logger) -
extern int* const logDebugOn;     // 0x6A3618 - the master switch
extern int* const logDebugID;     // 0x68955C - the unit-id filter (-1 = all units)
extern FILE** const debugOut;     // 0x77FBA8 - the FILE* slot logDebug lazily opens c:\genunit.txt into

// --- the draw_frame selection/hp-bar color indices (the palette-index bytes) -
extern unsigned __int8* const byte_69B550;   // 0x69B550 - the selection frame box color (0xFF)
extern unsigned __int8* const color_red;     // 0x69B553 - the hp-bar trough fill (0x24 = 36)
extern unsigned __int8* const byte_69B554;   // 0x69B554 - the hp-bar level fill color (0xF1 = 241)
extern unsigned __int8* const color_gray;    // 0x69B551 - the unselected capture frame color (0x85 = 133)
extern unsigned __int8* const color_yellow;  // 0x69B555 - the sp-bar fill / the &4 selected frame color (0xF3 = 243)
extern unsigned __int8* const color_black;   // 0x7A1C60 - the capture-frame shadow color (the game sets it at init)
extern int* const dword_692450;              // 0x692450 - the capture assert id (the debug trap comparison)
extern unsigned __int8* const combat_comparison;   // 0x6A35FC - the combat-mode byte gating the created-sound play

// ---- THE CONVERSION-ERA FLIP GLOBALS (the startup-constant coherence: fixed
// before any installer runs; the compiled default false = the NEW leg) ----
// - g_origRGEStatic: the coarse class leg for the converted RGE_Static_Object
//   (the class = src/engine/object/RGE_Static_Object.h). The gated retired-
//   patch sites below reference it: the TRUE run installs the interior
//   patches (the replayed originals execute them); the FALSE run leaves them
//   dead (the body bakes carry the behavior - no double-apply).
// - the per-method switches (g_origRGEStatic<Method>) are added ON DEMAND
//   with the owning method's _orig replay form; each gated site's condition
//   extends to the OR-form at that time
//   (DECOMP_CPP_MIGRATION.md sec 14, the two-level hierarchy).
extern bool g_origRGEStatic;