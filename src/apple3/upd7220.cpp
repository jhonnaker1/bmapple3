/*
 * BMApple3 - NEC's uPD7220 graphics display controller.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or
 * later (see LICENSE). See upd7220.h.
 */
#include "upd7220.h"
#include "a3state.h"

enum {
    SR_DATA_READY = 0x01, SR_FIFO_FULL = 0x02, SR_FIFO_EMPTY = 0x04,
    SR_DRAWING = 0x08, SR_DMA = 0x10, SR_VSYNC = 0x20, SR_HBLANK = 0x40
};
enum {
    MODE_DISPLAY_MASK = 0x22, MODE_MIXED = 0x00, MODE_GRAPHICS = 0x02,
    MODE_CHARACTER = 0x20, MODE_INTERLACE_MASK = 0x09, MODE_INTERLACE_ON = 0x09
};
enum {
    C_INVALID, C_RESET, C_SYNC, C_VSYNC, C_CCHAR, C_START, C_BLANK, C_ZOOM,
    C_CURS, C_PRAM, C_PITCH, C_WDAT, C_MASK, C_FIGS, C_FIGD, C_GCHRD,
    C_RDAT, C_CURD, C_LPRD, C_DMAR, C_DMAW, C_5A
};

static const int x_dir[8] = {0, 1, 1, 1, 0, -1, -1, -1};
static const int y_dir[8] = {1, 1, 0, -1, -1, -1, 0, 1};

static int sext14(uint16_t v) { return (int)(int16_t)(uint16_t)(v << 2) >> 2; }
static uint16_t rotate_right(uint16_t v) { return (uint16_t)((v >> 1) | (v << 15)); }
static uint16_t rotate_left(uint16_t v) { return (uint16_t)((v << 1) | (v >> 15)); }

Upd7220::Upd7220(uint32_t words) : vram(words, 0)
{
    for (auto &f : fifo_flag) f = EMPTY;
}

/* ---- the FIFO ---------------------------------------------------------- */

void Upd7220::fifo_clear()
{
    for (int i = 0; i < 16; i++) { fifo[i] = 0; fifo_flag[i] = EMPTY; }
    fifo_ptr = -1;
    sr &= ~SR_DATA_READY;
    sr |= SR_FIFO_EMPTY;
    sr &= ~SR_FIFO_FULL;
}

void Upd7220::fifo_set_direction(int dir)
{
    if (fifo_dir != dir) fifo_clear();
    fifo_dir = dir;
}

void Upd7220::queue(uint8_t data, int flag)
{
    if (fifo_ptr < 15) {
        fifo_ptr++;
        fifo[fifo_ptr] = data;
        fifo_flag[fifo_ptr] = (int8_t)flag;
        sr &= ~SR_FIFO_EMPTY;
    }
}

void Upd7220::dequeue(uint8_t *data, int *flag)
{
    *data = fifo[0];
    *flag = fifo_flag[0];
    if (fifo_ptr > -1) {
        for (int i = 0; i < 15; i++) { fifo[i] = fifo[i + 1]; fifo_flag[i] = fifo_flag[i + 1]; }
        fifo[15] = 0;
        fifo_flag[15] = 0;
        fifo_ptr--;
        if (fifo_ptr <= 0) sr |= SR_FIFO_EMPTY;
        if (fifo_ptr == -1) sr &= ~SR_DATA_READY;
    } else {
        *data = 0xff;
    }
}

/* ---- display memory ---------------------------------------------------- */

void Upd7220::reset_figs_param()
{
    figs.dc = 0;
    figs.d = 8;
    figs.d1 = 0xffff;
    figs.d2 = 8;
    figs.dm = 0xffff;
    figs.gd = 0;
    figs.figure_type = 0;
    pattern = (uint16_t)(ra[8] | (ra[9] << 8));
}

uint16_t Upd7220::get_pitch() const
{
    if ((mode & MODE_DISPLAY_MASK) == MODE_MIXED) return pitch >> figs.gd;
    return pitch;
}

uint16_t Upd7220::get_pattern(uint8_t cycle) const
{
    bool mixed = (mode & MODE_DISPLAY_MASK) == MODE_MIXED;
    bool graphics = (mode & MODE_DISPLAY_MASK) == MODE_GRAPHICS;
    if ((mixed && figs.gd) || graphics)
        return ((pattern >> (cycle & 0xf)) & 1) ? 0xffff : 0;
    return pattern;
}

