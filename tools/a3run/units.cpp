/*
 * BMApple3 - unit tests of the core's chips, driven directly (no 6502
 * program): built with the core's apple3.cpp included, so its machine
 * state is at hand. Run by tools/hostsim/run_tests.sh; needs the boot ROM:
 *
 *   make -C tools/a3run build/units && tools/a3run/build/units apple3.rom
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#include "apple3.cpp"
#include <csignal>
#include <sys/resource.h>
#include <sys/stat.h>

static int failures;

static void check(bool ok, const char *what)
{
    printf("%s  units: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) failures++;
}

/* the clock chip's counters from the Apple III's own time, so seconds
   pass as it runs */
static void emulated_time(int *y, int *mo, int *md, int *wd, int *h, int *mi, int *s)
{
    uint64_t t = a3_time_us() / 1000000 + 12 * 3600 + 50;
    *y = 2026; *mo = 12; *md = 4; *wd = 4;
    *h = (int)(t / 3600 % 24); *mi = (int)(t / 60 % 60); *s = (int)(t % 60);
}

/* Runs the chips (not the 6502) for MS milliseconds, counting the clock
   chip's interrupts on the second 6522's CA1, each answered as SOS
   would: the status read, the 6522's flag cleared. */
static int rtc_irqs(int ms)
{
    int n = 0;
    for (int i = 0; i < ms; i++) {
        m.clock.time += a3time::UNITS_PER_SECOND / 1000 + 1;
        step_devices();
        if (m.via[1].ifr & Via6522::IFR_CA1) {
            n++;
            rtc_read(0x10);
            m.via[1].read(1);
        }
    }
    return n;
}

static void clock_chip()
{
    a3_get_time = emulated_time;
    m.via[1].write(12, 0x01);   /* PCR: CA1 on its rising edge */
    check(rtc_irqs(2000) == 0, "the clock chip: no interrupts until they are turned on");
    rtc_write(0x11, 0x02);
    check(rtc_irqs(2000) == 20, "ten a second (control bit 1)");
    rtc_write(0x11, 0x04);
    check(rtc_irqs(3000) == 3, "one a second (bit 2)");
    rtc_write(0x11, 0x08);
    check(rtc_irqs(121000) == 2, "one a minute (bit 3)");
    for (int i = 8; i < 16; i++) rtc_write(i, 0xff);   /* compare: anything */
    rtc_write(0x11, 0x01);
    check(rtc_irqs(2000) == 1, "the comparator: once, as it starts to match");
    rtc_counters();
    rtc_write(0x0a, (uint8_t)(((((m.rtc_regs[2] >> 4) + 1) % 6) << 4) | 0x0c));
    check(rtc_irqs(61000) == 1, "and once a minute for a seconds' tens digit");
    rtc_write(0x11, 0);
    a3_get_time = nullptr;
}

/* Runs the chips for N lines' time. */
static void run_lines(int n)
{
    for (int i = 0; i < n * 4; i++) {
        m.clock.time += a3time::UNITS_PER_LINE / 4;
        step_devices();
    }
}

/* T2 counting PB6's falling edges: one at the start of each of the 192
   visible lines, none in the vertical blank. */
static void t2_pulses()
{
    Via6522 &v = m.via[1];
    /* to the start of a frame, a little way in */
    m.clock.time += a3time::UNITS_PER_FRAME - m.clock.time % a3time::UNITS_PER_FRAME + 10;
    m.clock.frame_pos = 10;
    step_devices();
    v.write(11, 0x20);                 /* ACR: T2 counts pulses */
    v.write(8, 0xff); v.write(9, 0xff);
    run_lines(262);
    check(v.read(8) == 0x3f && v.read(9) == 0xff, "6522 T2 counts the 192 visible lines a frame (PB6)");
    v.write(8, 9); v.write(9, 0);      /* 10 pulses to the interrupt */
    run_lines(9);
    bool early = v.ifr & Via6522::IFR_T2;
    run_lines(1);
    check(!early && (v.ifr & Via6522::IFR_T2), "and interrupts on the tenth line after T2 = 9");
    v.write(11, 0);
}

