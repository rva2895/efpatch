#pragma once

#include <string.h>

class T_PALETTE
{
private:
    PALETTEENTRY palette_entries[256];
    HPALETTE pal = NULL;
public:
    explicit T_PALETTE(const void*, size_t, LPPALETTEENTRY);
    explicit T_PALETTE(const LPPALETTEENTRY);
    explicit T_PALETTE(const T_PALETTE&) = delete;
    ~T_PALETTE();
    int get_index(COLORREF) const;
    COLORREF get_entry(int) const;
    HPALETTE get_palette() const;
};

// Default granularity for the shared color table: (1 << SHIFT) levels per
// channel — 64 at SHIFT=2. Existing consumers keep this.
#define COLOR_TABLE_SHIFT 2
#define COLOR_TABLE_ENTRY_SIZE (256 >> COLOR_TABLE_SHIFT)
#define CLR_DELTA (256 / COLOR_TABLE_ENTRY_SIZE / 2)

// Quantized-RGB -> nearest palette index, templated on the cell shift so
// differently sized tables can coexist: Shift=2 -> 64^3 cells (256KB, the
// shared default), Shift=4 -> 16^3 cells (4KB, L1-resident for the zoom
// blend). Methods are header-inline: each TU instantiates the shifts it uses.
template <unsigned int Shift>
class ColorTable
{
    static_assert(Shift >= 1 && Shift <= 8, "shift must select 1..128 levels per channel");
private:
    static constexpr unsigned int EntrySize = 256 >> Shift;
    static constexpr unsigned int CellDelta = (256 / EntrySize) / 2;   // cell-center offset
    unsigned char color_table[EntrySize][EntrySize][EntrySize];
    PALETTEENTRY palette_entries[256];
public:
    explicit ColorTable(const void* mem, size_t size)
    {
        T_PALETTE pal(mem, size, palette_entries);
        init(pal);
    }
    explicit ColorTable(const LPPALETTEENTRY entries)
    {
        T_PALETTE pal(entries);
        memcpy(palette_entries, entries, sizeof(palette_entries));
        init(pal);
    }
    ColorTable(const ColorTable&) = delete;
    void init(const T_PALETTE& pal)
    {
        for (int r = 0; r < static_cast<int>(EntrySize); r++)
            for (int g = 0; g < static_cast<int>(EntrySize); g++)
                for (int b = 0; b < static_cast<int>(EntrySize); b++)
                {
                    int rx = (r << Shift) + CellDelta;
                    int gx = (g << Shift) + CellDelta;
                    int bx = (b << Shift) + CellDelta;
                    color_table[r][g][b] = static_cast<unsigned char>(pal.get_index(RGB(rx, gx, bx)));
                }
    }
    unsigned char get_index(COLORREF c) const
    {
        return color_table[GetRValue(c) >> Shift][GetGValue(c) >> Shift][GetBValue(c) >> Shift];
    }
    unsigned char get_index_rgb(DWORD c) const
    {
        return color_table[GetBValue(c) >> Shift][GetGValue(c) >> Shift][GetRValue(c) >> Shift];
    }
    DWORD get_4index(DWORD* pixels) const
    {
        return (DWORD)color_table[GetBValue(pixels[0]) >> Shift][GetGValue(pixels[0]) >> Shift][GetRValue(pixels[0]) >> Shift]
            | (DWORD)(color_table[GetBValue(pixels[1]) >> Shift][GetGValue(pixels[1]) >> Shift][GetRValue(pixels[1]) >> Shift] << 8)
            | (DWORD)(color_table[GetBValue(pixels[2]) >> Shift][GetGValue(pixels[2]) >> Shift][GetRValue(pixels[2]) >> Shift] << 16)
            | (DWORD)(color_table[GetBValue(pixels[3]) >> Shift][GetGValue(pixels[3]) >> Shift][GetRValue(pixels[3]) >> Shift] << 24);
    }
    // Nearest palette entry for an exact cell-coordinate triple: the cell
    // centers live at (c << Shift) + CellDelta, so callers precompute their
    // cell codes (color >> Shift) and average those.
    unsigned char get_index_cells(unsigned int r, unsigned int g, unsigned int b) const
    {
        return color_table[r][g][b];
    }
    // The palette entry that blending palette indices a and b produces: the
    // nearest entry to the midpoint of the two quantized cell centers. At
    // Shift=2 this is bit-identical to the previous materialized halfMix
    // construction (get_index of the exact 8-bit channel average).
    unsigned char get_mix_index(unsigned char a, unsigned char b) const
    {
        const PALETTEENTRY& ea = palette_entries[a];
        const PALETTEENTRY& eb = palette_entries[b];
        return color_table
            [(ea.peRed + eb.peRed) >> (1 + Shift)]
            [(ea.peGreen + eb.peGreen) >> (1 + Shift)]
            [(ea.peBlue + eb.peBlue) >> (1 + Shift)];
    }
    COLORREF get_entry(int index) const
    {
        const PALETTEENTRY& e = palette_entries[index];
        return RGB(e.peRed, e.peGreen, e.peBlue);
    }
};

// Shared default: all pre-existing consumers (textrender, fog, spectator
// overlay, rec, resolution, slp, mpsetup screen) keep the 64^3 table.
using COLOR_TABLE = ColorTable<COLOR_TABLE_SHIFT>;