uint16_t Upd7220::read_vram()
{
    uint16_t data = rdw(ead);
    ead += x_dir[figs.dir] + y_dir[figs.dir] * get_pitch();
    ead &= 0x3ffff;
    return data;
}

void Upd7220::rdat(uint8_t type, uint8_t mod)
{
    (void)mod;
    if (type == 1) return;
    while (figs.dc && fifo_ptr < (type ? 15 : 14)) {
        uint16_t data = read_vram();
        switch (type) {
        case 0: queue(data & 0xff, PARAM); queue(data >> 8, PARAM); break;
        case 2: queue(data & 0xff, PARAM); break;
        case 3: queue(data >> 8, PARAM); break;
        }
        figs.dc--;
    }
    if (figs.dc == 0) reset_figs_param();
}

void Upd7220::write_vram(uint8_t type, uint8_t mod, uint16_t data, uint16_t msk)
{
    uint16_t cur = rdw(ead);
    uint16_t mk = type == 2 ? (msk & 0xff) : type == 3 ? (msk & 0xff00) : type == 0 ? msk : 0;
    switch (mod & 3) {
    case 0: if (type != 1) cur = (uint16_t)((cur & ~mk) | (data & mk)); break;   /* replace */
    case 1: cur ^= data & mk; break;                                            /* complement */
    case 2: cur &= (uint16_t)~(data & mk); break;                               /* reset */
    case 3: cur |= data & mk; break;                                            /* set */
    }
    wrw(ead, cur);
}

void Upd7220::wdat(uint8_t type, uint8_t mod)
{
    if (type == 1) return;
    uint16_t result = (uint16_t)(pr[1] | (pr[2] << 8));
    switch (type) {
    case 0: result &= mask; break;
    case 2: result &= (mask & 0xff); break;
    case 3: result = (uint16_t)(result << 8); result &= (mask & 0xff00); break;
    }
    for (int i = 0; i < figs.dc + 1; i++) {
        write_vram(type, mod, result);
        ead += x_dir[figs.dir] + y_dir[figs.dir] * get_pitch();
        ead &= 0x3ffff;
    }
}

void Upd7220::next_pixel(int direction)
{
    switch (direction & 7) {
    case 0: ead += get_pitch(); break;
    case 1: ead += get_pitch(); if (mask & 0x8000) ead += 1; mask = rotate_left(mask); break;
    case 2: if (mask & 0x8000) ead += 1; mask = rotate_left(mask); break;
    case 3: ead -= get_pitch(); if (mask & 0x8000) ead += 1; mask = rotate_left(mask); break;
    case 4: ead -= get_pitch(); break;
    case 5: ead -= get_pitch(); if (mask & 1) ead -= 1; mask = rotate_right(mask); break;
    case 6: if (mask & 1) ead -= 1; mask = rotate_right(mask); break;
    case 7: ead += get_pitch(); if (mask & 1) ead -= 1; mask = rotate_right(mask); break;
    }
    ead &= 0x3ffff;
}

/* ---- figures ----------------------------------------------------------- */

void Upd7220::draw_pixel()
{
    for (int i = 0; i <= figs.dc; ++i) {
        write_vram(0, bitmap_mod, get_pattern(i & 0xf), mask);
        next_pixel(figs.dir);
    }
}

void Upd7220::draw_line()
{
    int d = sext14(figs.d), d1 = sext14(figs.d1), d2 = sext14(figs.d2);
    const uint8_t octant = figs.dir;
    for (int i = 0; i <= figs.dc; ++i) {
        write_vram(0, bitmap_mod, get_pattern(i & 0xf), mask);
        if (octant & 1) figs.dir = d < 0 ? (octant + 1) & 7 : octant;
        else figs.dir = d < 0 ? octant : (octant + 1) & 7;
        d += d < 0 ? d1 : d2;
        next_pixel(figs.dir);
    }
}

