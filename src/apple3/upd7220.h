/*
 * BMApple3 - NEC's uPD7220 graphics display controller (GDC), for the
 * Grafex-32 card: a command FIFO, the display memory it reads and writes
 * (16-bit words), the figures it draws (dots, lines, arcs, rectangles,
 * graphics characters) and the picture it shows from up to four areas.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or
 * later (see LICENSE). Behaviour follows MAME's upd7220 device
 * (src/devices/video/upd7220.cpp, BSD-3-Clause, Angelo Salese, Miodrag
 * Milanovic, Carl and others): its commands, drawing and display; written
 * fresh. Each command is done the moment its last byte arrives, as in
 * MAME. Its sync and blanking flags come from the time and the timing it
 * was given; DMA isn't wired on the Grafex, and the character modes draw
 * nothing there (the card has no character generator).
 */
#pragma once

#include <cstdint>
#include <vector>

class StateFile;

class Upd7220 {
public:
    /* the display memory: WORDS 16-bit words (the rest of the 18-bit
       address space reads 0 and ignores writes) */
    explicit Upd7220(uint32_t words);
    uint8_t read(int a0, uint64_t now_ns);
    void write(int a0, uint8_t data);
    /* draws the picture as MAME's screen would show it: 0 or 1 a dot.
       Returns false if the display is off (all 0). */
    bool picture(std::vector<uint8_t> &dots, int *w, int *h);
    void state(StateFile &s);

    std::vector<uint16_t> vram;

private:
    enum { FIFO_READ = 0, FIFO_WRITE = 1 };
    enum { PARAM = 0, COMMAND = 1, EMPTY = -1 };

    uint16_t pattern = 0, mask = 0, pitch = 0;
    uint32_t ead = 0, lad = 0;
    uint8_t ra[16] = {}, ra_addr = 0;
    uint8_t sr = 0x04, cr = 0;
    uint8_t pr[17] = {};
    int param_ptr = 0;
    uint8_t fifo[16] = {};
    int8_t fifo_flag[16] = {};
    int fifo_ptr = -1, fifo_dir = 0;
    uint8_t mode = 0, de = 0, m = 0;
    uint16_t aw = 0, al = 0, vs = 0, vfp = 0, vbp = 0, hs = 0, hfp = 0, hbp = 0;
    uint8_t dc = 0, sc = 0, br = 0, ctop = 0, cbot = 0, lr = 1;
    uint8_t disp = 0, gchr = 0, bitmap_mod = 0;
    struct {
        uint8_t dir = 0, figure_type = 0;
        uint16_t dc = 0, d = 0, d1 = 0, d2 = 0, dm = 0;
        uint8_t gd = 0;
    } figs;

    uint16_t rdw(uint32_t a) const { return a < vram.size() ? vram[a] : 0; }
    void wrw(uint32_t a, uint16_t d) { if (a < vram.size()) vram[a] = d; }
    void fifo_clear();
    void fifo_set_direction(int dir);
    void queue(uint8_t data, int flag);
    void dequeue(uint8_t *data, int *flag);
    int translate(uint8_t data) const;
    void process_fifo();
    void continue_command();
    void reset_figs_param();
    uint16_t read_vram();
    void rdat(uint8_t type, uint8_t mod);
    void write_vram(uint8_t type, uint8_t mod, uint16_t data, uint16_t mask = 0xffff);
    void wdat(uint8_t type, uint8_t mod);
    void set_sync();
    uint16_t get_pitch() const;
    uint16_t get_pattern(uint8_t cycle) const;
    void next_pixel(int direction);
    void draw_pixel();
    void draw_line();
    void draw_arc();
    void draw_rectangle();
    void draw_char();
    void flags(uint64_t now_ns);
};
