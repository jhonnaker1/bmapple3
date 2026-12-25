/*
 * BMApple3 - Disk III controller and drives. See a3disk.h for credits.
 *
 * Time ("now") is counted in 1.0227 MHz cycles, the Disk II bit cell being
 * four of them, whatever speed the Apple III's CPU runs at.
 */
#include "a3disk.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <sys/stat.h>

#include "util/woz_nibblizer_525.hpp"
#include "a3state.h"

static constexpr uint64_t FP_SHIFT = 7;          /* 1/128 bit cell */
static constexpr uint64_t FP_MUL = 128;
static constexpr uint64_t PHASE_SETTLE = 520;    /* cycles, as GSSquared */
static constexpr uint64_t MOTOR_OFF_DELAY = 1022727;  /* one second */
/* Reading: 1/128 bit cells a cycle are READ_NUM / (READ_DEN * the image's
   bit cell in 125 ns ticks); a cycle is 28 / 28636362 s. */
static constexpr uint64_t READ_NUM = FP_MUL * 8000000 * 28;
static constexpr uint64_t READ_DEN = 28636362;

/* ------------------------------------------------------------------ drive */

static bool ends_with(const std::string &s, const char *ext)
{
    size_t n = strlen(ext);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[s.size() - n + i];
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c != ext[i]) return false;
    }
    return true;
}

/* A volume directory's first block (SOS and ProDOS: block 2) at OFF in
   the image: no previous block, a volume header (storage type F) with a
   name of letters, digits and dots. */
static bool volume_header_at(const uint8_t *d, size_t off)
{
    if (d[off] != 0 || d[off + 1] != 0) return false;
    uint8_t st = d[off + 4];
    int len = st & 0x0f;
    if ((st >> 4) != 0x0f || len == 0) return false;
    for (int i = 0; i < len; i++) {
        uint8_t c = d[off + 5 + i];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.')) return false;
    }
    return true;
}

/* A 140K image's sector order: .po is ProDOS order and .do DOS order, but
   .dsk images are either; their block 2 tells (as MAME's ap2_dsk looks at
   the contents). Block 2 is ProDOS-order sectors 4 and 5: at 0x400 in a
   ProDOS-order image, DOS sectors 11 and 10 (0xB00) in a DOS-order one. */
static media_interleave_t guess_order(const std::string &path)
{
    if (ends_with(path, ".po") || ends_with(path, ".prodos")) return INTERLEAVE_PO;
    if (ends_with(path, ".do")) return INTERLEAVE_DO;
    static uint8_t d[0x1000];
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return INTERLEAVE_DO;
    size_t n = fread(d, 1, sizeof d, f);
    fclose(f);
    if (n == sizeof d) {
        if (volume_header_at(d, 0x400)) return INTERLEAVE_PO;
        if (volume_header_at(d, 0xb00)) return INTERLEAVE_DO;
    }
    return INTERLEAVE_DO;
}