void Upd7220::draw_arc()
{
    int err = -figs.d, d = figs.d + 1;
    const uint8_t octant = figs.dir;
    for (int i = 0; i <= figs.dc; ++i) {
        uint16_t pat = get_pattern(i % 0xf);   /* MAME's % 0xf */
        if (i >= figs.dm) write_vram(0, bitmap_mod, pat, mask);
        if (err < 0) figs.dir = (octant & 1) ? (octant + 1) & 7 : octant;
        else figs.dir = (octant & 1) ? octant : (octant + 1) & 7;
        err += err < 0 ? ((i + 1) << 1) : ((i - --d + 1) << 1);
        next_pixel(figs.dir);
    }
}

void Upd7220::draw_rectangle()
{
    for (int i = 0; i <= figs.dc; ++i) {
        uint16_t dist = (i & 1) ? figs.d2 : figs.d;
        for (int j = 0; j < dist; ++j) {
            write_vram(0, bitmap_mod, get_pattern(j & 0xf), mask);
            if (i > 0 && j == 0) figs.dir = (figs.dir + 2) & 7;
            next_pixel(figs.dir);
        }
    }
}

void Upd7220::draw_char()
{
    static const int8_t dir_change[2][4] = {{2, 2, -2, -2}, {1, 3, -3, -1}};
    const uint8_t type = (figs.figure_type & 0x10) >> 4;
    for (int i = 0, di = 0; i < figs.dc + 1; ++i) {
        pattern = (uint16_t)((ra[15 - (i & 7)] << 8) | ra[15 - (i & 7)]);
        for (int zdc = 0; zdc <= gchr; ++zdc, ++di) {
            for (int j = 0; j < figs.d; ++j) {
                uint16_t pat = (di % 2) ? get_pattern(15 - (j & 0xf)) : get_pattern(j & 0xf);
                for (int zd = 0; zd <= gchr; ++zd) {
                    write_vram(0, bitmap_mod, pat, mask);
                    if (j != figs.d - 1 || zd != gchr) next_pixel(figs.dir);
                }
            }
            figs.dir = (uint8_t)((figs.dir + dir_change[type][(di % 2) << 1]) & 7);
            next_pixel(figs.dir);
            figs.dir = (uint8_t)((figs.dir + dir_change[type][((di % 2) << 1) + 1]) & 7);
        }
    }
}

/* ---- commands ---------------------------------------------------------- */

/* the uPD7220 (not the 7220A: 01, 05 and 09 aren't commands) */
int Upd7220::translate(uint8_t data) const
{
    switch (data) {
    case 0x00: return C_RESET;
    case 0x4b: return C_CCHAR;
    case 0x6b: return C_START;
    case 0x46: return C_ZOOM;
    case 0x49: return C_CURS;
    case 0x47: return C_PITCH;
    case 0x4a: return C_MASK;
    case 0x4c: return C_FIGS;
    case 0x6c: return C_FIGD;
    case 0x68: return C_GCHRD;
    case 0xe0: return C_CURD;
    case 0xc0: return C_LPRD;
    case 0x5a: return C_5A;
    }
    switch (data & 0xfe) {
    case 0x0e: return C_SYNC;
    case 0x6e: return C_VSYNC;
    case 0x0c: return C_BLANK;
    }
    if ((data & 0xf0) == 0x70) return C_PRAM;
    switch (data & 0xe4) {
    case 0x20: return C_WDAT;
    case 0xa0: return C_RDAT;
    case 0xa4: return C_DMAR;
    case 0x24: return C_DMAW;
    }
    return C_INVALID;
}

void Upd7220::set_sync()
{
    mode = pr[1];
    aw = (uint16_t)(pr[2] + 2);
    hs = (uint16_t)((pr[3] & 0x1f) + 1);
    vs = (uint16_t)(((pr[4] & 0x03) << 3) | (pr[3] >> 5));
    hfp = (uint16_t)((pr[4] >> 2) + 1);
    hbp = (uint16_t)((pr[5] & 0x3f) + 1);
    vfp = pr[6] & 0x3f;
    al = (uint16_t)(((pr[8] & 0x03) << 8) | pr[7]);
    vbp = pr[8] >> 2;
    pitch = aw;
}

