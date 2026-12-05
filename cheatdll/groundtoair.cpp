#include "stdafx.h"
#include "groundtoair.h"

// groundtoair.cpp - the semantic replacement of the legacy ground-to-air
// .patch chunk (.patch:007B2170/.patch:007B2232, installed at 0x41C593 by
// legacypatch.cpp and fed by ground-to-air.txt via writeDword 0x007B21B6):
// the listed ground unit masters may acquire air targets. Mirrors the
// airtoair.cpp pattern (load_ids_from_txt + is_id_in_list).

__int16* ground_to_air_list = NULL;
int ground_to_air_n = 0;
bool ground_to_air_installed = false;

bool is_ground_to_air_unit(short id)
{
    return is_id_in_list(id, ground_to_air_list, ground_to_air_n);
}

void __cdecl ground_to_air_hooks_atexit()
{
    free(ground_to_air_list);
}

void __cdecl ground_to_air_hooks()
{
    efpatch_atexit(ground_to_air_hooks_atexit);
}

void initGroundToAir(const wchar_t* prefix, const wchar_t* filename)
{
    load_ids_from_txt(
        prefix,
        filename,
        &ground_to_air_list,
        &ground_to_air_n,
        &ground_to_air_installed,
        ground_to_air_hooks,
        L"Loading ground-to-air unit list"
    );
}