/* A mode changed partway down the screen: 40-column text (spaces,
   black) to 280-dot graphics (all white) during line 95. Each line is
   drawn as it starts (as MAME's partial updates do), so the screen is
   text down to line 95 and graphics from line 96. */
static void mid_frame()
{
    for (int y = 0; y < 192; y++)
        for (int i = 0; i < 40; i++) m.ram[m.hgr_map[y] - 0x2000 + i] = 0x7f;
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 40; x++) m.ram[m.ram_size - 0x8000 + text_map[y] + x] = 0xa0;
    m.flags = 0;
    /* to the start of a frame */
    m.clock.time += a3time::UNITS_PER_FRAME - m.clock.time % a3time::UNITS_PER_FRAME - 1;
    m.clock.frame_pos = a3time::UNITS_PER_FRAME - 1;
    step_devices();
    m.clock.time++;
    m.clock.frame_pos = 0;
    step_devices();
    run_lines(95);   /* line 95 has started (and been drawn) */
    m.flags = VAR_VM3;
    run_lines(97);
    render_to(192);
    bool top = true, bottom = true;
    for (int x = 0; x < A3_SCREEN_W; x++) {
        for (int y = 0; y < 96; y++) top = top && m.screen[y * A3_SCREEN_W + x] == BLACK;
        for (int y = 96; y < 192; y++) bottom = bottom && m.screen[y * A3_SCREEN_W + x] == WHITE;
    }
    check(top && bottom, "a mode changed partway down the screen shows from that line on");
}

/* time passes (the 6502 isn't run) */
static void run_us(int us)
{
    for (int i = 0; i < us / 100; i++) {
        m.clock.time += a3time::UNITS_PER_SECOND / 10000;
        step_devices();
    }
}

/* a register of the Mockingboard's first sound chip, through its 6522 */
static void mb_psg_write(A3Card *c, uint8_t reg, uint8_t value)
{
    c->write_cnxx(0x01, reg);  c->write_cnxx(0x00, 0x07);  c->write_cnxx(0x00, 0x04);
    c->write_cnxx(0x01, value); c->write_cnxx(0x00, 0x06); c->write_cnxx(0x00, 0x04);
}

static void mockingboard()
{
    check(a3_slot_set(4, "mockingboard", nullptr, 0) == 0, "the Mockingboard goes in slot 4");
    A3Card *c = m.slots[4];
    c->write_cnxx(0x03, 0xff);   /* DDRA: out */
    c->write_cnxx(0x02, 0x07);   /* DDRB: BC1, BDIR, /RESET */
    c->write_cnxx(0x00, 0x04);
    mb_psg_write(c, 0, 0x80);    /* tone A: 0x180, 1022727 / 16 / 384 = 166 Hz */
    mb_psg_write(c, 1, 0x01);
    mb_psg_write(c, 7, 0x3e);    /* tone A on, the rest off */
    mb_psg_write(c, 8, 0x0f);    /* full volume */
    /* the level, each 0.1 ms for 0.3 s: a square wave */
    int flips = 0, high = 0, low = 1 << 30;
    int32_t last = c->sound_level();
    for (int i = 0; i < 3000; i++) {
        run_us(100);
        int32_t l = c->sound_level();
        if (l != last) flips++;
        if (l > high) high = l;
        if (l < low) low = l;
        last = l;
    }
    /* each flip may take two samples (one part way) */
    check(flips >= 98 && flips <= 2 * 102 && low == 0 && high > 5000,
          "the Mockingboard plays a 166 Hz tone (100 half waves in 0.3 s)");
    /* read the register back: port A in, BC1 */
    c->write_cnxx(0x03, 0x00);
    c->write_cnxx(0x00, 0x05);
    uint8_t v = c->read_cnxx(0x01);
    c->write_cnxx(0x00, 0x04);
    check(v == 0x0f, "and reads its sound chip's registers");
    /* its first 6522's T1 interrupts through the slot (the Apple III's first 6522's
       CA1, and PA4 of its second) */
    c->write_cnxx(0x0b, 0x40);   /* ACR: T1 free running */
    c->write_cnxx(0x0e, 0xc0);   /* IER: T1 */
    c->write_cnxx(0x04, 0x00);
    c->write_cnxx(0x05, 0x10);   /* 4096 ticks: 4 ms */
    run_us(3000);
    bool early = m.irq_mask != 0;
    run_us(2000);
    bool on = (m.irq_mask & 0x10) && !(via1_in_a(nullptr) & 0x10);
    c->read_cnxx(0x04);          /* clears T1's flag */
    check(!early && on && m.irq_mask == 0, "its 6522's timer interrupts through slot 4");
    a3_slot_set(4, nullptr, nullptr, 0);
}

