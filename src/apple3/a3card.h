/*
 * BMApple3 - cards in the Apple III's four slots.
 *
 * A card answers in its slot's I/O space (C080 + slot * 16), its ROM page
 * (Cn00) and the shared C800-CFFF space, as MAME's device_a2bus_card_interface
 * does (src/devices/bus/a2bus/a2bus.h, BSD-3-Clause, R. Belmont).
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#pragma once

#include <cstdint>
#include "via6522.h"
#include "ay8910.h"
#include "m68705.h"
#include "upd7220.h"
#include <cstdio>
#include <string>
#include <vector>

class StateFile;

/* What the machine (apple3.cpp) gives the cards, as MAME's a2bus does:
   the slot's IRQ line (to the first 6522's CA1, and the second's PA4/PA5
   for slots 4 and 3), DMA (the card takes the bus: the 6502 stops, and the
   card reads and writes the Apple III's memory as the 6502 sees it), the
   time (28.636 MHz units, NClock.hpp) and the joystick. */
void a3bus_set_irq(int slot, bool on);
void a3bus_set_dma(int slot, bool on);
uint8_t a3bus_dma_read(uint16_t addr);
void a3bus_dma_write(uint16_t addr, uint8_t data);
uint64_t a3bus_time();          /* in A3BUS_HZ units */
static constexpr uint64_t A3BUS_HZ = 28636362;
uint8_t a3bus_paddle(int n);     /* 0-3: joystick 1 X, Y, joystick 2 X, Y; 0-255 */
uint8_t a3bus_buttons();         /* bit 0-3: joystick 1 buttons 1, 2, joystick 2's */
/* sound a card makes: a level (signed, about +-16384 at full) the machine
   adds to its own, as it is now */
void a3bus_sound_changed();
/* the mouse: where it has moved to (counting from 0) and its button */
void a3bus_mouse(int *x, int *y, bool *button);

class A3Card {
public:
    int slot = 0;
    virtual ~A3Card() = default;
    virtual const char *name() const = 0;
    virtual void reset() {}
    virtual uint8_t read_c0nx(uint8_t offset) { (void)offset; return 0xff; }
    virtual void write_c0nx(uint8_t offset, uint8_t data) { (void)offset; (void)data; }
    virtual uint8_t read_cnxx(uint8_t offset) { (void)offset; return 0xff; }
    virtual void write_cnxx(uint8_t offset, uint8_t data) { (void)offset; (void)data; }
    virtual uint8_t read_c800(uint16_t offset) { (void)offset; return 0xff; }
    virtual void write_c800(uint16_t offset, uint8_t data) { (void)offset; (void)data; }
    virtual bool take_c800() { return true; }
    virtual void flush() {}
    /* cards with a processor of their own run it up to the machine's time
       (28.636 MHz units, NClock.hpp) */
    virtual void run(uint64_t now) { (void)now; }
    /* saves or loads what the card holds (a3state.h) */
    virtual void state(StateFile &s) { (void)s; }
    /* /INH: a card that takes over addresses from the Apple III's memory
       (MAME's inh_check, read_inh_rom, write_inh_rom); asked before each
       memory access if uses_inh() */
    virtual bool uses_inh() const { return false; }
    virtual bool inh_check(uint16_t addr, bool write) { (void)addr; (void)write; return false; }
    virtual uint8_t read_inh(uint16_t addr) { (void)addr; return 0xff; }
    virtual void write_inh(uint16_t addr, uint8_t data) { (void)addr; (void)data; }
    /* a card that makes sound: its level now */
    virtual int32_t sound_level() { return 0; }
    /* a hard-disk card: its disks (0-1) */
    virtual class A3AtaDisk *hard_disk(int unit) { (void)unit; return nullptr; }
};

/* An ATA (IDE) hard disk on a raw image of 512-byte sectors, as a
   CompactFlash card is, or on a MAME CHD that isn't compressed (as MAME's
   chdman createhd makes them, and as MAME writes to them). Modelled on MAME's ata_hle_device_base and
   ata_mass_storage_device (src/devices/machine/atahle.cpp,
   atastorage.cpp, BSD-3-Clause, smf), without its timing: each command
   is done at once. */