void Upd7220::process_fifo()
{
    uint8_t data;
    int flag, c;
    dequeue(&data, &flag);
    if (flag == COMMAND) {
        c = translate(data);
        if (c != C_BLANK) { cr = data; param_ptr = 1; }
    } else {
        c = translate(cr);
        if (param_ptr <= 16) pr[param_ptr] = data;
        if (param_ptr < 17) param_ptr++;
    }

    switch (c) {
    case C_RESET:
        if (param_ptr == 1) {
            de = 0;
            ead = 0;
            mask = 0;
            sr &= ~SR_DRAWING;
            fifo_clear();
            sr &= ~SR_DMA;
        } else if (param_ptr == 9) {
            set_sync();
        }
        break;
    case C_SYNC:
        if (flag == COMMAND) de = cr & 1;
        if (param_ptr == 9) set_sync();
        break;
    case C_VSYNC:
        m = cr & 1;
        break;
    case C_CCHAR:
        if (param_ptr == 2) { lr = (pr[1] & 0x1f) + 1; dc = pr[1] >> 7; }
        else if (param_ptr == 3) { ctop = pr[2] & 0x1f; sc = (pr[2] >> 5) & 1; br = pr[2] >> 6; }
        else if (param_ptr == 4) { br = (uint8_t)(((pr[3] & 7) << 2) | (pr[2] >> 6)); cbot = pr[3] >> 3; }
        break;
    case C_START:
        de = 1;
        break;
    case C_BLANK:
        de = data & 1;
        break;
    case C_ZOOM:
        if (flag == PARAM) { gchr = pr[1] & 0x0f; disp = pr[1] >> 4; }
        break;
    case C_CURS:
        if (param_ptr >= 3) {
            uint8_t upper = param_ptr == 3 ? 0 : (pr[3] & 3);
            ead = ((uint32_t)upper << 16) | (pr[2] << 8) | pr[1];
            if (param_ptr == 4) mask = (uint16_t)(1u << ((pr[3] >> 4) & 0x0f));
        }
        break;
    case C_PRAM:
        if (flag == COMMAND) {
            ra_addr = cr & 0x0f;
        } else {
            if (ra_addr < 16) {
                if (ra_addr == 8) pattern = (uint16_t)((pattern & 0xff00) | data);
                if (ra_addr == 9) pattern = (uint16_t)((pattern & 0x00ff) | (data << 8));
                ra[ra_addr] = data;
                ra_addr++;
            }
            param_ptr = 0;
        }
        break;
    case C_PITCH:
        if (flag == PARAM && param_ptr == 2) {
            pitch = (uint16_t)((pitch & 0x100) | data);
            if (pitch < 2) pitch = 2;
        }
        break;
    case C_WDAT:
        bitmap_mod = cr & 3;
        if (param_ptr == 3 || (param_ptr == 2 && (cr & 0x10))) {
            pattern = (uint16_t)((pattern & 0xff00) | pr[1]);
            if (param_ptr == 3) pattern = (uint16_t)((pattern & 0xff) | (pr[2] << 8));
            if (figs.figure_type) break;
            fifo_set_direction(FIFO_WRITE);
            wdat((cr & 0x18) >> 3, cr & 3);
            reset_figs_param();
            param_ptr = 1;
        }
        break;
    case C_MASK:
        if (param_ptr == 3) mask = (uint16_t)((pr[2] << 8) | pr[1]);
        break;
    case C_FIGS:
        switch (param_ptr) {
        case 2: figs.dir = pr[1] & 7; figs.figure_type = (pr[1] & 0xf8) >> 3; break;
        case 3: figs.dc = (uint16_t)(pr[2] | (figs.dc & 0x3f00)); break;
        case 4:
            figs.dc = (uint16_t)(pr[2] | ((pr[3] & 0x3f) << 8));
            figs.gd = (pr[3] & 0x40) && (mode & MODE_DISPLAY_MASK) == MODE_MIXED;
            break;
        case 6: figs.d = (uint16_t)(pr[4] | ((pr[5] & 0x3f) << 8)); break;
        case 8: figs.d2 = (uint16_t)(pr[6] | ((pr[7] & 0x3f) << 8)); break;
        case 10: figs.d1 = (uint16_t)(pr[8] | ((pr[9] & 0x3f) << 8)); break;
        case 12: figs.dm = (uint16_t)(pr[10] | ((pr[11] & 0x3f) << 8)); break;
        }
        break;
    case C_FIGD:
        switch (figs.figure_type) {
        case 0: draw_pixel(); break;
        case 1: draw_line(); break;
        case 4: draw_arc(); break;
        case 8: draw_rectangle(); break;
        }
        reset_figs_param();
        sr |= SR_DRAWING;
        break;
    case C_GCHRD:
        if ((figs.figure_type & 0xf) == 2) draw_char();
        reset_figs_param();
        sr |= SR_DRAWING;
        break;
    case C_RDAT:
        fifo_set_direction(FIFO_READ);
        rdat((cr & 0x18) >> 3, cr & 3);
        sr |= SR_DATA_READY;
        break;
    case C_CURD:
        fifo_set_direction(FIFO_READ);
        queue(ead & 0xff, PARAM);
        queue((ead >> 8) & 0xff, PARAM);
        queue((uint8_t)(ead >> 16), PARAM);
        queue(mask & 0xff, PARAM);
        queue(mask >> 8, PARAM);
        sr |= SR_DATA_READY;
        break;
    case C_LPRD:
        fifo_set_direction(FIFO_READ);
        queue(lad & 0xff, PARAM);
        queue((lad >> 8) & 0xff, PARAM);
        queue((uint8_t)(lad >> 16), PARAM);
        sr |= SR_DATA_READY;
        sr &= ~0x80;
        break;
    case C_DMAR:
    case C_DMAW:
        /* the Grafex doesn't wire DRQ / DACK: the request is never served */
        sr |= SR_DMA;
        break;
    default:
        break;
    }
}