bool A3Drive::mount(const std::string &path, bool read_only)
{
    if (mounted) unmount();

    media = media_descriptor();
    media.filename = path;
    size_t slash = path.find_last_of('/');
    media.filestub = slash == std::string::npos ? path : path.substr(slash + 1);
    media.write_protected = read_only;

    /* a .woz whose save the power cut between taking the old file away and
       giving the new one its name (Woz::save()) */
    struct stat st;
    std::string saved = path + ".new";
    if (ends_with(path, ".woz") && stat(path.c_str(), &st) != 0
        && stat(saved.c_str(), &st) == 0 && rename(saved.c_str(), path.c_str()) == 0)
        fprintf(stderr, "BMApple3: %s recovered from %s\n", path.c_str(), saved.c_str());

    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    uint8_t magic[4] = {0};
    fseek(f, 0, SEEK_SET);
    fread(magic, 1, 4, f);
    fclose(f);
    media.file_size = size;
    media.data_size = size;

    int rc;
    if (!memcmp(magic, "WOZ", 3)) {
        media.media_type = MEDIA_WOZ;
        rc = woz.load(path);
    } else if (size == 143360) {
        media.media_type = MEDIA_NYBBLE;
        media.block_size = 256;
        media.block_count = 560;
        media.interleave = guess_order(path);
        Woz_Nibblizer_525 nib;
        rc = nib.import_block_image(woz, &media);
    } else if (size == 232960) {
        media.media_type = MEDIA_PRENYBBLE;
        Woz_Nibblizer_525 nib;
        rc = nib.import_block_image(woz, &media);
    } else {
        return false;
    }
    if (rc != 0) return false;

    if (media.media_type == MEDIA_WOZ && woz.image().info.write_protected)
        media.write_protected = true;
    write_protect = media.write_protected;

    int hi = -1;
    for (int q = 0; q < 160; q++)
        if (woz.image().tmap[q] != 0xFF) hi = q;
    max_tracks = (int16_t)((hi + 1 > 140 ? hi + 1 : 140) - 1);
    if (track > max_tracks) track = max_tracks;

    bit_timing = woz.image().info.optimal_bit_timing;
    if (!bit_timing) bit_timing = 32;

    read_position = head_position = read_remainder = 0;
    cur_track = nullptr;
    update_track_ptr();
    mounted = true;
    modified = false;
    writes = 0;
    failed_at = ~0u;
    return true;
}

void A3Drive::unmount()
{
    if (mounted && modified) flush();
    woz = Woz{};
    cur_track = nullptr;
    mounted = false;
    modified = false;
    max_tracks = 139;
    read_position = head_position = read_remainder = 0;
}

bool A3Drive::flush()
{
    if (!mounted || !modified || write_protect) return false;
    /* a save that failed isn't tried again until the disk is written to */
    if (failed_at == writes) return false;
    int rc;
    if (media.media_type == MEDIA_NYBBLE) {
        Woz_Nibblizer_525 nib;
        rc = nib.export_block_image(woz, &media);
        if (rc != 0) {
            /* tracks a 140K image can't hold (a disk test's pattern, a copy
               protection's format): kept as a bit-stream image beside it,
               which holds anything, and used from now on; the .dsk stays
               as it was */
            std::string path = media.filename;
            size_t dot = path.find_last_of('.');
            size_t slash = path.find_last_of('/');
            if (dot != std::string::npos && (slash == std::string::npos || dot > slash))
                path.erase(dot);
            path += ".woz";
            if (woz.save(path) == 0) {
                fprintf(stderr, "BMApple3: %s can't hold what was written: saved as %s\n",
                        media.filestub.c_str(), path.c_str());
                media.filename = path;
                slash = path.find_last_of('/');
                media.filestub = slash == std::string::npos ? path : path.substr(slash + 1);
                media.media_type = MEDIA_WOZ;
                rc = 0;
            }
        }
    } else if (media.media_type == MEDIA_WOZ) {
        rc = woz.save(media.filename);
    } else {
        return false;
    }
    if (rc == 0) {
        modified = false;
    } else {
        failed_at = writes;
        fprintf(stderr, "BMApple3: the changes to %s can't be saved\n", media.filestub.c_str());
    }
    return rc == 0;
}

void A3Drive::update_track_ptr()
{
    uint64_t old_bits = cur_track ? cur_track->bit_count : 0;
    cur_track = woz.get_track_ptr(track);
    uint64_t new_bits = cur_track ? cur_track->bit_count : 0;
    if (new_bits && old_bits)
        /* (a double: 32-bit ARM has no 128-bit integers; the position is
           well under 2^53) */
        head_position = (uint64_t)((double)head_position * (double)new_bits / (double)old_bits);
    if (new_bits)
        head_position %= new_bits * FP_MUL;
    read_position = head_position;
}