class A3AtaDisk {
public:
    ~A3AtaDisk() { unmount(); }
    bool mount(const std::string &path, bool read_only);
    void unmount();
    bool mounted() const { return file != nullptr; }
    const std::string &path() const { return image; }
    void flush() { if (file) fflush(file); }

    /* task file, shared by the two drives on the cable */
    struct Regs {
        uint8_t error = 0, count = 1, sector = 1, cyl_lo = 0, cyl_hi = 0, dev_head = 0, features = 0;
    };
    uint8_t status() const;
    uint16_t read_data(Regs &r);
    void write_data(Regs &r, uint16_t data);
    void command(Regs &r, uint8_t cmd);
    void reset();
    /* a 512-byte block, for a SCSI disk */
    uint32_t blocks() const { return sectors; }
    bool read_block(uint32_t lba, uint8_t b[512]);
    bool write_block(uint32_t lba, const uint8_t b[512]);
    void state(StateFile &s);   /* the image by its path */

private:
    FILE *file = nullptr;
    std::string image;
    bool read_only = false;
    uint32_t sectors = 0;
    /* a MAME CHD (version 5, uncompressed): where each hunk of the disk is
       in the file (in hunks; 0: not there yet, read as zeros) */
    bool chd = false;
    uint32_t hunk_bytes = 0;
    uint64_t map_offset = 0;
    std::vector<uint32_t> map;
    uint16_t cyls = 0, heads = 0, spt = 0;
    uint8_t st = 0x50;           /* DRDY | DSC */
    uint16_t buffer[256];
    int pos = 0;                 /* words into buffer */
    int remaining = 0;           /* sectors left in this command */
    uint32_t lba = 0;
    bool writing = false;

    bool open_chd();
    long sector_offset(uint32_t lba, bool allocate);
    uint32_t current_lba(const Regs &r) const;
    void set_lba(Regs &r, uint32_t lba) const;
    bool read_sector(uint32_t lba);
    bool write_sector(uint32_t lba);
    void identify();
};

/* A card with two ATA drives on one cable (master and slave). */
class A3IdeCard : public A3Card {
public:
    static constexpr int UNITS = 2;
    A3AtaDisk disks[UNITS];
    A3AtaDisk::Regs regs;

    A3AtaDisk *hard_disk(int unit) override { return unit >= 0 && unit < UNITS ? &disks[unit] : nullptr; }
    void flush() override { for (auto &d : disks) d.flush(); }

protected:
    A3AtaDisk *selected() { return &disks[(regs.dev_head >> 4) & 1]; }
    uint16_t ata_read(int reg);
    void ata_write(int reg, uint16_t data);
    void ide_reset() { regs = A3AtaDisk::Regs(); for (auto &d : disks) d.reset(); }
    void ide_state(StateFile &s);
};

/* Rich Dreher's CFFA 2.0 CompactFlash card, 6502 firmware (cffa20ee02.bin,
   in MAME's a2cffa02.zip): MAME's a2bus_cffa2_6502_device
   (src/devices/bus/a2bus/a2cffa.cpp, BSD-3-Clause, R. Belmont). */
class A3Cffa2 : public A3IdeCard {
public:
    explicit A3Cffa2(const uint8_t rom[4096]);
    const char *name() const override { return "cffa2"; }
    void reset() override;
    uint8_t read_c0nx(uint8_t offset) override;
    void write_c0nx(uint8_t offset, uint8_t data) override;
    uint8_t read_cnxx(uint8_t offset) override { return eeprom[offset + slot * 0x100]; }
    uint8_t read_c800(uint16_t offset) override { return eeprom[offset + 0x800]; }
    void write_c800(uint16_t offset, uint8_t data) override;
    void state(StateFile &s) override;

private:
    uint8_t eeprom[0x1000];
    uint16_t lastdata = 0, lastreaddata = 0;
    bool writeprotect = true, inwritecycle = false;
};

/* Parsons Engineering's Focus Drive, an IDE card (focusrom.bin, in MAME's
   a2focdrv.zip): MAME's a2bus_focusdrive_device (src/devices/bus/a2bus/
   a2zipdrive.cpp, BSD-3-Clause, R. Belmont). */