/* runs the 6502 at PC until it reaches STOP (or a million instructions) */
static bool run_6502(uint16_t pc, uint16_t stop)
{
    m.cpu.pc = pc;
    for (int i = 0; i < 1000000; i++) {
        if (m.cpu.pc == stop) return true;
        m.core->execute_next(&m.cpu);
        step_devices();
    }
    return false;
}

/* calls the mouse firmware's routine at Cn00 + (CnOFS) with A, as an
   Apple II program does (X = Cn, Y = n0) */
static bool mouse_call(int slot, uint8_t ofs, uint8_t a)
{
    uint16_t cn = (uint16_t)(0xc000 | slot << 8);
    uint16_t entry = (uint16_t)(cn | m.mmu.read(cn | ofs));
    const uint8_t prog[] = {0x78, 0xa9, a, 0xa2, (uint8_t)(cn >> 8), 0xa0, (uint8_t)(slot << 4),
                            0x20, (uint8_t)entry, (uint8_t)(entry >> 8), 0x4c, 0x0a, 0x10};
    for (size_t i = 0; i < sizeof prog; i++) m.mmu.write((uint16_t)(0x1000 + i), prog[i]);
    m.cpu.sp_lo = 0xff;
    return run_6502(0x1000, 0x100a);
}

/* The Mouse Card's own firmware, on its 68705 and in its ROM, as an Apple
   II program uses it: INITMOUSE, SETMOUSE, then READMOUSE after the
   mouse has moved right and down with its button held. */
static void mouse_card(const char *dir)
{
    static uint8_t roms[4096];
    char path[512];
    snprintf(path, sizeof path, "%s/341-0270-c.4b", dir);
    FILE *f = fopen(path, "rb");
    bool ok = f && fread(roms, 1, 2048, f) == 2048;
    if (f) fclose(f);
    snprintf(path, sizeof path, "%s/341-0269.2b", dir);
    f = fopen(path, "rb");
    ok = ok && f && fread(roms + 2048, 1, 2048, f) == 2048;
    if (f) fclose(f);
    if (!ok) {
        printf("SKIP  units: the Mouse Card (no 341-0270-c.4b and 341-0269.2b in %s)\n", dir);
        return;
    }
    check(a3_slot_set(4, "mouse", roms, 4096) == 0, "the Mouse Card goes in slot 4");
    /* the 6502 at 1 MHz, I/O on, the true zero page and stack, RAM at
       F000-FFFF with an RTS at FF58 (where the firmware looks for one, as
       on an Apple II, to find its slot) */
    m.via_0_a = ENV_SLOWSPEED | ENV_IOENABLE | ENV_STACK1XX;
    m.via_0_b = 0;
    update_memory();
    m.mmu.write(0xff58, 0x60);
    run_us(20000);   /* the 68705 starts */
    bool calls = mouse_call(4, 0x19, 0) && mouse_call(4, 0x12, 1);   /* INITMOUSE, SETMOUSE on */
    a3_mouse(20, 10, 1);
    run_us(50000);
    calls = calls && mouse_call(4, 0x14, 0);   /* READMOUSE */
    int x = m.mmu.read(0x047c) | m.mmu.read(0x057c) << 8;
    int y = m.mmu.read(0x04fc) | m.mmu.read(0x05fc) << 8;
    uint8_t status = m.mmu.read(0x077c);
    check(calls && x > 0 && y > 0 && (status & 0x80),
          "the Mouse Card's firmware reads the mouse moving and its button");
    a3_slot_set(4, nullptr, nullptr, 0);
}