void A3Drive::set_enable(bool on, uint64_t now)
{
    if (on && !enable) last_cycle = now;
    enable = on;
}

void A3Drive::set_phases(uint8_t p, uint64_t now)
{
    phases = p;
    phase_settle_at = now + PHASE_SETTLE;
}

/* phase bits -> detent 0..7 (-1 = no net force), as GSSquared */
static const int8_t detent_from_phases[16] = {
    -1, 0, 2, 1, 4, -1, 3, 2, 6, 7, -1, 0, 5, 6, 4, -1
};

void A3Drive::settle(uint64_t now)
{
    if (phase_settle_at && now >= phase_settle_at) {
        phase_settle_at = 0;
        update_track();
    }
}

void A3Drive::update_track()
{
    int cur = track;
    int cur_phase = cur % 8;
    int detent = detent_from_phases[phases & 15];
    if (detent < 0 || detent == cur_phase) return;
    int add = (detent - cur_phase) & 7;
    int sub = (cur_phase - detent) & 7;
    if (add == sub) return;
    if (sub < add) track -= sub; else track += add;
    if (track < 0) track = 0;
    if (track > max_tracks) track = max_tracks;
    if (track != cur) update_track_ptr();
}

/* Turns the disk to NOW, and returns how many bits have passed the head.
   Reading, a bit cell is the image's own (4 us for 32 ticks of 125 ns, a
   little more than 4 cycles); writing, the controller puts a bit down
   every 4 cycles exactly. As GSSquared. */
uint64_t A3Drive::fast_forward(uint64_t now, bool writing)
{
    uint64_t elapsed = now - last_cycle;
    last_cycle = now;
    if (!enable) return 0;

    const uint64_t MAX_BITS = 32;
    if (writing) {
        head_position += elapsed * (FP_MUL / 4);
        read_remainder = 0;
    } else {
        if (elapsed > 500000000) elapsed = 500000000;   /* no overflow below */
        const uint64_t den = READ_DEN * bit_timing;
        const uint64_t scaled = elapsed * READ_NUM + read_remainder;
        head_position += scaled / den;
        read_remainder = scaled % den;
    }

    if (!cur_track || !cur_track->bit_count) {
        uint64_t bits = (head_position >> FP_SHIFT) - (read_position >> FP_SHIFT);
        if (bits > MAX_BITS) {
            read_position = ((head_position >> FP_SHIFT) - MAX_BITS) * FP_MUL;
            bits = MAX_BITS;
        }
        return bits;
    }
    uint64_t track_bits = cur_track->bit_count;
    uint64_t bits = ((head_position >> FP_SHIFT) - (read_position >> FP_SHIFT)) % track_bits;
    if (bits > MAX_BITS) {
        uint64_t head_bit = (head_position >> FP_SHIFT) % track_bits;
        read_position = ((head_bit + track_bits - MAX_BITS) % track_bits) * FP_MUL;
        bits = MAX_BITS;
    }
    return bits;
}

uint8_t A3Drive::read_pulse()
{
    uint8_t bit = 0;
    if (enable && cur_track && cur_track->bit_count) {
        uint64_t bi = (read_position >> FP_SHIFT) % cur_track->bit_count;
        bit = (cur_track->bits[bi >> 3] >> (7 - (bi & 7))) & 1;
    }
    window_bits = (window_bits << 1) | bit;
    /* four zeros: the amplifier makes noise. Not with no disk in the drive:
       the boot ROM tells an empty drive by a data register that never
       changes (MAME's empty drive gives no flux either). */
    if (mounted && (window_bits & 0x0F) == 0) {
        random_bits = (random_bits << 1) | (random_bits >> 63);
        bit = random_bits & 1;
    }
    read_position += FP_MUL;
    if (cur_track && cur_track->bit_count)
        read_position %= cur_track->bit_count * FP_MUL;
    return bit;
}