class A3FocusDrive : public A3IdeCard {
public:
    explicit A3FocusDrive(const uint8_t rom[4096]);
    const char *name() const override { return "focusdrive"; }
    void reset() override;
    uint8_t read_c0nx(uint8_t offset) override;
    void write_c0nx(uint8_t offset, uint8_t data) override;
    uint8_t read_cnxx(uint8_t offset) override { return rom[offset + slot * 0x100]; }
    uint8_t read_c800(uint16_t offset) override { return rom[(offset & 0x7ff) + 0x800]; }
    void state(StateFile &s) override;

private:
    uint8_t rom[0x1000];
    uint16_t lastdata = 0;
};

/* Titan's /// Plus II: in the Apple II emulation, a 128K language card
   (D000-FFFF, by the Apple II's C08x switches) and the Apple II's game
   I/O (C060-C06F, here the Apple III's joystick). It has no ROM: a read
   of its Cnxx space turns it on. MAME's a2bus_titan3plus2_device
   (src/devices/bus/a2bus/titan3plus2.cpp, BSD-3-Clause, R. Belmont, from
   Rob Justice's reverse engineering). */
class A3Titan3Plus2 : public A3Card {
public:
    A3Titan3Plus2();
    const char *name() const override { return "titan3plus2"; }
    void reset() override;
    uint8_t read_cnxx(uint8_t offset) override { (void)offset; enabled = true; return 0xff; }
    uint8_t read_c800(uint16_t offset) override { (void)offset; return 0; }   /* as MAME */
    bool uses_inh() const override { return true; }
    bool inh_check(uint16_t addr, bool write) override;
    uint8_t read_inh(uint16_t addr) override;
    void write_inh(uint16_t addr, uint8_t data) override;
    void state(StateFile &s) override;

private:
    enum { INH_READ = 1, INH_WRITE = 2 };
    uint8_t ram[128 * 1024];
    int inh_state = 0, last_offset = -1;
    uint32_t dxxx_bank = 0, main_bank = 0;
    bool enabled = false;
    uint64_t paddle_end[4] = {0, 0, 0, 0};

    void do_io(int offset);
};

/* Microsoft's SoftCard ///: a Z80 at 2 MHz that runs CP/M in the Apple
   ///'s own memory, holding the bus (DMA) while it runs; a mapping PROM
   (softcard3.rom, in MAME's softcard3.zip) places its 64K in the ///'s.
   The 6502 starts it by reading FFFC, the Z80 hands back by writing to
   port 0, and a 5 Hz timer stops it if it doesn't. MAME's
   a2bus_softcard3_device (src/devices/bus/a2bus/softcard3.cpp,
   BSD-3-Clause, R. Belmont and Rob Justice). */
class A3SoftCard3 : public A3Card {
public:
    explicit A3SoftCard3(const uint8_t rom[256]);
    ~A3SoftCard3() override;
    const char *name() const override { return "softcard3"; }
    void reset() override;
    uint8_t read_c0nx(uint8_t offset) override { (void)offset; return 0x50; }
    void write_c0nx(uint8_t offset, uint8_t data) override;
    uint8_t read_cnxx(uint8_t offset) override { (void)offset; return 0; }   /* as MAME */
    bool take_c800() override { return false; }
    bool uses_inh() const override { return true; }
    bool inh_check(uint16_t addr, bool write) override
    { return enable_fffx && !write && (addr == 0xfffc || addr == 0xfffd); }
    uint8_t read_inh(uint16_t addr) override;
    void run(uint64_t now) override;
    void state(StateFile &s) override;

    /* for the Z80's callbacks */
    uint8_t mem_r(uint16_t a) { return enabled ? a3bus_dma_read((uint16_t)((a & 0xff) | (prom[a >> 8] << 8))) : 0xff; }
    void mem_w(uint16_t a, uint8_t d) { if (enabled) a3bus_dma_write((uint16_t)((a & 0xff) | (prom[a >> 8] << 8)), d); }
    void stop();

private:
    uint8_t prom[0x100];
    struct z80 *cpu;
    bool enabled = false, reset_z80 = false, enable_fffx = false;
    uint64_t timer_end = 0;      /* the supervision timer (0: off) */
    uint64_t last = 0, frac = 0;
    bool started = false;
};