void Upd7220::continue_command()
{
    if (figs.dc && translate(cr) == C_RDAT) {
        rdat((cr & 0x18) >> 3, cr & 3);
        sr |= SR_DATA_READY;
    }
}

/* The sync and blanking flags, from the timing given (the screen MAME's
   Grafex starts with, 1024 x 262 dots of 16 MHz, until there is one):
   VSYNC from the end of the front porch to the top of the frame, HBLANK
   outside the active part of each line. */
void Upd7220::flags(uint64_t now_ns)
{
    int hm = (mode & MODE_DISPLAY_MASK) == MODE_GRAPHICS ? 16 : 8;
    int vm = (mode & MODE_INTERLACE_MASK) == MODE_INTERLACE_ON ? 2 : 1;
    uint64_t htotal = (uint64_t)(hs + hbp + hfp + aw) * hm;
    uint64_t vtotal = (uint64_t)(vs + vbp + al + vfp) * vm;
    uint64_t hactive_from = (uint64_t)(hs + hbp) * hm, hactive_to = hactive_from + (uint64_t)aw * hm;
    uint64_t vsync_from = (uint64_t)(vbp + al + vfp) * vm;
    if (htotal == 0 || vtotal == 0) {
        htotal = 1024; vtotal = 262;
        hactive_from = 384; hactive_to = 640; vsync_from = 200;
    }
    /* 16 dots a microsecond */
    uint64_t dot = now_ns * 16 / 1000;
    uint64_t x = dot % htotal, y = (dot / htotal) % vtotal;
    if (y >= vsync_from) sr |= SR_VSYNC; else sr &= ~SR_VSYNC;
    if (x < hactive_from || x >= hactive_to) sr |= SR_HBLANK; else sr &= ~SR_HBLANK;
}

uint8_t Upd7220::read(int a0, uint64_t now_ns)
{
    uint8_t data;
    if (a0 & 1) {
        int flag;
        fifo_set_direction(FIFO_READ);
        dequeue(&data, &flag);
        continue_command();
    } else {
        flags(now_ns);
        data = sr;
        sr &= ~SR_DRAWING;
    }
    return data;
}

void Upd7220::write(int a0, uint8_t data)
{
    if (a0 & 1) {
        fifo_set_direction(FIFO_WRITE);
        queue(data, COMMAND);
    } else {
        queue(data, PARAM);
    }
    process_fifo();
}

/* ---- the picture ------------------------------------------------------- */

/* MAME's update_graphics and draw_graphics_line with the Grafex's
   display_pixels: each word's 16 dots, bit 0 first. The visible area is
   MAME's: the one the GDC sets when it is the sync master (VSYNC 6F), else
   the Grafex screen's own (dots 384-639 of lines 62-199). */
