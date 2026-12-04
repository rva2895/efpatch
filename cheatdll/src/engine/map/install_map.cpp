#include "stdafx.h"

void install_RGE_Tile();
void install_RGE_Map();
void install_RGE_Visible_Map();
void install_RGE_Zone_Map_List();
void install_Visible_Unit_Manager();

void install_map()
{
    install_RGE_Tile();
    install_RGE_Map();
    install_RGE_Visible_Map();
    install_RGE_Zone_Map_List();
    install_Visible_Unit_Manager();
}