void A3Drive::write_pulse(uint8_t bit)
{
    if (enable && mounted && !write_protect) {
        if (!cur_track) {
            woz_image_t &img = woz.image();
            if (track >= 0 && track < 160 && img.tracks.size() < 160) {
                woz_track_t t;
                t.bit_count = 51150;
                for (auto &o : img.tracks) if (o.bit_count > t.bit_count) t.bit_count = o.bit_count;
                t.bits.assign((t.bit_count + 7) / 8, 0);
                img.tmap[track] = (uint8_t)img.tracks.size();
                img.tracks.push_back(std::move(t));
                update_track_ptr();
            }
        }
        if (cur_track && cur_track->bit_count) {
            uint64_t bi = (read_position >> FP_SHIFT) % cur_track->bit_count;
            uint8_t mask = (uint8_t)(1u << (7 - (bi & 7)));
            if (bit & 1) cur_track->bits[bi >> 3] |= mask;
            else cur_track->bits[bi >> 3] &= (uint8_t)~mask;
            modified = true;
            writes++;
        }
    }
    read_position += FP_MUL;
    if (cur_track && cur_track->bit_count)
        read_position %= cur_track->bit_count * FP_MUL;
}

uint8_t A3Drive::read_sense() const
{
    /* no disk, or phase 1 on: the write-protect sensor reads 1 */
    if (!mounted || (phases & 2)) return 1;
    return write_protect ? 1 : 0;
}

/* ------------------------------------------------------------- controller */

void A3Disk::reset()
{
    for (auto &d : drives) {
        d.enable = false;
        d.phases = 0;
        d.phase_settle_at = 0;
    }
    cur = 0;
    phases = 0;
    motor_latch = motor_on = false;
    motor_off_at = 0;
    q6 = q7 = false;
    external_io_select = false;
    external_drive_select = true;
    drvsel = 0;
    data_register = 0;
    sequencer_state = false;
}

void A3Disk::select(int drive, uint64_t now)
{
    if (drive == cur) return;
    run_lss(now);
    if (motor_on) {
        drives[cur].set_enable(false, now);
        drives[drive].set_enable(true, now);
    }
    cur = drive;
    drives[cur].set_phases(phases, now);
}

void A3Disk::update_drive_sel(uint64_t now)
{
    int d = external_io_select ? (drvsel & 3) : 0;
    select(d, now);
}

void A3Disk::control_dx(int reg, uint64_t now)
{
    switch (reg & 7) {
    case 0: drvsel &= ~1; break;
    case 1: drvsel |= 1; break;
    case 2: drvsel &= ~2; break;
    case 3: drvsel |= 2; break;
    default: break;   /* enable 1 / side 2: nothing to do */
    }
    update_drive_sel(now);
}

void A3Disk::run_lss(uint64_t now)
{
    A3Drive &d = drives[cur];
    d.settle(now);
    if (!motor_on) {
        d.last_cycle = now;
        return;
    }
    uint64_t bits = d.fast_forward(now, q7);
    for (uint64_t i = 0; i < bits; i++) {
        if (!q7 && !q6) {
            uint8_t bit = d.read_pulse();
            if (data_register & 0x80) {
                if (!sequencer_state) {
                    sequencer_state = bit;
                } else {
                    sequencer_state = false;
                    data_register = 0x02 | bit;
                }
            } else {
                data_register = (uint8_t)((data_register << 1) | bit);
            }
        } else if (!q7 && q6) {
            d.read_pulse();
            data_register = (uint8_t)((data_register >> 1) | (d.read_sense() << 7));
            sequencer_state = false;
        } else {
            d.write_pulse((data_register >> 7) & 1);
            data_register = (uint8_t)(data_register << 1);
            sequencer_state = false;
        }
    }
}