/* Sweet Micro Systems' Mockingboard: two 6522s, each driving an
   AY-3-8913 sound chip, in the card's Cnxx space (Cn00-Cn7F the first,
   Cn80-CnFF the second); their timers interrupt through the slot. The
   SC-01 speech chip of MAME's model is left out. MAME's
   a2bus_mockingboard_device (src/devices/bus/a2bus/a2mockingboard.cpp,
   BSD-3-Clause, R. Belmont). MAME calls it experimental on the Apple ///. */
class A3Mockingboard : public A3Card {
public:
    A3Mockingboard();
    const char *name() const override { return "mockingboard"; }
    void reset() override;
    uint8_t read_cnxx(uint8_t offset) override;
    void write_cnxx(uint8_t offset, uint8_t data) override;
    uint8_t read_c800(uint16_t offset) override { (void)offset; return 0; }   /* as MAME */
    void run(uint64_t now) override;
    int32_t sound_level() override { return level; }
    void state(StateFile &s) override;

    /* for the 6522s' callbacks */
    Via6522 via[2];
    Ay8910 psg[2];
    uint8_t porta[2] = {0, 0};
    void irq_changed();

private:
    uint64_t via_last = 0, psg_last = 0;
    bool started = false;
    int32_t level = 0;
    void sync(uint64_t now);
};

/* Apple's Mouse Card for the Apple II: a 68705 microcontroller that
   follows the mouse, talking to the 6502 through a 6821 PIA, and a 2K
   EPROM paged into Cnxx by the PIA (341-0269.2b and 341-0270-c.4b, in
   MAME's a2mouse.zip). MAME's a2bus_mouse_device (src/devices/bus/a2bus/
   mouse.cpp, BSD-3-Clause, R. Belmont and Vas Crabb), with the parts of
   its pia6821_device (src/devices/machine/6821pia.cpp, BSD-3-Clause)
   the card uses: its interrupt lines aren't wired. */
class A3Mouse : public A3Card {
public:
    A3Mouse(const uint8_t eprom[0x800], const uint8_t mcu_rom[0x800]);
    const char *name() const override { return "mouse"; }
    void reset() override;
    uint8_t read_c0nx(uint8_t offset) override;
    void write_c0nx(uint8_t offset, uint8_t data) override;
    uint8_t read_cnxx(uint8_t offset) override { return rom[offset | rom_bank]; }
    uint8_t read_c800(uint16_t offset) override { (void)offset; return 0; }   /* as MAME */
    void run(uint64_t now) override { sync(now); }
    void state(StateFile &s) override;

    /* for the 68705's callbacks */
    void mcu_port_w(int port, uint8_t data);
    uint8_t mcu_port_r(int port);

private:
    uint8_t rom[0x800];
    M68705P3 mcu;
    uint16_t rom_bank = 0;
    uint8_t port_a_in = 0xff, port_b_in = 0;
    int16_t last[2] = {0, 0}, count[2] = {0, 0};
    /* the PIA */
    uint8_t out_a = 0, ddr_a = 0, ctl_a = 0, in_a = 0xff;
    uint8_t out_b = 0, ddr_b = 0, ctl_b = 0, in_b = 0;
    bool started = false;

    void sync(uint64_t now);
    void pia_out_a();
    void pia_out_b();
    void update_axis(int axis, uint8_t dir, uint8_t clk);
};

/* A SCSI hard disk on the CMS card's bus: MAME's nscsi_harddisk_device
   and nscsi_full_device (src/devices/bus/nscsi/hd.cpp, src/devices/
   machine/nscsi_bus.cpp, BSD-3-Clause, O. Galibert), with no delays. */
