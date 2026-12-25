/*
 * BMApple3 - the Apple III's Disk III controller and up to four drives.
 *
 * The drive model (WOZ bit stream, head position, stepper detents) and the
 * logic state sequencer are adapted from GSSquared
 * (devices/floppy/Floppy_woz.cpp, Floppy525_woz.cpp,
 * devices/diskii/diskii_controller.hpp; Copyright (c) 2025-2026 Jawaid
 * Bazyar, GNU GPL version 3 or later). The Apple III drive selection
 * (C0D0-C0D7, C0EA/C0EB) follows MAME's appleiii_fdc_device (wozfdc.cpp,
 * BSD-3-Clause, R. Belmont, O. Galibert).
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#pragma once

#include <cstdint>
#include <string>

#include "util/woz.hpp"
#include "util/media.hpp"

class StateFile;

class A3Drive {
public:
    Woz woz;
    woz_track_t *cur_track = nullptr;
    media_descriptor media;
    bool mounted = false;
    bool modified = false;
    uint32_t writes = 0;          /* bits written since the image was loaded */
    uint32_t failed_at = ~0u;     /* writes when a save last failed */
    bool write_protect = false;
    bool enable = false;
    uint8_t phases = 0;          /* bit n = phase n */
    int16_t track = 0;           /* quarter track */
    int16_t max_tracks = 139;
    uint64_t last_cycle = 0;
    uint64_t read_position = 0;  /* 1/128 bit cell */
    uint64_t head_position = 0;
    uint32_t bit_timing = 32;       /* the image's bit cell, in 125 ns ticks */
    uint64_t read_remainder = 0;    /* of head_position, see fast_forward() */
    uint64_t random_bits = 0x5FCB9E767DC3523AULL;
    uint32_t window_bits = 0;
    uint64_t phase_settle_at = 0;   /* 0 = nothing pending */

    bool mount(const std::string &path, bool read_only);
    void unmount();
    bool flush();
    void set_enable(bool on, uint64_t now);
    void set_phases(uint8_t p, uint64_t now);
    void settle(uint64_t now);
    uint64_t fast_forward(uint64_t now, bool writing);
    uint8_t read_pulse();
    void write_pulse(uint8_t bit);
    uint8_t read_sense() const;
    void state(StateFile &s);   /* the head; the image by its path */
private:
    void update_track_ptr();
    void update_track();
};

class A3Disk {
public:
    static constexpr int DRIVES = 4;
    A3Drive drives[DRIVES];

    void reset();
    uint8_t read(int reg, uint64_t now);           /* C0E0-C0EF */
    void write(int reg, uint8_t data, uint64_t now);
    void control_dx(int reg, uint64_t now);        /* C0D0-C0D7 */
    void frame(uint64_t now);                      /* motor-off timer */
    int active_drive() const { return motor_on ? cur : -1; }
    void state(StateFile &s);

private:
    int cur = 0;
    uint8_t phases = 0;
    bool motor_latch = false;
    bool motor_on = false;
    uint64_t motor_off_at = 0;
    bool q6 = false, q7 = false;
    bool external_io_select = false;
    bool external_drive_select = true;
    uint8_t drvsel = 0;
    uint8_t data_register = 0;
    bool sequencer_state = false;

    void select(int drive, uint64_t now);
    void update_drive_sel(uint64_t now);
    void run_lss(uint64_t now);
    void decode(int reg, uint64_t now);
};