static bool load_rom(const char *dir, const char *name, uint8_t *to, size_t size)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    bool ok = f && fread(to, 1, size, f) == size;
    if (f) fclose(f);
    return ok;
}

/* A block read and written through a hard-disk card's own firmware, by
   its ProDOS block driver (entry Cn00 + CnFF; command, unit, buffer and
   block at 42-47), on a test image whose every byte is its block's
   number. */
static void hd_card_firmware(const char *dir, const char *card, const char *romname, size_t romsize)
{
    static uint8_t rom[8192];
    if (!load_rom(dir, romname, rom, romsize)) {
        printf("SKIP  units: the %s (no %s in %s)\n", card, romname, dir);
        return;
    }
    const char *image = "units-hd.img";
    FILE *f = fopen(image, "wb");
    for (int b = 0; b < 2048; b++)
        for (int i = 0; i < 512; i++) fputc(b & 0xff, f);
    fclose(f);
    char what[80];
    snprintf(what, sizeof what, "the %s goes in slot 4 with a hard disk", card);
    check(a3_slot_set(4, card, rom, (int)romsize) == 0 && a3_hd_mount(0, image, 0) == 0, what);
    m.via_0_a = ENV_SLOWSPEED | ENV_IOENABLE | ENV_STACK1XX;
    m.via_0_b = 0;
    update_memory();
    m.mmu.write(0xff58, 0x60);
    m.slots[4]->reset();
    uint16_t entry = (uint16_t)(0xc400 | m.mmu.read(0xc4ff));
    /* status, then read block 5 to 2000, then write it back as block 9 */
    const uint8_t prog[] = {0x78, 0x20, (uint8_t)entry, (uint8_t)(entry >> 8), 0x85, 0x30, 0x4c, 0x06, 0x10};
    for (size_t i = 0; i < sizeof prog; i++) m.mmu.write((uint16_t)(0x1000 + i), prog[i]);
    auto call = [&](uint8_t cmd, uint16_t block) {
        m.mmu.write(0x42, cmd); m.mmu.write(0x43, 0x40);
        m.mmu.write(0x44, 0x00); m.mmu.write(0x45, 0x20);
        m.mmu.write(0x46, (uint8_t)block); m.mmu.write(0x47, (uint8_t)(block >> 8));
        m.mmu.write(0x30, 0xee);
        m.cpu.sp_lo = 0xff;
        bool done = run_6502(0x1000, 0x1006);
        if (!done) return -1;
        return m.cpu.C ? 0x100 | m.cpu.a_lo : (int)m.mmu.read(0x30);
    };
    int st = call(0, 0);
    for (int i = 0; i < 512; i++) m.mmu.write((uint16_t)(0x2000 + i), 0x55);
    int rd = call(1, 5);
    bool same = true;
    for (int i = 0; i < 512; i++) same = same && m.mmu.read((uint16_t)(0x2000 + i)) == 5;
    int wr = call(2, 9);
    a3_slot_set(4, nullptr, nullptr, 0);
    f = fopen(image, "rb");
    uint8_t b[512];
    fseek(f, 9 * 512, SEEK_SET);
    bool written = fread(b, 1, 512, f) == 512;
    for (int i = 0; i < 512; i++) written = written && b[i] == 5;
    fclose(f);
    remove(image);
    if (!strcmp(card, "focusdrive")) {
        /* MAME 0.281 gives the same: no device connected ($28), from
           each call */
        check(st == 0x128 && rd == 0x128 && wr == 0x128,
              "its firmware's block driver says no device, as in MAME");
        return;
    }
    /* (MAME 0.281's read through the same call goes astray on the Apple
       ///: the status and the write are as there, the read is checked
       against the image) */
    check(st == 0 && rd == 0 && same, "its firmware reads a block");
    check(wr == 0 && written, "and writes one");
}