class A3ScsiDisk {
public:
    A3AtaDisk disk;
    int id = 6;
    uint32_t ctrl = 0;   /* the lines it drives */
    uint8_t data = 0;
    void reset_bus();
    /* the bus has changed: returns true if it changed its lines */
    bool step(uint32_t bus_ctrl, uint8_t bus_data);
    void state(StateFile &s);

private:
    enum { IDLE, SEL_WAIT_SEL_0, NEXT_CONTROL, WAIT_DATA_IN, WAIT_DATA_OUT, WAIT_MSG, WAIT_CMD };
    enum { SUB_NONE, RECV_ACK_1, RECV_ACK_0, SEND_ACK_1, SEND_ACK_0 };
    enum { BC_MSG_OR_COMMAND, BC_STATUS, BC_DATA_IN, BC_DATA_OUT, BC_MESSAGE_1, BC_BUS_FREE };
    enum { BUF_MAIN, BUF_SENSE, BUF_BLOCKS };
    int st = IDLE, sub = SUB_NONE;
    struct Control { int action, p1, p2; };
    Control controls[8];
    int c_read = 0, c_write = 0;
    uint8_t cmdbuf[256];
    uint8_t sense_buf[18];
    uint8_t block[512];
    int buf_id = BUF_MAIN;
    uint32_t buf_size = 0, buf_pos = 0;
    uint32_t lba = 0, cur_lba = 0xffffffff;

    void push(int action, int p1 = 0, int p2 = 0);
    void recv_byte();
    void send_byte(uint8_t b);
    uint8_t get_data(uint32_t pos);
    void put_data(uint32_t pos, uint8_t b);
    void command();
    void status_complete(uint8_t status);
    void set_sense(uint8_t key, uint8_t asc, uint8_t ascq = 0);
};

/* CMS's SCSI II card (ROM "cms scsi ii interface card rom 3-1-90.bin", in
   MAME's cmsscsi.zip): an NCR 5380 and 2K of RAM, with a SCSI disk at ID 6
   (and a second at ID 5). MAME's a2bus_cmsscsi_device and ncr5380_device
   (src/devices/bus/a2bus/cmsscsi.cpp, src/devices/machine/ncr5380.cpp,
   BSD-3-Clause, R. Belmont, Patrick Mackinlay), its timed steps done at
   once. */
class A3CmsScsi : public A3Card {
public:
    static constexpr int UNITS = 2;
    explicit A3CmsScsi(const uint8_t rom[0x2000]);
    const char *name() const override { return "cmsscsi"; }
    void reset() override;
    uint8_t read_c0nx(uint8_t offset) override;
    void write_c0nx(uint8_t offset, uint8_t data) override;
    uint8_t read_cnxx(uint8_t offset) override { return rom[offset + slot * 0x100 + 0x1800]; }
    uint8_t read_c800(uint16_t offset) override { return offset < 0x80 ? ram[offset] : rom[offset + rombank]; }
    void write_c800(uint16_t offset, uint8_t data) override { if (offset < 0x80) ram[offset] = data; }
    A3AtaDisk *hard_disk(int unit) override { return unit >= 0 && unit < UNITS ? &targets[unit].disk : nullptr; }
    void flush() override { for (auto &t : targets) t.disk.flush(); }
    void state(StateFile &s) override;

private:
    uint8_t rom[0x2000];
    uint8_t ram[0x800];
    uint16_t rombank = 0;
    A3ScsiDisk targets[UNITS];
    /* the 5380 */
    enum { IDLE, ARB_BUS_FREE, ARB_START, ARB_EVALUATE, DMA_IN_REQ, DMA_IN_ACK, DMA_OUT_DRQ, DMA_OUT_REQ, DMA_OUT_ACK };
    int ncr_state = IDLE;
    uint8_t odata = 0, icmd = 0, mode = 0, tcmd = 0, bas = 0, idata = 0;
    uint32_t scsi_ctrl = 0;      /* the bus as it last saw others change it */
    uint32_t ini_ctrl = 0;       /* the lines it drives */
    uint8_t ini_data = 0;
    bool irq = false, drq = false, timer = false;
    uint32_t seen_targets = 0;   /* the targets' lines when it was last told */

    uint32_t bus_ctrl() const;
    uint8_t bus_data() const;
    void ncr_reset();
    void ini_ctrl_w(uint32_t lines, uint32_t mask);
    void ini_data_w(uint8_t d) { ini_data = d; }
    void scsi_data_w(uint8_t d);
    void ctrl_changed();
    int state_step();
    void set_irq(bool on) { irq = on; if (on) bas |= 0x10; else bas &= ~0x10; }
    void set_drq(bool on) { drq = on; if (on) bas |= 0x40; else bas &= ~0x40; }
    void settle();
    uint8_t ncr_read(int reg);
    void ncr_write(int reg, uint8_t data);
};