void A3Disk::decode(int reg, uint64_t now)
{
    reg &= 15;
    if (reg < 8) {
        uint8_t bit = 1 << (reg >> 1);
        if (reg & 1) phases |= bit; else phases &= ~bit;
        drives[cur].set_phases(phases, now);
        return;
    }
    switch (reg) {
    case 0x8:
        motor_latch = false;
        if (motor_on && !motor_off_at) motor_off_at = now + MOTOR_OFF_DELAY;
        break;
    case 0x9:
        motor_latch = true;
        motor_off_at = 0;
        if (!motor_on) {
            motor_on = true;
            drives[cur].set_enable(true, now);
        }
        break;
    case 0xA:
        external_io_select = false;
        select(0, now);
        break;
    case 0xB:
        external_io_select = true;
        if (!external_drive_select) select(1, now);
        else update_drive_sel(now);
        break;
    case 0xC: q6 = false; break;
    case 0xD: q6 = true; break;
    case 0xE: q7 = false; break;
    case 0xF: q7 = true; break;
    }
}

void A3Disk::frame(uint64_t now)
{
    run_lss(now);
    if (motor_off_at && now >= motor_off_at) {
        motor_off_at = 0;
        motor_on = false;
        drives[cur].set_enable(false, now);
    }
}

uint8_t A3Disk::read(int reg, uint64_t now)
{
    run_lss(now);
    decode(reg, now);
    if (reg & 1) return 0xff;
    /* The sequencer runs once more between the switch and the 6502 reading
       the register. It shows where C0EE both ends write mode and reads the
       write-protect sense (DOS 3.2's INIT; MAME acb5d3fc). */
    if (motor_on && q6 && !q7)
        data_register = (uint8_t)((data_register >> 1) | (drives[cur].read_sense() << 7));
    return data_register;
}

void A3Disk::write(int reg, uint8_t data, uint64_t now)
{
    run_lss(now);
    decode(reg, now);
    if (motor_on && (reg & 1))
        data_register = data;
}

/* ----------------------------------------------------------------- states */

/* The image is kept by its path, as other emulators' states do: loading
   a state puts the same disk back (from the image as it is now), with the
   head where it was. Changes are written to the image before a save. */
void A3Drive::state(StateFile &s)
{
    s.tag("DRV ");
    bool was_mounted = mounted;
    s.b(was_mounted);
    std::string path = was_mounted ? media.filename : std::string();
    bool ro = was_mounted && media.write_protected;
    s.str(path);
    s.b(ro);
    if (s.loading && s.ok) {
        if (!was_mounted) {
            if (mounted) unmount();
        } else if (!mounted || media.filename != path || media.write_protected != ro) {
            if (!mount(path, ro)) {
                fprintf(stderr, "BMApple3: the state's disk %s isn't there\n", path.c_str());
                unmount();
            }
        }
    }
    s.b(enable);
    s.v(phases);
    s.v(track);
    s.v(last_cycle);
    s.v(read_position);
    s.v(head_position);
    s.v(random_bits);
    s.v(window_bits);
    s.v(phase_settle_at);
    if (s.loading) {
        read_remainder = 0;
        if (track < 0) track = 0;
        if (track > max_tracks) track = max_tracks;
        cur_track = nullptr;
        if (mounted) {
            uint64_t pos = head_position;
            update_track_ptr();
            head_position = pos;
            if (cur_track && cur_track->bit_count)
                head_position %= cur_track->bit_count * FP_MUL;
        }
    }
}

void A3Disk::state(StateFile &s)
{
    s.tag("DISK");
    for (auto &d : drives) d.state(s);
    s.v(cur); s.v(phases);
    s.b(motor_latch); s.b(motor_on); s.v(motor_off_at);
    s.b(q6); s.b(q7);
    s.b(external_io_select); s.b(external_drive_select);
    s.v(drvsel); s.v(data_register); s.b(sequencer_state);
    if (s.loading && (cur < 0 || cur >= DRIVES)) { cur = 0; s.ok = false; }
}