/* The Grafex-32's uPD7220: a sequence of commands (set up a 640x200
   graphics screen, write words in the four modes, draw lines, a
   rectangle, arcs, dots and a graphics character), then reads back. The
   picture and the values read are MAME 0.281's for the same writes to
   C0C0/C0C1 (-sl4 grafex): 1945 dots lit, FNV-1a hash 59493c6e. A3 a0 << 8 | byte. */
static const uint16_t grafex_seq[] = {
    0x100, 0x002, 0x026, 0x063, 0x00c, 0x007, 0x003, 0x0c8, 0x078, 0x16f, 0x147, 0x028,
    0x170, 0x000, 0x000, 0x080, 0x00c, 0x178, 0x0ff, 0x0ff, 0x146, 0x000, 0x16b, 0x149,
    0x000, 0x000, 0x000, 0x14a, 0x0ff, 0x0ff, 0x14c, 0x002, 0x027, 0x000, 0x120, 0x0ff,
    0x0ff, 0x149, 0x0c8, 0x000, 0x000, 0x14a, 0x0ff, 0x0ff, 0x14c, 0x002, 0x013, 0x000,
    0x120, 0x055, 0x0aa, 0x149, 0x002, 0x000, 0x000, 0x14a, 0x0ff, 0x0ff, 0x14c, 0x002,
    0x003, 0x000, 0x121, 0x00f, 0x0f0, 0x149, 0x040, 0x001, 0x000, 0x14a, 0x0ff, 0x0ff,
    0x14c, 0x002, 0x009, 0x000, 0x130, 0x081, 0x149, 0x0d6, 0x007, 0x040, 0x14c, 0x009,
    0x0c8, 0x000, 0x0c4, 0x03f, 0x0fc, 0x03e, 0x08c, 0x000, 0x16c, 0x149, 0x066, 0x009,
    0x040, 0x14c, 0x00a, 0x0c8, 0x000, 0x0c4, 0x03f, 0x0fc, 0x03e, 0x08c, 0x000, 0x16c,
    0x149, 0x039, 0x003, 0x000, 0x14c, 0x008, 0x078, 0x000, 0x0c4, 0x03f, 0x04c, 0x03f,
    0x03c, 0x000, 0x16c, 0x149, 0x071, 0x017, 0x040, 0x14c, 0x042, 0x003, 0x000, 0x063,
    0x000, 0x027, 0x000, 0x0ff, 0x03f, 0x063, 0x000, 0x16c, 0x149, 0x0af, 0x01a, 0x040,
    0x14c, 0x020, 0x023, 0x000, 0x031, 0x000, 0x062, 0x000, 0x0ff, 0x03f, 0x000, 0x000,
    0x16c, 0x149, 0x0af, 0x01a, 0x040, 0x14c, 0x021, 0x023, 0x000, 0x031, 0x000, 0x062,
    0x000, 0x0ff, 0x03f, 0x000, 0x000, 0x16c, 0x149, 0x0e2, 0x012, 0x060, 0x14c, 0x022,
    0x023, 0x000, 0x031, 0x000, 0x062, 0x000, 0x0ff, 0x03f, 0x000, 0x000, 0x16c, 0x149,
    0x0e2, 0x012, 0x060, 0x14c, 0x023, 0x023, 0x000, 0x031, 0x000, 0x062, 0x000, 0x0ff,
    0x03f, 0x000, 0x000, 0x16c, 0x149, 0x00f, 0x00b, 0x040, 0x14c, 0x024, 0x023, 0x000,
    0x031, 0x000, 0x062, 0x000, 0x0ff, 0x03f, 0x000, 0x000, 0x16c, 0x149, 0x00f, 0x00b,
    0x040, 0x14c, 0x025, 0x023, 0x000, 0x031, 0x000, 0x062, 0x000, 0x0ff, 0x03f, 0x000,
    0x000, 0x16c, 0x149, 0x0dc, 0x012, 0x020, 0x14c, 0x026, 0x023, 0x000, 0x031, 0x000,
    0x062, 0x000, 0x0ff, 0x03f, 0x000, 0x000, 0x16c, 0x149, 0x0dc, 0x012, 0x020, 0x14c,
    0x027, 0x023, 0x000, 0x031, 0x000, 0x062, 0x000, 0x0ff, 0x03f, 0x000, 0x000, 0x16c,
    0x178, 0x0a5, 0x05a, 0x149, 0x032, 0x01c, 0x0c0, 0x14c, 0x002, 0x007, 0x000, 0x16c,
    0x178, 0x018, 0x03c, 0x066, 0x07e, 0x066, 0x066, 0x066, 0x000, 0x146, 0x001, 0x149,
    0x0af, 0x00f, 0x0a0, 0x14c, 0x012, 0x007, 0x000, 0x008, 0x000, 0x168, 0x146, 0x000,
};