/* ThunderWare's ThunderClock Plus: a uPD1990AC clock chip read a bit at a
   time through C0n0 (ROM "thunderclock plus rom.bin", in MAME's
   a2thunpl.zip). MAME's a2bus_thunderclock_device and upd1990a_device
   (src/devices/bus/a2bus/a2thunderclock.cpp, src/devices/machine/
   upd1990a.cpp, BSD-3-Clause, R. Belmont, Curt Coder), with the host's
   time: setting the clock is ignored, as the Pi keeps the time. */
class A3ThunderClock : public A3Card {
public:
    explicit A3ThunderClock(const uint8_t rom[2048]);
    const char *name() const override { return "thclock"; }
    void reset() override { data_out = 0; }
    uint8_t read_c0nx(uint8_t offset) override { (void)offset; return (uint8_t)(data_out << 7); }
    void write_c0nx(uint8_t offset, uint8_t data) override;
    uint8_t read_cnxx(uint8_t offset) override { return rom[offset]; }
    uint8_t read_c800(uint16_t offset) override { return rom[offset & 0x7ff]; }
    void state(StateFile &s) override;

private:
    uint8_t rom[0x800];
    uint8_t shift_reg[5] = {0, 0, 0, 0, 0};
    int mode = 0, data_in = 0, data_out = 0, stb = 0, clk = 0;
    void strobe();
};


/* PCPI's Applicard: a 6 MHz Z80 with 64K of its own, talking to the
   Apple III through two mailbox bytes, for CP/M (ROM applicard-v9.bin, in
   MAME's a2aplcrd.zip). MAME's a2bus_applicard_device
   (src/devices/bus/a2bus/a2applicard.cpp, BSD-3-Clause, R. Belmont); the
   Z80 is superzazu's (third_party/z80, MIT). */
struct z80;
class A3Applicard : public A3Card {
public:
    explicit A3Applicard(const uint8_t rom[2048]);
    ~A3Applicard() override;
    const char *name() const override { return "applicard"; }
    void reset() override;
    uint8_t read_c0nx(uint8_t offset) override;
    void write_c0nx(uint8_t offset, uint8_t data) override;
    bool take_c800() override { return false; }
    void run(uint64_t now) override;
    void state(StateFile &s) override;

    /* for the Z80's callbacks */
    uint8_t mem_r(uint16_t a) const { return (a < 0x8000 && rom_at_zero) ? rom[a & 0x7ff] : ram[a]; }
    void mem_w(uint16_t a, uint8_t d) { if (a >= 0x8000 || !rom_at_zero) ram[a] = d; }
    uint8_t io_r(uint8_t port);
    void io_w(uint8_t port, uint8_t data);

private:
    uint8_t rom[0x800];
    uint8_t *ram;
    struct z80 *cpu;
    bool rom_at_zero = true, z80stat = false, stat6502 = false;
    uint8_t toz80 = 0, to6502 = 0;
    uint64_t last = 0, frac = 0;
    bool started = false;
};

/* Ray Dahlby's Grafex-32 graphics card (Radio-Electronics, 1986): a
   uPD7220 with 128K words of display memory, its two registers at C0n0
   and C0n1 (A0; A1 would switch the monitor between the Apple and the
   card, not wired here either) and a screen of its own, white on black.
   MAME's a2bus_grafex_device (src/devices/bus/a2bus/grafex.cpp,
   BSD-3-Clause). No ROM. */
class A3Grafex : public A3Card {
public:
    A3Grafex() : gdc(0x20000) {}
    const char *name() const override { return "grafex"; }
    uint8_t read_c0nx(uint8_t offset) override;
    void write_c0nx(uint8_t offset, uint8_t data) override { gdc.write(offset & 1, data); }
    uint8_t read_cnxx(uint8_t offset) override { (void)offset; return 0; }   /* as MAME */
    uint8_t read_c800(uint16_t offset) override { (void)offset; return 0; }
    void state(StateFile &s) override;
    Upd7220 gdc;
};