bool Upd7220::picture(std::vector<uint8_t> &dots, int *w, int *h)
{
    int hm = (mode & MODE_DISPLAY_MASK) == MODE_GRAPHICS ? 16 : 8;
    int vm = (mode & MODE_INTERLACE_MASK) == MODE_INTERLACE_ON ? 2 : 1;
    int left = 384, top = 62, width = 256, height = 138, total_h = 262;
    if (m && (hs + hbp + hfp + aw) && (vs + vbp + al + vfp)) {
        left = 0; top = vbp; width = aw * hm; height = al * vm;
        total_h = (vs + vbp + al + vfp) * vm;
    }
    if (width > 2048) width = 2048;
    if (height > 1024) height = 1024;
    *w = width;
    *h = height;
    dots.assign((size_t)width * height, 0);
    if (!de || width <= 0 || height <= 0) return false;
    int dm = mode & MODE_DISPLAY_MASK;
    if (dm != MODE_MIXED && dm != MODE_GRAPHICS) return true;   /* characters: nothing here */

    int force_bitmap = dm == MODE_GRAPHICS;
    int mixed = dm == MODE_MIXED;
    int interlace = (mode & MODE_INTERLACE_MASK) == MODE_INTERLACE_ON;
    int zoom = disp + 1;
    int bottom = top + height - 1;
    int y = 0, bsy = 0;
    for (int area = 0; area < 4; area++) {
        uint32_t sad = ((ra[area * 4 + 2] & 3) << 16) | (ra[area * 4 + 1] << 8) | ra[area * 4];
        uint32_t len = ((ra[area * 4 + 3] & 0x3f) << 4) | (ra[area * 4 + 2] >> 4);
        int im = (ra[area * 4 + 3] >> 6) & 1, wd = ra[area * 4 + 3] >> 7;
        int pitch_shift = force_bitmap ? im : mixed;
        if (im || force_bitmap) {
            if (area >= 3 && !force_bitmap) break;
            if (len == 0) len = 0x400;
            if (interlace) len <<= 1;
            for (y = 0; y < (int)len; y++) {
                uint32_t addr = (sad & 0x3ffff) + (uint32_t)(y / (mixed ? 1 : lr)) * (pitch >> pitch_shift);
                for (int z = 0; z <= disp; ++z) {
                    int yval = y * zoom + z + bsy + vbp;
                    if (yval < top || yval > bottom || (yval - vbp) >= (al << interlace)) continue;
                    /* draw_graphics_line */
                    int lw = aw >> pitch_shift, lp = pitch >> pitch_shift;
                    if (lp == 0 || yval >= total_h) continue;   /* the bitmap's height */
                    for (int sx = 0; sx < lw; sx++) {
                        uint16_t g = rdw((addr + (uint32_t)(wd + 1) * (sx % lp)) & 0x1ffff);
                        for (int i = 0; i < 16; i++) {
                            int x = (sx << 4) + i - left;
                            if (x >= 0 && x < width) dots[(size_t)(yval - top) * width + x] = (g >> i) & 1;
                        }
                    }
                }
            }
        }
        /* character areas: the Grafex draws no text */
        bsy += y * zoom;
    }
    return true;
}

void Upd7220::state(StateFile &s)
{
    s.tag("7220");
    s.v(pattern); s.v(mask); s.v(pitch); s.v(ead); s.v(lad); s.v(ra); s.v(ra_addr);
    s.v(sr); s.v(cr); s.v(pr); s.v(param_ptr); s.v(fifo); s.v(fifo_flag); s.v(fifo_ptr);
    s.v(fifo_dir); s.v(mode); s.v(de); s.v(m); s.v(aw); s.v(al); s.v(vs); s.v(vfp);
    s.v(vbp); s.v(hs); s.v(hfp); s.v(hbp); s.v(dc); s.v(sc); s.v(br); s.v(ctop);
    s.v(cbot); s.v(lr); s.v(disp); s.v(gchr); s.v(bitmap_mod);
    s.v(figs.dir); s.v(figs.figure_type); s.v(figs.dc); s.v(figs.d); s.v(figs.d1);
    s.v(figs.d2); s.v(figs.dm); s.v(figs.gd);
    s.io(vram.data(), vram.size() * sizeof vram[0]);
    if (s.loading) {
        ead &= 0x3ffff;
        if (fifo_ptr < -1 || fifo_ptr > 15 || param_ptr < 0 || param_ptr > 17 || ra_addr > 16) {
            fifo_clear();
            param_ptr = 0;
            ra_addr = 0;
            s.ok = false;
        }
    }
}