static void grafex(const char *pgm)
{
    a3_slot_set(4, "grafex", nullptr, 0);
    a3_power_on();
    A3Card *c = m.slots[4];
    for (uint16_t v : grafex_seq) c->write_c0nx(v >> 8, v & 0xff);
    const uint8_t *dots;
    int w, h;
    int on = a3_grafex_screen(&dots, &w, &h);
    uint32_t hash = 0x811c9dc5;
    int lit = 0;
    for (int i = 0; i < w * h; i++) { hash = (hash ^ dots[i]) * 0x01000193; lit += dots[i]; }
    if (pgm) {
        FILE *f = fopen(pgm, "wb");
        if (f) {
            fprintf(f, "P5\n%d %d\n255\n", w, h);
            for (int i = 0; i < w * h; i++) fputc(dots[i] ? 255 : 0, f);
            fclose(f);
        }
    }
    printf("grafex: %dx%d, on %d, %d dots, hash %08x\n", w, h, on, lit, hash);
    check(on == 1 && w == 640 && h == 200, "grafex: a 640x200 screen, on");
    check(lit == 1945 && hash == 0x59493c6e, "grafex: the picture is MAME's");
    /* RDAT: 4 words from (100,50); CURD */
    uint16_t ead = 50 * 40 + 6;
    const uint8_t cmds[] = {0x49, (uint8_t)ead, (uint8_t)(ead >> 8), 0x40, 0x4c, 0x02, 4, 0};
    for (int i = 0; i < 8; i++) c->write_c0nx(i == 0 || i == 4 ? 1 : 0, cmds[i]);
    c->write_c0nx(1, 0xa0);
    static const uint8_t rdat[8] = {0x30, 0, 0, 0, 0x03, 0, 0, 0};
    bool ok = true;
    for (int i = 0; i < 8; i++) ok = ok && c->read_c0nx(1) == rdat[i];
    check(ok, "grafex: RDAT reads MAME's words");
    c->write_c0nx(1, 0xe0);
    static const uint8_t curd[5] = {0xda, 0x07, 0x00, 0x10, 0x00};
    ok = true;
    for (int i = 0; i < 5; i++) ok = ok && c->read_c0nx(1) == curd[i];
    check(ok, "grafex: CURD reads MAME's cursor");
    check((c->read_c0nx(0) & 0x9f) == 0x0c, "grafex: status FIFO empty, drawing");
    a3_slot_set(4, "", nullptr, 0);
}

/* a blank 140K image with every sector's bytes = SEED + its number */
static bool make_dsk(const char *path, int seed)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    for (int s = 0; s < 560; s++)
        for (int i = 0; i < 256; i++) fputc((seed + s) & 0xff, f);
    return fclose(f) == 0;
}

/* Bits that pass the head in a second of reading or writing. */
static uint64_t bits_a_second(A3Drive &d, bool writing)
{
    uint64_t now = 1000, n = 0;
    d.set_enable(false, now);
    d.set_enable(true, now);
    d.read_position = d.head_position;
    for (int i = 0; i < 1022727 / 7; i++) {
        now += 7;
        uint64_t bits = d.fast_forward(now, writing);
        n += bits;
        while (bits--) d.read_pulse();
    }
    return n;
}

