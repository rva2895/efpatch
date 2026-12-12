#include "stdafx.h"
#include "palfile.h"

T_PALETTE::T_PALETTE(const void* mem, size_t size, LPPALETTEENTRY lpe)
{
    int n;

    if (size == 0)
        return;

    char* str = (char*)malloc(size + 1);
    memcpy(str, mem, size);
    str[size] = '\0';

    char* token;
    char* temp;
    token = strtok_s(str, "\r\n", &temp);
    if (!token)
    {
        free(str);
        return;
    }
    if (strncmp(token, "JASC-PAL", 9))
    {
        free(str);
        return;
    }
    if (!strtok_s(NULL, "\r\n", &temp))
    {
        free(str);
        return;
    }
    token = strtok_s(NULL, "\r\n", &temp);
    if (token)
    {
        sscanf_s(token, "%d", &n);
        if (n != 256)
        {
            free(str);
            return;
        }
    }
    else
    {
        free(str);
        return;
    }

    LOGPALETTE* lp = (LOGPALETTE*)malloc(sizeof(PALETTEENTRY) * 256 + sizeof(LOGPALETTE));
    lp->palVersion = 0x300;
    lp->palNumEntries = 256;
    for (int i = 0; i < 256; i++)
    {
        int r, g, b;
        token = strtok_s(NULL, "\r\n", &temp);
        if (!token)
        {
            free(str);
            free(lp);
            return;
        }
        sscanf_s(token, "%d %d %d", &r, &g, &b);
        lp->palPalEntry[i].peRed = r;
        lp->palPalEntry[i].peGreen = g;
        lp->palPalEntry[i].peBlue = b;
        lp->palPalEntry[i].peFlags = 0;
        //entries[i] = RGB(r, g, b);
        palette_entries[i].peRed = r;
        palette_entries[i].peGreen = g;
        palette_entries[i].peBlue = b;
        palette_entries[i].peFlags = 0;

        lpe[i] = palette_entries[i];
    }
    pal = CreatePalette(lp);

    free(lp);
    free(str);
}

T_PALETTE::T_PALETTE(const LPPALETTEENTRY lpe)
{
    LOGPALETTE* lp = (LOGPALETTE*)malloc(sizeof(PALETTEENTRY) * 256 + sizeof(LOGPALETTE));
    lp->palVersion = 0x300;
    lp->palNumEntries = 256;
    for (int i = 0; i < 256; i++)
    {
        lp->palPalEntry[i] = lpe[i];
        palette_entries[i] = lpe[i];
    }
    pal = CreatePalette(lp);

    free(lp);
}

int T_PALETTE::get_index(COLORREF c) const
{
    return GetNearestPaletteIndex(pal, c);
}

COLORREF T_PALETTE::get_entry(int index) const
{
    const PALETTEENTRY& e = palette_entries[index];
    return RGB(e.peRed, e.peGreen, e.peBlue);
}

HPALETTE T_PALETTE::get_palette() const
{
    return pal;
}

T_PALETTE::~T_PALETTE()
{
    if (pal != NULL)
        DeleteObject(pal);
}