static void disk_drives()
{
    const char *dsk = "units-disk.dsk", *woz = "units-disk.woz";
    remove(woz);
    make_dsk(dsk, 1);
    static A3Drive d;
    check(d.mount(dsk, false), "disk: a 140K image mounts");
    uint64_t r = bits_a_second(d, false), w = bits_a_second(d, true);
    printf("disk: %llu bits a second read, %llu written\n", (unsigned long long)r, (unsigned long long)w);
    check(r >= 249995 && r <= 250005, "disk: read at 4 us a bit (250000 a second)");
    check(w >= 255675 && w <= 255685, "disk: written at 4 cycles a bit");
    d.bit_timing = 28;
    r = bits_a_second(d, false);
    check(r >= 285705 && r <= 285722, "disk: an image with 3.5 us bits is read at that");

    /* a save that doesn't fit: not taken for saved, and nothing half
       written left beside it; saved later, once there is room */
    d.bit_timing = 32;
    d.modified = true;
    d.writes++;
    struct rlimit old, small;
    getrlimit(RLIMIT_FSIZE, &old);
    small = old;
    small.rlim_cur = 100000;
    fflush(nullptr);
    void (*was)(int) = signal(SIGXFSZ, SIG_IGN);
    setrlimit(RLIMIT_FSIZE, &small);
    bool saved = d.flush();
    bool still = d.modified;
    setrlimit(RLIMIT_FSIZE, &old);
    signal(SIGXFSZ, was);
    struct stat st;
    check(!saved && still, "disk: a .dsk save on a full card isn't taken for saved");
    check(stat(woz, &st) != 0, "disk: and leaves no part of a .woz");
    d.writes++;
    check(d.flush() && !d.modified, "disk: saved once there is room");
    check(d.woz.save(woz) == 0, "disk: a .woz is saved");
    fflush(nullptr);
    signal(SIGXFSZ, SIG_IGN);
    setrlimit(RLIMIT_FSIZE, &small);
    int rc = d.woz.save(woz);
    setrlimit(RLIMIT_FSIZE, &old);
    signal(SIGXFSZ, was);
    check(rc != 0, "disk: a .woz save on a full card isn't taken for saved");
    d.unmount();
    const char *fresh = "units-disk.woz.new";
    check(stat(fresh, &st) != 0, "disk: and leaves nothing beside it");
    check(d.mount(woz, false), "disk: and the .woz that was there is still whole");
    d.unmount();
    /* the power gone between taking the old file away and the rename */
    rename(woz, fresh);
    check(d.mount(woz, false) && stat(fresh, &st) != 0,
          "disk: a .woz whose save was cut short at the end is found again");
    d.unmount();
    remove(woz);

    /* write protect, read by the access that ends write mode (DOS 3.2's
       INIT: LDA $C08D,X / LDA $C08E,X) */
    for (int ro = 0; ro < 2; ro++) {
        static A3Disk c;
        c.reset();
        c.drives[0].mount(dsk, ro != 0);
        uint64_t t = 1000;
        c.read(0x9, t);
        c.read(0xf, t += 4);          /* write mode */
        c.read(0xd, t += 1);
        uint8_t v = c.read(0xe, t += 1);
        check((v >> 7) == ro, ro ? "disk: write-protected, read straight from write mode"
                                 : "disk: writable, read straight from write mode");
        c.drives[0].modified = false;
        c.drives[0].unmount();
    }
    remove(dsk);
}

int main(int argc, char **argv)
{
    static uint8_t rom[4096];
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : nullptr;
    if (!f || fread(rom, 1, sizeof rom, f) != sizeof rom) {
        fprintf(stderr, "usage: units apple3.rom\n");
        return 2;
    }
    fclose(f);
    a3_init(rom, 256);
    disk_drives();
    clock_chip();
    t2_pulses();
    mid_frame();
    mockingboard();
    mouse_card(argc > 2 ? argv[2] : ".");
    hd_card_firmware(argc > 2 ? argv[2] : ".", "cmsscsi", "cms scsi ii interface card rom 3-1-90.bin", 8192);
    hd_card_firmware(argc > 2 ? argv[2] : ".", "focusdrive", "focusrom.bin", 4096);
    grafex(getenv("GRAFEX_PGM"));
    return failures ? 1 : 0;
}
