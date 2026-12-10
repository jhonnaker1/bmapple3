/*
 * BMApple3 - the CFFA 2.0 card and its ATA drives. See a3card.h.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#include "a3card.h"
#include "a3state.h"

#include <cstring>
#include <ctime>

#include "NClock.hpp"
extern "C" {
#include "z80.h"
}

enum {
    ST_ERR = 0x01, ST_DRQ = 0x08, ST_DSC = 0x10, ST_DRDY = 0x40, ST_BSY = 0x80,
    ERR_ABRT = 0x04, ERR_IDNF = 0x10,
};

/* ------------------------------------------------------------- ATA drive */

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint64_t be64(const uint8_t *p)
{
    return (uint64_t)be32(p) << 32 | be32(p + 4);
}

/* A MAME CHD, version 5 (MAME's src/lib/util/chd.cpp, BSD-3-Clause, Aaron
   Giles): a 124-byte header, the map (a big-endian word a hunk: its offset
   in the file / the hunk size, uncompressed) and the metadata, with the
   disk's geometry ("GDDD": CYLS:n,HEADS:n,SECS:n,BPS:n). Compressed CHDs
   and ones with a parent need chdman (extracthd, or copy -c none). */
bool A3AtaDisk::open_chd()
{
    uint8_t h[124];
    if (fseek(file, 0, SEEK_SET) != 0 || fread(h, 1, sizeof h, file) != sizeof h) return false;
    uint32_t version = be32(h + 12);
    if (version != 5 || be32(h + 8) != 124) {
        fprintf(stderr, "BMApple3: %s: a version %u CHD (chdman copy makes it version 5)\n",
                image.c_str(), version);
        return false;
    }
    if (be32(h + 16)) {
        fprintf(stderr, "BMApple3: %s is a compressed CHD: chdman extracthd makes it a raw "
                "image, or chdman copy -c none an uncompressed CHD\n", image.c_str());
        return false;
    }
    for (int i = 0; i < 20; i++)
        if (h[104 + i]) {
            fprintf(stderr, "BMApple3: %s is a CHD with a parent: not supported\n", image.c_str());
            return false;
        }
    uint64_t logical = be64(h + 32);
    map_offset = be64(h + 40);
    uint64_t meta = be64(h + 48);
    hunk_bytes = be32(h + 56);
    if (be32(h + 60) != 512 || !hunk_bytes || hunk_bytes % 512 || logical < 512 * 64 ||
        logical > 0x7fffffffu) {
        fprintf(stderr, "BMApple3: %s: not a hard disk of 512-byte sectors\n", image.c_str());
        return false;
    }
    uint64_t hunks = (logical + hunk_bytes - 1) / hunk_bytes;
    std::vector<uint8_t> raw(hunks * 4);
    if (fseek(file, (long)map_offset, SEEK_SET) != 0 || fread(raw.data(), 1, raw.size(), file) != raw.size())
        return false;
    map.resize(hunks);
    for (uint64_t i = 0; i < hunks; i++) map[i] = be32(&raw[i * 4]);
    sectors = (uint32_t)(logical / 512);

    /* the geometry */
    cyls = heads = spt = 0;
    for (int n = 0; meta && n < 64; n++) {
        uint8_t e[16];
        if (fseek(file, (long)meta, SEEK_SET) != 0 || fread(e, 1, 16, file) != 16) break;
        uint32_t len = be32(e + 4) & 0xffffff;
        if (!memcmp(e, "GDDD", 4) && len < 128) {
            char text[128] = {0};
            unsigned c, hd, sc, bps;
            if (fread(text, 1, len, file) == len &&
                sscanf(text, "CYLS:%u,HEADS:%u,SECS:%u,BPS:%u", &c, &hd, &sc, &bps) == 4 &&
                bps == 512 && c && c < 65536 && hd && hd <= 16 && sc && sc < 256) {
                cyls = (uint16_t)c; heads = (uint16_t)hd; spt = (uint16_t)sc;
            }
            break;
        }
        meta = be64(e + 8);
    }
    chd = true;
    return true;
}

bool A3AtaDisk::mount(const std::string &path, bool ro)
{
    unmount();
    file = fopen(path.c_str(), ro ? "rb" : "r+b");
    if (!file && !ro) {
        file = fopen(path.c_str(), "rb");
        ro = true;
    }
    if (!file) return false;
    image = path;
    char magic[8] = {0};
    if (fread(magic, 1, 8, file) == 8 && !memcmp(magic, "MComprHD", 8)) {
        if (!open_chd()) {
            unmount();
            return false;
        }
    } else {
        fseek(file, 0, SEEK_END);
        long size = ftell(file);
        if (size < 512 * 64) {
            unmount();
            return false;
        }
        sectors = (uint32_t)(size / 512);
        cyls = heads = spt = 0;
    }
    read_only = ro;
    /* MAME's 32 MB Apple III disk is 257 x 5 x 51 (a CHD says); otherwise
       16 heads of 63 sectors, as most CompactFlash cards say */
    if (!spt && sectors == 257 * 5 * 51) {
        cyls = 257; heads = 5; spt = 51;
    } else if (!spt) {
        heads = 16; spt = 63;
        uint32_t c = sectors / (16 * 63);
        cyls = (uint16_t)(c > 65535 ? 65535 : (c ? c : 1));
    }
    reset();
    return true;
}

/* Where sector LBA is in the file: -1 if it isn't (a CHD's hunk not yet
   written, which reads as zeros; with ALLOCATE, it is added at the end of
   the file, as MAME does). */
long A3AtaDisk::sector_offset(uint32_t l, bool allocate)
{
    if (!chd) return (long)l * 512;
    uint64_t byte = (uint64_t)l * 512;
    uint32_t hunk = (uint32_t)(byte / hunk_bytes);
    uint32_t within = (uint32_t)(byte % hunk_bytes);
    if (hunk >= map.size()) return -1;
    if (!map[hunk]) {
        if (!allocate) return -1;
        if (fseek(file, 0, SEEK_END) != 0) return -1;
        long end = ftell(file);
        long at = (end + (long)hunk_bytes - 1) / (long)hunk_bytes * (long)hunk_bytes;
        std::vector<uint8_t> zero(at - end + hunk_bytes, 0);
        if (fwrite(zero.data(), 1, zero.size(), file) != zero.size()) return -1;
        uint32_t entry = (uint32_t)(at / hunk_bytes);
        uint8_t e[4] = {(uint8_t)(entry >> 24), (uint8_t)(entry >> 16), (uint8_t)(entry >> 8), (uint8_t)entry};
        if (fseek(file, (long)(map_offset + (uint64_t)hunk * 4), SEEK_SET) != 0 ||
            fwrite(e, 1, 4, file) != 4)
            return -1;
        map[hunk] = entry;
    }
    return (long)((uint64_t)map[hunk] * hunk_bytes + within);
}

void A3AtaDisk::unmount()
{
    if (file) fclose(file);
    file = nullptr;
    image.clear();
    chd = false;
    map.clear();
}

void A3AtaDisk::reset()
{
    st = ST_DRDY | ST_DSC;
    remaining = 0;
    pos = 0;
    writing = false;
}

uint8_t A3AtaDisk::status() const
{
    return st;
}

uint32_t A3AtaDisk::current_lba(const Regs &r) const
{
    if (r.dev_head & 0x40)
        return ((uint32_t)(r.dev_head & 0x0f) << 24) | ((uint32_t)r.cyl_hi << 16) |
               ((uint32_t)r.cyl_lo << 8) | r.sector;
    uint32_t cyl = ((uint32_t)r.cyl_hi << 8) | r.cyl_lo;
    uint32_t head = r.dev_head & 0x0f;
    uint32_t sec = r.sector ? r.sector - 1 : 0;
    return (cyl * heads + head) * spt + sec;
}

void A3AtaDisk::set_lba(Regs &r, uint32_t l) const
{
    if (r.dev_head & 0x40) {
        r.sector = l & 0xff;
        r.cyl_lo = (l >> 8) & 0xff;
        r.cyl_hi = (l >> 16) & 0xff;
        r.dev_head = (uint8_t)((r.dev_head & 0xf0) | ((l >> 24) & 0x0f));
    } else {
        uint32_t cyl = l / (heads * spt);
        uint32_t rest = l % (heads * spt);
        r.cyl_lo = cyl & 0xff;
        r.cyl_hi = (cyl >> 8) & 0xff;
        r.dev_head = (uint8_t)((r.dev_head & 0xf0) | ((rest / spt) & 0x0f));
        r.sector = (uint8_t)(rest % spt + 1);
    }
}

bool A3AtaDisk::read_block(uint32_t l, uint8_t b[512])
{
    if (!file || l >= sectors) return false;
    long at = sector_offset(l, false);
    if (at < 0)
        memset(b, 0, 512);
    else if (fseek(file, at, SEEK_SET) != 0 || fread(b, 1, 512, file) != 512)
        return false;
    return true;
}

bool A3AtaDisk::write_block(uint32_t l, const uint8_t b[512])
{
    if (!file || read_only || l >= sectors) return false;
    long at = sector_offset(l, true);
    return at >= 0 && fseek(file, at, SEEK_SET) == 0 && fwrite(b, 1, 512, file) == 512;
}

bool A3AtaDisk::read_sector(uint32_t l)
{
    uint8_t b[512];
    if (!read_block(l, b)) return false;
    for (int i = 0; i < 256; i++) buffer[i] = (uint16_t)(b[i * 2] | (b[i * 2 + 1] << 8));
    return true;
}

bool A3AtaDisk::write_sector(uint32_t l)
{
    uint8_t b[512];
    for (int i = 0; i < 256; i++) {
        b[i * 2] = buffer[i] & 0xff;
        b[i * 2 + 1] = buffer[i] >> 8;
    }
    return write_block(l, b);
}

static void ata_string(uint16_t *dst, const char *s, int words)
{
    for (int i = 0; i < words; i++) {
        char a = *s ? *s++ : ' ';
        char b = *s ? *s++ : ' ';
        dst[i] = (uint16_t)((a << 8) | (uint8_t)b);
    }
}

void A3AtaDisk::identify()
{
    memset(buffer, 0, sizeof buffer);
    buffer[0] = 0x045a;
    buffer[1] = cyls;
    buffer[3] = heads;
    buffer[6] = spt;
    ata_string(&buffer[10], "BMAPPLE3", 10);
    buffer[22] = 4;
    ata_string(&buffer[23], "1.0", 4);
    ata_string(&buffer[27], "BMApple3 disk image", 20);
    buffer[47] = 0x8010;
    buffer[49] = 0x0f03;
    buffer[51] = 2;
    buffer[52] = 2;
    buffer[53] = 3;
    buffer[54] = cyls;
    buffer[55] = heads;
    buffer[56] = spt;
    buffer[57] = sectors & 0xffff;
    buffer[58] = sectors >> 16;
    buffer[60] = sectors & 0xffff;
    buffer[61] = sectors >> 16;
    buffer[62] = 0x0007;
    buffer[63] = 0x0407;
    buffer[64] = 0x0003;
    buffer[65] = 0x78;
    buffer[66] = 0x78;
    buffer[67] = 0x014d;
    buffer[68] = 0x78;
    buffer[100] = sectors & 0xffff;
    buffer[101] = sectors >> 16;
}

void A3AtaDisk::command(Regs &r, uint8_t cmd)
{
    r.error = 0;
    st = ST_DRDY | ST_DSC;
    remaining = 0;
    pos = 0;
    writing = false;
    if (!mounted()) {
        /* as MAME's hard disk with no image: ready, but every command fails */
        st |= ST_ERR;
        r.error = ERR_ABRT;
        return;
    }
    switch (cmd) {
    case 0xEC:   /* IDENTIFY DEVICE */
        identify();
        remaining = 1;
        st |= ST_DRQ;
        return;
    case 0x20: case 0x21:   /* READ SECTORS */
        lba = current_lba(r);
        remaining = r.count ? r.count : 256;
        if (!read_sector(lba)) break;
        st |= ST_DRQ;
        return;
    case 0x30: case 0x31:   /* WRITE SECTORS */
        if (read_only) break;
        lba = current_lba(r);
        remaining = r.count ? r.count : 256;
        writing = true;
        st |= ST_DRQ;
        return;
    case 0x40: case 0x41:   /* READ VERIFY */
    case 0x70:              /* SEEK */
    case 0x91:              /* INITIALIZE DEVICE PARAMETERS */
    case 0xEF:              /* SET FEATURES */
    case 0xC6:              /* SET MULTIPLE MODE */
    case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE5: case 0xE6: case 0xE7:
        return;
    case 0x90:              /* EXECUTE DEVICE DIAGNOSTIC */
        r.error = 1;
        return;
    default:
        if ((cmd & 0xf0) == 0x10)   /* RECALIBRATE */
            return;
        break;
    }
    st |= ST_ERR;
    r.error = (cmd >= 0x20 && cmd <= 0x31) ? ERR_IDNF : ERR_ABRT;
    remaining = 0;
}

uint16_t A3AtaDisk::read_data(Regs &r)
{
    if (!(st & ST_DRQ) || writing) return 0xffff;
    uint16_t v = buffer[pos++];
    if (pos == 256) {
        pos = 0;
        if (--remaining > 0) {
            lba++;
            set_lba(r, lba);
            r.count--;
            if (!read_sector(lba)) {
                st = ST_DRDY | ST_DSC | ST_ERR;
                r.error = ERR_IDNF;
                remaining = 0;
            }
        } else {
            if (r.count) r.count--;
            st &= ~ST_DRQ;
        }
    }
    return v;
}

void A3AtaDisk::write_data(Regs &r, uint16_t data)
{
    if (!(st & ST_DRQ) || !writing) return;
    buffer[pos++] = data;
    if (pos == 256) {
        pos = 0;
        if (!write_sector(lba)) {
            st = ST_DRDY | ST_DSC | ST_ERR;
            r.error = ERR_IDNF;
            remaining = 0;
            writing = false;
            return;
        }
        if (r.count) r.count--;
        if (--remaining > 0) {
            lba++;
            set_lba(r, lba);
        } else {
            st &= ~ST_DRQ;
            writing = false;
            fflush(file);
        }
    }
}

/* ------------------------------------------------------------- CFFA 2.0 */

A3Cffa2::A3Cffa2(const uint8_t rom[4096])
{
    memcpy(eeprom, rom, sizeof eeprom);
    /* as MAME: the slave device enabled, up to 13 devices on both connectors */
    eeprom[0x800] = 13;
    eeprom[0x801] = 13;
}

void A3Cffa2::reset()
{
    writeprotect = true;
    inwritecycle = false;
    for (auto &d : disks) d.reset();
}

uint16_t A3IdeCard::ata_read(int reg)
{
    A3AtaDisk *d = selected();
    A3AtaDisk *other = &disks[((regs.dev_head >> 4) & 1) ^ 1];
    if (!d->mounted() && !other->mounted()) return 0xffff;
    switch (reg) {
    case 0: return d->mounted() ? d->read_data(regs) : 0xffff;
    case 1: return regs.error;
    case 2: return regs.count;
    case 3: return regs.sector;
    case 4: return regs.cyl_lo;
    case 5: return regs.cyl_hi;
    case 6: return regs.dev_head;
    default: return d->status();   /* an empty drive is ready, as in MAME */
    }
}

void A3IdeCard::ata_write(int reg, uint16_t data)
{
    A3AtaDisk *d = selected();
    switch (reg) {
    case 0: if (d->mounted()) d->write_data(regs, data); break;
    case 1: regs.features = (uint8_t)data; break;
    case 2: regs.count = (uint8_t)data; break;
    case 3: regs.sector = (uint8_t)data; break;
    case 4: regs.cyl_lo = (uint8_t)data; break;
    case 5: regs.cyl_hi = (uint8_t)data; break;
    case 6: regs.dev_head = (uint8_t)data; break;
    case 7: d->command(regs, (uint8_t)data); break;
    }
}

uint8_t A3Cffa2::read_c0nx(uint8_t offset)
{
    switch (offset) {
    case 0:
        return lastreaddata >> 8;
    case 3:
        writeprotect = false;
        break;
    case 4:
        writeprotect = true;
        break;
    case 8:
        /* the Apple /// driver uses sta $c080,x when writing, which causes
           spurious reads of c088 (MAME) */
        if (!inwritecycle)
            lastreaddata = ata_read(0);
        return lastreaddata & 0xff;
    case 9: case 0xa: case 0xb: case 0xc: case 0xd: case 0xe: case 0xf:
        return (uint8_t)ata_read(offset - 8);
    }
    return 0xff;
}

void A3Cffa2::write_c0nx(uint8_t offset, uint8_t data)
{
    inwritecycle = false;
    switch (offset) {
    case 0:
        lastdata = (uint16_t)((lastdata & 0x00ff) | (data << 8));
        inwritecycle = true;
        break;
    case 3:
        writeprotect = false;
        break;
    case 4:
        writeprotect = true;
        break;
    case 8:
        lastdata = (uint16_t)((lastdata & 0xff00) | data);
        ata_write(0, lastdata);
        break;
    case 9: case 0xa: case 0xb: case 0xc: case 0xd: case 0xe: case 0xf:
        ata_write(offset - 8, data);
        break;
    }
}

void A3Cffa2::write_c800(uint16_t offset, uint8_t data)
{
    if (!writeprotect)
        eeprom[offset + 0x800] = data;
}

/* ------------------------------------------------------------ Focus Drive */

A3FocusDrive::A3FocusDrive(const uint8_t r[4096])
{
    memcpy(rom, r, sizeof rom);
}

void A3FocusDrive::reset()
{
    /* as MAME: eat 3 IDE words here instead of 1, which fixes a bug (?) in
       the original ROM */
    rom[0xc6c] = 0x03;
    lastdata = 0;
    for (auto &d : disks) d.reset();
}

uint8_t A3FocusDrive::read_c0nx(uint8_t offset)
{
    switch (offset) {
    case 0:     /* the data port */
        lastdata = ata_read(0);
        return lastdata & 0xff;
    case 1:
        return lastdata >> 8;
    case 8: case 9: case 0xa: case 0xb: case 0xc: case 0xd: case 0xe: case 0xf:
        return (uint8_t)ata_read(offset & 7);
    }
    return 0xff;
}

void A3FocusDrive::write_c0nx(uint8_t offset, uint8_t data)
{
    switch (offset) {
    case 0:
        lastdata = data;
        break;
    case 1:
        lastdata = (uint16_t)((lastdata & 0x00ff) | (data << 8));
        ata_write(0, lastdata);
        break;
    case 8: case 9: case 0xa: case 0xb: case 0xc: case 0xd: case 0xe: case 0xf:
        ata_write(offset & 7, data);
        break;
    }
}

/* ---------------------------------------------------------- Titan /// Plus II */

A3Titan3Plus2::A3Titan3Plus2()
{
    memset(ram, 0, sizeof ram);
}

void A3Titan3Plus2::reset()
{
    inh_state = 0;
    dxxx_bank = 0;
    main_bank = 0;
    last_offset = -1;
}

void A3Titan3Plus2::do_io(int offset)
{
    switch (offset) {
    case 0x1: case 0x3: case 0x9: case 0xb:
        /* these need two accesses in a row */
        if (offset != last_offset) {
            last_offset = offset;
            return;
        }
        break;
    }
    last_offset = offset;
    if (offset & 4) {
        static const uint32_t banks[8] = {0, 0x4000, 0x8000, 0xc000, 0x10000, 0x14000, 0x18000, 0x1c000};
        main_bank = banks[(offset & 3) | ((offset & 8) >> 1)];
    } else {
        inh_state = 0;
        dxxx_bank = 0;
        if (offset & 1) inh_state |= INH_WRITE;
        if ((offset & 3) == 0 || (offset & 3) == 3) inh_state |= INH_READ;
        if (!(offset & 8)) dxxx_bank = 0x1000;
    }
}

bool A3Titan3Plus2::inh_check(uint16_t addr, bool write)
{
    if (!enabled) return false;
    if (addr >= 0xd000) {
        if (write && (inh_state & INH_WRITE)) return true;
        if (!write && (inh_state & INH_READ)) return true;
    }
    if (addr >= 0xc080 && addr <= 0xc08f) return true;
    if (addr >= 0xc070 && addr <= 0xc07f) {
        /* the paddles' timers start (MAME: 10800 ns a step); the Apple ///
           sees this too */
        uint64_t now = a3bus_time();
        for (int i = 0; i < 4; i++)
            paddle_end[i] = now + (uint64_t)a3bus_paddle(i) * 10800 * A3BUS_HZ / 1000000000;
        return false;
    }
    if (addr >= 0xc060 && addr <= 0xc06f) return true;
    /* C058-C05F: the annunciators, which nothing is wired to here; the
       Apple /// sees them too */
    return false;
}

uint8_t A3Titan3Plus2::read_inh(uint16_t addr)
{
    if (addr < 0xd000) {
        if (addr >= 0xc080 && addr <= 0xc08f) {
            do_io(addr & 0xf);
            return 0xff;
        }
        if (addr >= 0xc060 && addr <= 0xc06f) {
            uint8_t b = a3bus_buttons();
            switch (addr & 7) {
            case 1: return (b & 1) ? 0x80 : 0;
            case 2: return (b & 2) ? 0x80 : 0;
            case 3: return (b & 4) ? 0x80 : 0;
            case 4: case 5: case 6: case 7:
                return a3bus_time() < paddle_end[(addr & 7) - 4] ? 0x80 : 0;
            }
        }
        return 0xff;
    }
    if (addr < 0xe000) return ram[(addr & 0xfff) + dxxx_bank + main_bank];
    return ram[(addr & 0x1fff) + 0x2000 + main_bank];
}

void A3Titan3Plus2::write_inh(uint16_t addr, uint8_t data)
{
    if (addr < 0xd000) {
        if (addr >= 0xc080 && addr <= 0xc08f) do_io(addr & 0xf);
        return;
    }
    if (addr < 0xe000) ram[(addr & 0xfff) + dxxx_bank + main_bank] = data;
    else ram[(addr & 0x1fff) + 0x2000 + main_bank] = data;
}

/* ----------------------------------------------------------- ThunderClock */

extern void (*a3_get_time)(int *, int *, int *, int *, int *, int *, int *);

A3ThunderClock::A3ThunderClock(const uint8_t r[2048])
{
    memcpy(rom, r, sizeof rom);
}

static uint8_t to_bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

void A3ThunderClock::strobe()
{
    switch (mode) {
    case 1:   /* shift: data out is the shift register's low bit */
        data_out = shift_reg[0] & 1;
        break;
    case 3: { /* time read: the time into the shift register */
        int y, mo, md, wd, h, mi, sec;
        if (a3_get_time) {
            a3_get_time(&y, &mo, &md, &wd, &h, &mi, &sec);
        } else {
            time_t t = time(nullptr);
            struct tm *tm = localtime(&t);
            y = tm->tm_year + 1900; mo = tm->tm_mon + 1; md = tm->tm_mday;
            wd = tm->tm_wday; h = tm->tm_hour; mi = tm->tm_min; sec = tm->tm_sec;
        }
        (void)y;
        shift_reg[0] = to_bcd(sec);
        shift_reg[1] = to_bcd(mi);
        shift_reg[2] = to_bcd(h);
        shift_reg[3] = to_bcd(md);
        shift_reg[4] = (uint8_t)((mo << 4) | (wd & 7));
        data_out = 0;
        break;
    }
    case 2:   /* time set: ignored (the Pi's clock is kept) */
        data_out = shift_reg[0] & 1;
        break;
    default:
        break;
    }
}

void A3ThunderClock::write_c0nx(uint8_t offset, uint8_t data)
{
    if (offset != 0) return;
    int new_clk = (data >> 1) & 1, new_stb = (data >> 2) & 1;
    data_in = data & 1;
    int c = (data >> 3) & 7;
    /* the strobe's rising edge latches the command (C0-C2) */
    if (!stb && new_stb) {
        mode = c;
        strobe();
    }
    stb = new_stb;
    /* the clock's rising edge shifts in shift mode, LSB first */
    if (!clk && new_clk && mode == 1) {
        for (int i = 0; i < 5; i++) {
            shift_reg[i] >>= 1;
            if (i == 4) shift_reg[i] |= (uint8_t)(data_in << 7);
            else shift_reg[i] |= (uint8_t)((shift_reg[i + 1] << 7) & 0x80);
        }
        data_out = shift_reg[0] & 1;
    }
    clk = new_clk;
}

/* -------------------------------------------------------------- Applicard */

static uint8_t z80_read(void *u, uint16_t a) { return static_cast<A3Applicard *>(u)->mem_r(a); }
static void z80_write(void *u, uint16_t a, uint8_t d) { static_cast<A3Applicard *>(u)->mem_w(a, d); }
static uint8_t z80_in(z80 *z, uint8_t port) { return static_cast<A3Applicard *>(z->userdata)->io_r(port); }
static void z80_out(z80 *z, uint8_t port, uint8_t d) { static_cast<A3Applicard *>(z->userdata)->io_w(port, d); }

A3Applicard::A3Applicard(const uint8_t r[2048])
{
    memcpy(rom, r, sizeof rom);
    ram = new uint8_t[0x10000]();
    cpu = new z80();
    reset();
}

A3Applicard::~A3Applicard()
{
    delete cpu;
    delete[] ram;
}

void A3Applicard::reset()
{
    rom_at_zero = true;
    z80stat = false;
    z80_init(cpu);
    cpu->read_byte = z80_read;
    cpu->write_byte = z80_write;
    cpu->port_in = z80_in;
    cpu->port_out = z80_out;
    cpu->userdata = this;
    started = false;
}

uint8_t A3Applicard::read_c0nx(uint8_t offset)
{
    switch (offset & 0xf) {
    case 0:
        stat6502 = false;
        return to6502;
    case 1:
        return toz80;
    case 2:
        return z80stat ? 0x80 : 0;
    case 3:
        return stat6502 ? 0x80 : 0;
    case 5:   /* reset the Z80 */
        toz80 = 0;
        to6502 = 0;
        reset();
        break;
    case 7:   /* NMI */
        z80_gen_nmi(cpu);
        break;
    }
    return 0xff;
}

void A3Applicard::write_c0nx(uint8_t offset, uint8_t data)
{
    switch (offset & 0xf) {
    case 1:
        z80stat = true;
        toz80 = data;
        break;
    case 5: case 7:
        read_c0nx(offset);
        break;
    }
}

uint8_t A3Applicard::io_r(uint8_t port)
{
    switch (port) {
    case 0x00: return to6502;
    case 0x20:
        z80stat = false;
        return toz80;
    case 0x40:
        return (uint8_t)((z80stat ? 0x80 : 0) | (stat6502 ? 1 : 0));
    }
    return 0xff;
}

void A3Applicard::io_w(uint8_t port, uint8_t data)
{
    switch (port) {
    case 0x00:
        to6502 = data;
        stat6502 = true;
        break;
    case 0x60:
        rom_at_zero = data & 1;
        break;
    }
}

/* 6 MHz: Z80 cycles = time units * 6 MHz / 28.636 MHz */
void A3Applicard::run(uint64_t now)
{
    if (!started) {
        last = now;
        started = true;
        cpu->cyc = 0;
        frac = 0;
        return;
    }
    if (now <= last) return;
    uint64_t prod = (now - last) * 6000000ULL + frac;
    last = now;
    uint64_t budget = prod / a3time::UNITS_PER_SECOND;
    frac = prod % a3time::UNITS_PER_SECOND;
    unsigned long target = cpu->cyc + (unsigned long)budget;
    while ((long)(target - cpu->cyc) > 0)
        z80_step(cpu);
}

/* ------------------------------------------------------------- SoftCard /// */

static uint8_t sc3_read(void *u, uint16_t a) { return static_cast<A3SoftCard3 *>(u)->mem_r(a); }
static void sc3_write(void *u, uint16_t a, uint8_t d) { static_cast<A3SoftCard3 *>(u)->mem_w(a, d); }
static uint8_t sc3_in(z80 *z, uint8_t port) { (void)z; (void)port; return 0; }
/* a write to port 0 hands the bus back to the 6502 */
static void sc3_out(z80 *z, uint8_t port, uint8_t d)
{
    (void)d;
    if (port == 0) static_cast<A3SoftCard3 *>(z->userdata)->stop();
}

A3SoftCard3::A3SoftCard3(const uint8_t r[256])
{
    memcpy(prom, r, sizeof prom);
    cpu = new z80();
    z80_init(cpu);
    cpu->read_byte = sc3_read;
    cpu->write_byte = sc3_write;
    cpu->port_in = sc3_in;
    cpu->port_out = sc3_out;
    cpu->userdata = this;
}

A3SoftCard3::~A3SoftCard3()
{
    delete cpu;
}

void A3SoftCard3::reset()
{
    enabled = false;
    reset_z80 = false;
    enable_fffx = false;
    timer_end = 0;
    a3bus_set_dma(slot, false);
}

void A3SoftCard3::write_c0nx(uint8_t offset, uint8_t data)
{
    (void)offset;
    if (data == 0x01) reset_z80 = true;      /* reset the Z80 when it next starts */
    if (data == 0x10) enable_fffx = true;    /* FFFC and FFFD are the card's */
}

uint8_t A3SoftCard3::read_inh(uint16_t addr)
{
    if (addr == 0xfffc) {
        enabled = true;
        a3bus_set_dma(slot, true);
        if (reset_z80) {
            /* as MAME's Z80 reset: the other registers are kept */
            cpu->pc = 0;
            cpu->i = cpu->r = 0;
            cpu->iff1 = cpu->iff2 = 0;
            cpu->interrupt_mode = 0;
            cpu->halted = 0;
        }
        /* the supervision timer */
        timer_end = a3bus_time() + A3BUS_HZ / 5;
        if (!timer_end) timer_end = 1;
    }
    if (addr == 0xfffd) timer_end = 0;
    return 0xff;
}

void A3SoftCard3::stop()
{
    a3bus_set_dma(slot, false);
    enabled = false;
    enable_fffx = false;
    reset_z80 = false;
    timer_end = 0;
}

void A3SoftCard3::run(uint64_t now)
{
    if (!started || !enabled) {
        last = now;
        started = true;
        frac = 0;
        return;
    }
    if (now <= last) return;
    uint64_t prod = (now - last) * 2043600ULL + frac;
    last = now;
    uint64_t budget = prod / A3BUS_HZ;
    frac = prod % A3BUS_HZ;
    unsigned long target = cpu->cyc + (unsigned long)budget;
    while (enabled && (long)(target - cpu->cyc) > 0)
        z80_step(cpu);
    if (enabled && timer_end && now >= timer_end) stop();
}

/* ----------------------------------------------------------- Mockingboard */

/* the 6522s and the sound chips run at 1.0227 MHz: 28 of the bus's units
   a tick, and the chips step at an eighth of that */
static constexpr uint64_t MB_VIA_TICK = 28, MB_PSG_STEP = 28 * 8;

struct MbPort { A3Mockingboard *card; int n; };
static MbPort mb_ports[5][2];

static uint8_t mb_in_a(void *u)
{
    MbPort *p = static_cast<MbPort *>(u);
    return p->card->porta[p->n];
}

static void mb_out_a(void *u, uint8_t v)
{
    MbPort *p = static_cast<MbPort *>(u);
    p->card->porta[p->n] = v;
}

/* port B: BC1, BDIR and /RESET of the sound chip */
static void mb_out_b(void *u, uint8_t v)
{
    MbPort *p = static_cast<MbPort *>(u);
    A3Mockingboard *c = p->card;
    Ay8910 &psg = c->psg[p->n];
    if (!(v & 4)) {
        psg.reset();
        return;
    }
    switch (v & 3) {
    case 1: c->porta[p->n] = psg.data_r(); break;   /* read */
    case 2: psg.data_w(c->porta[p->n]); break;      /* write */
    case 3: psg.address_w(c->porta[p->n]); break;   /* latch the address */
    }
}

static void mb_irq(void *u, bool state)
{
    (void)state;
    static_cast<MbPort *>(u)->card->irq_changed();
}

A3Mockingboard::A3Mockingboard()
{
    for (int i = 0; i < 2; i++) {
        via[i].in_a_hook = mb_in_a;
        via[i].out_a = mb_out_a;
        via[i].out_b = mb_out_b;
        via[i].irq_changed = mb_irq;
    }
}

void A3Mockingboard::irq_changed()
{
    /* the two 6522s' IRQ outputs are wired together */
    a3bus_set_irq(slot, via[0].irq() || via[1].irq());
}

void A3Mockingboard::reset()
{
    /* the callbacks' context: this card in its slot */
    for (int i = 0; i < 2; i++) {
        mb_ports[slot][i] = {this, i};
        via[i].ctx = &mb_ports[slot][i];
    }
    porta[0] = porta[1] = 0;
    for (int i = 0; i < 2; i++) {
        psg[i].reset();
        via[i].reset();
    }
    level = 0;
    started = false;
    irq_changed();
}

void A3Mockingboard::sync(uint64_t now)
{
    if (!started) {
        via_last = psg_last = now;
        started = true;
        return;
    }
    uint64_t ticks = (now - via_last) / MB_VIA_TICK;
    if (ticks) {
        via_last += ticks * MB_VIA_TICK;
        via[0].tick((uint32_t)ticks);
        via[1].tick((uint32_t)ticks);
    }
    uint64_t steps = (now - psg_last) / MB_PSG_STEP;
    if (steps) {
        psg_last += steps * MB_PSG_STEP;
        int32_t l = psg[0].run((uint32_t)steps) + psg[1].run((uint32_t)steps);
        /* MAME mixes each chip at 0.5 into its own speaker, the Apple
           ///'s sound into both; here a full chip is about as loud as the
           Apple ///'s DAC */
        l = l * 17000 / (3 * 32767);
        if (l != level) {
            a3bus_sound_changed();
            level = l;
        }
    }
}

void A3Mockingboard::run(uint64_t now)
{
    sync(now);
}

uint8_t A3Mockingboard::read_cnxx(uint8_t offset)
{
    sync(a3bus_time());
    return via[offset >> 7].read(offset & 0xf);
}

void A3Mockingboard::write_cnxx(uint8_t offset, uint8_t data)
{
    sync(a3bus_time());
    via[offset >> 7].write(offset & 0xf, data);
}

/* ------------------------------------------------------------------ Mouse */

static void mouse_mcu_w(void *u, int port, uint8_t data) { static_cast<A3Mouse *>(u)->mcu_port_w(port, data); }
static uint8_t mouse_mcu_r(void *u, int port) { return static_cast<A3Mouse *>(u)->mcu_port_r(port); }

A3Mouse::A3Mouse(const uint8_t eprom[0x800], const uint8_t mcu_rom[0x800]) : mcu(mcu_rom)
{
    memcpy(rom, eprom, sizeof rom);
    mcu.ctx = this;
    mcu.port_w = mouse_mcu_w;
    mcu.port_r = mouse_mcu_r;
    int x, y;
    bool b;
    a3bus_mouse(&x, &y, &b);
    last[0] = (int16_t)x;
    last[1] = (int16_t)y;
}

void A3Mouse::reset()
{
    /* the PIA */
    out_a = ddr_a = ctl_a = 0;
    out_b = ddr_b = ctl_b = 0;
    port_a_in = 0xff;      /* its port A's outputs, all 1s */
    mcu.port_c_input(0);   /* and port B's three-state pins, 0 */
    rom_bank = 0;
    mcu.reset();
    started = false;
}

/* the 68705 runs at 2.0436 MHz, an instruction cycle each 4 */
void A3Mouse::sync(uint64_t now)
{
    uint64_t target = now * 510900 / A3BUS_HZ;
    if (!started) {
        mcu.cycles = target;
        started = true;
        return;
    }
    mcu.run_to(target);
}

void A3Mouse::pia_out_a()
{
    port_a_in = (uint8_t)((out_a & ddr_a) | (in_a & ~ddr_a));
}

void A3Mouse::pia_out_b()
{
    uint8_t v = out_b & ddr_b;   /* the three-state pins read 0 */
    mcu.port_c_input(v >> 4);
    rom_bank = (uint16_t)((v & 0x0e) << 7);
}

uint8_t A3Mouse::read_c0nx(uint8_t offset)
{
    sync(a3bus_time());
    switch (offset & 3) {
    case 0:
        if (!(ctl_a & 4)) return ddr_a;
        return (uint8_t)((~ddr_a & in_a) | (ddr_a & out_a));
    case 1:
        return ctl_a;
    case 2:
        if (!(ctl_b & 4)) return ddr_b;
        return ddr_b == 0xff ? out_b : (uint8_t)((out_b & ddr_b) | (in_b & ~ddr_b));
    default:
        return ctl_b;
    }
}

void A3Mouse::write_c0nx(uint8_t offset, uint8_t data)
{
    sync(a3bus_time());
    switch (offset & 3) {
    case 0:
        if (ctl_a & 4) { out_a = data; pia_out_a(); }
        else if (ddr_a != data) { ddr_a = data; pia_out_a(); }
        break;
    case 1:
        ctl_a = data & 0x3f;
        break;
    case 2:
        if (ctl_b & 4) { out_b = data; pia_out_b(); }
        else if (ddr_b != data) { ddr_b = data; pia_out_b(); }
        break;
    default:
        ctl_b = data & 0x3f;
        break;
    }
}

void A3Mouse::mcu_port_w(int port, uint8_t data)
{
    switch (port) {
    case 0: in_a = data; break;                          /* to the PIA's port A */
    case 1: a3bus_set_irq(slot, !(data & 0x40)); break;  /* PB6: the slot's IRQ */
    case 2: in_b = (uint8_t)(data << 4); break;          /* to the PIA's PB4-7 */
    }
}

void A3Mouse::update_axis(int axis, uint8_t dir, uint8_t clk)
{
    int x, y;
    bool b;
    a3bus_mouse(&x, &y, &b);
    int16_t now = (int16_t)(axis ? y : x);
    count[axis] = (int16_t)(count[axis] + (int16_t)(now - last[axis]));
    last[axis] = now;
    if (count[axis]) {
        port_b_in ^= clk;
        if (count[axis] < 0) {
            count[axis]++;
            if (port_b_in & clk) port_b_in &= ~dir;
        } else {
            count[axis]--;
            if (port_b_in & clk) port_b_in |= dir;
        }
    }
}

uint8_t A3Mouse::mcu_port_r(int port)
{
    if (port == 0) return port_a_in;
    /* port B: the mouse's quadrature signals and its button */
    int x, y;
    bool b;
    a3bus_mouse(&x, &y, &b);
    if (b) port_b_in &= ~0x80; else port_b_in |= 0x80;
    update_axis(0, 0x01, 0x02);   /* X: direction X1, gate X0 */
    update_axis(1, 0x04, 0x08);   /* Y: direction Y0, gate Y1 */
    return port_b_in;
}

/* ---------------------------------------------------------------- CMS SCSI */

enum : uint32_t {
    S_INP = 0x01, S_CTL = 0x02, S_MSG = 0x04, S_BSY = 0x08, S_SEL = 0x10,
    S_REQ = 0x20, S_ACK = 0x40, S_ATN = 0x80, S_RST = 0x100, S_ALL = 0x1ff,
    S_PHASE_DATA_OUT = 0, S_PHASE_DATA_IN = S_INP, S_PHASE_COMMAND = S_CTL,
    S_PHASE_STATUS = S_CTL | S_INP, S_PHASE_MSG_OUT = S_MSG | S_CTL,
    S_PHASE_MSG_IN = S_MSG | S_CTL | S_INP, S_PHASE_MASK = 7
};

/* the disk */

void A3ScsiDisk::reset_bus()
{
    ctrl = 0;
    data = 0;
    st = IDLE;
    sub = SUB_NONE;
    c_read = c_write = 0;
    buf_size = buf_pos = 0;
    cur_lba = 0xffffffff;
}

void A3ScsiDisk::push(int action, int p1, int p2)
{
    controls[c_write] = {action, p1, p2};
    c_write = (c_write + 1) & 7;
}

void A3ScsiDisk::recv_byte()
{
    sub = RECV_ACK_1;
    ctrl |= S_REQ;
}

void A3ScsiDisk::send_byte(uint8_t b)
{
    sub = SEND_ACK_1;
    data = b;
    ctrl |= S_REQ;
}

void A3ScsiDisk::set_sense(uint8_t key, uint8_t asc, uint8_t ascq)
{
    memset(sense_buf, 0, sizeof sense_buf);
    sense_buf[0] = 0x70;
    sense_buf[2] = key;
    sense_buf[7] = 10;
    sense_buf[12] = asc;
    sense_buf[13] = ascq;
}

void A3ScsiDisk::status_complete(uint8_t status)
{
    push(BC_STATUS, status);
    push(BC_MESSAGE_1, 0x00);   /* command complete */
    push(BC_BUS_FREE);
}

uint8_t A3ScsiDisk::get_data(uint32_t pos)
{
    switch (buf_id) {
    case BUF_MAIN: return pos < sizeof cmdbuf ? cmdbuf[pos] : 0;
    case BUF_SENSE: return pos < sizeof sense_buf ? sense_buf[pos] : 0;
    }
    uint32_t l = lba + pos / 512;
    if (l != cur_lba) {
        cur_lba = l;
        if (!disk.read_block(l, block)) memset(block, 0, sizeof block);
    }
    return block[pos % 512];
}

void A3ScsiDisk::put_data(uint32_t pos, uint8_t b)
{
    if (buf_id == BUF_MAIN) {
        if (pos < sizeof cmdbuf) cmdbuf[pos] = b;
        return;
    }
    if (buf_id != BUF_BLOCKS) return;
    block[pos % 512] = b;
    if (pos % 512 == 511) {
        cur_lba = lba + pos / 512;
        disk.write_block(cur_lba, block);
    }
}

static uint32_t scsi_be24(const uint8_t *p) { return (uint32_t)(p[0] << 16 | p[1] << 8 | p[2]); }
static uint32_t scsi_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | scsi_be24(p + 1); }
static void put_be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (uint8_t)v; }

/* MAME's nscsi_harddisk_device::scsi_command, the commands BMApple3's disks need */
void A3ScsiDisk::command()
{
    uint32_t blocks;
    switch (cmdbuf[0]) {
    case 0x00:   /* TEST UNIT READY */
    case 0x01:   /* REZERO UNIT */
    case 0x1b:   /* START STOP UNIT */
    case 0x35:   /* SYNCHRONIZE CACHE */
        status_complete(0);
        break;
    case 0x03: { /* REQUEST SENSE */
        uint32_t n = cmdbuf[4] < 18 ? cmdbuf[4] : 18;
        push(BC_DATA_IN, BUF_SENSE, (int)n);
        status_complete(0);
        break;
    }
    case 0x08:   /* READ (6) */
    case 0x28:   /* READ (10) */
    case 0x0a:   /* WRITE (6) */
    case 0x2a: { /* WRITE (10) */
        bool ten = cmdbuf[0] & 0x20;
        if (ten) {
            lba = scsi_be32(&cmdbuf[2]);
            blocks = (uint32_t)(cmdbuf[7] << 8 | cmdbuf[8]);
        } else {
            lba = scsi_be24(&cmdbuf[1]) & 0x1fffff;
            blocks = cmdbuf[4] ? cmdbuf[4] : 256;
        }
        bool write = (cmdbuf[0] & 0x0f) == 0x0a;
        if (lba < disk.blocks()) {
            cur_lba = 0xffffffff;
            push(write ? BC_DATA_OUT : BC_DATA_IN, BUF_BLOCKS, (int)(blocks * 512));
            status_complete(0);
        } else {
            status_complete(2);
            set_sense(5, 0x24);   /* illegal request: invalid field in CDB */
        }
        break;
    }
    case 0x12: { /* INQUIRY */
        int lun = cmdbuf[1] >> 5, size = cmdbuf[4];
        if (cmdbuf[2] == 0) {
            memset(cmdbuf, 0, 148);
            memset(&cmdbuf[8], 0x20, 28);
            cmdbuf[0] = lun ? 0x7f : 0x00;
            cmdbuf[2] = 0x05;
            cmdbuf[3] = 0x01;
            cmdbuf[4] = 52;
            memcpy(&cmdbuf[8], " SEAGATE", 9);
            memcpy(&cmdbuf[16], "          ST225N", 17);
            memcpy(&cmdbuf[32], "1.00", 5);
            static const uint8_t cmds[] = {0x00, 0x08, 0x00, 0x99, 0xa0, 0x27, 0x34, 0x01, 0x04,
                                           0xa0, 0x01, 0x18, 0x07, 0x00, 0xa0, 0x00, 0x00, 0xff};
            memcpy(&cmdbuf[36], cmds, sizeof cmds);
            if (size > 56) size = 56;
            push(BC_DATA_IN, BUF_MAIN, size);
        }
        status_complete(0);
        break;
    }
    case 0x1a: { /* MODE SENSE (6): the header and block descriptor */
        int page = cmdbuf[2] & 0x3f, size = cmdbuf[4];
        uint32_t last = disk.blocks() ? disk.blocks() - 1 : 0;
        int pos = 1;
        cmdbuf[pos++] = 0; cmdbuf[pos++] = 0; cmdbuf[pos++] = 8;
        cmdbuf[pos++] = 0;
        cmdbuf[pos++] = (uint8_t)(last >> 16); cmdbuf[pos++] = (uint8_t)(last >> 8); cmdbuf[pos++] = (uint8_t)last;
        cmdbuf[pos++] = 0; cmdbuf[pos++] = 0; cmdbuf[pos++] = 2; cmdbuf[pos++] = 0;
        if (page == 0 || page == 0x3f) {
            cmdbuf[pos++] = 0x80; cmdbuf[pos++] = 0x02; cmdbuf[pos++] = 0; cmdbuf[pos++] = 0;
        }
        cmdbuf[0] = (uint8_t)(pos - 1);
        if (size > pos) size = pos;
        push(BC_DATA_IN, BUF_MAIN, size);
        status_complete(0);
        break;
    }
    case 0x25: { /* READ CAPACITY */
        put_be32(&cmdbuf[0], disk.blocks() ? disk.blocks() - 1 : 0);
        put_be32(&cmdbuf[4], 512);
        push(BC_DATA_IN, BUF_MAIN, 8);
        status_complete(0);
        break;
    }
    case 0x04:   /* FORMAT UNIT */
        status_complete(0);
        break;
    case 0x15:   /* MODE SELECT (6) */
        if (cmdbuf[4]) push(BC_DATA_OUT, BUF_SENSE + 10, cmdbuf[4]);   /* taken, ignored */
        status_complete(0);
        break;
    case 0x1d:   /* SEND DIAGNOSTIC: the self-test */
        status_complete(0);
        break;
    default:
        status_complete(2);
        set_sense(5, 0x20);   /* illegal request: invalid command */
        break;
    }
}

/* MAME's nscsi_full_device::step, at once */
bool A3ScsiDisk::step(uint32_t bus, uint8_t bus_data)
{
    uint32_t old_ctrl = ctrl;
    uint8_t old_data = data;
    if (bus & S_RST) {
        reset_bus();
        return ctrl != old_ctrl || data != old_data;
    }
    if (!disk.mounted()) return false;
    for (int guard = 0; guard < 64; guard++) {
        bool again = false;
        if (sub != SUB_NONE) {
            switch (sub) {
            case RECV_ACK_1:
                if (bus & S_ACK) {
                    put_data(buf_pos++, bus_data);
                    sub = RECV_ACK_0;
                    ctrl &= ~S_REQ;
                }
                break;
            case RECV_ACK_0:
                if (!(bus & S_ACK)) { sub = SUB_NONE; again = true; }
                break;
            case SEND_ACK_1:
                if (bus & S_ACK) {
                    sub = SEND_ACK_0;
                    data = 0;
                    ctrl &= ~S_REQ;
                }
                break;
            case SEND_ACK_0:
                if (!(bus & S_ACK)) { sub = SUB_NONE; again = true; }
                break;
            }
            if (!again) break;
            continue;
        }
        switch (st) {
        case IDLE:
            if ((bus & (S_SEL | S_BSY)) == S_SEL && (bus_data & (1 << id))) {
                st = SEL_WAIT_SEL_0;
                ctrl |= S_BSY;
            }
            break;
        case SEL_WAIT_SEL_0:
            if (bus & S_SEL) break;
            push(BC_MSG_OR_COMMAND);
            st = NEXT_CONTROL;
            again = true;
            break;
        case NEXT_CONTROL: {
            if (c_read == c_write) break;
            Control c = controls[c_read];
            c_read = (c_read + 1) & 7;
            switch (c.action) {
            case BC_MSG_OR_COMMAND:
                buf_id = BUF_MAIN;
                buf_pos = 0;
                ctrl = (ctrl & ~S_PHASE_MASK) | ((bus & S_ATN) ? S_PHASE_MSG_OUT : S_PHASE_COMMAND);
                st = (bus & S_ATN) ? WAIT_MSG : WAIT_CMD;
                recv_byte();
                break;
            case BC_STATUS:
                ctrl = (ctrl & ~S_PHASE_MASK) | S_PHASE_STATUS;
                send_byte((uint8_t)c.p1);
                break;
            case BC_DATA_IN:
            case BC_DATA_OUT:
                ctrl = (ctrl & ~S_PHASE_MASK) | (c.action == BC_DATA_IN ? S_PHASE_DATA_IN : S_PHASE_DATA_OUT);
                buf_id = c.p1;
                buf_size = (uint32_t)c.p2;
                buf_pos = 0;
                st = buf_size ? (c.action == BC_DATA_IN ? WAIT_DATA_IN : WAIT_DATA_OUT) : NEXT_CONTROL;
                break;
            case BC_MESSAGE_1:
                ctrl = (ctrl & ~S_PHASE_MASK) | S_PHASE_MSG_IN;
                send_byte((uint8_t)c.p1);
                break;
            case BC_BUS_FREE:
                data = 0;
                ctrl = 0;
                st = IDLE;
                break;
            }
            again = true;
            break;
        }
        case WAIT_DATA_IN:
            if (buf_pos == buf_size - 1) st = NEXT_CONTROL;
            send_byte(get_data(buf_pos++));
            again = true;
            break;
        case WAIT_DATA_OUT:
            if (buf_pos == buf_size - 1) st = NEXT_CONTROL;
            recv_byte();
            again = true;
            break;
        case WAIT_MSG:
            if (bus & S_SEL) break;
            if (!(bus & S_ATN)) {
                /* an identify message (or another, ignored) */
                buf_id = BUF_MAIN;
                buf_pos = 0;
                st = WAIT_CMD;
                ctrl = (ctrl & ~S_PHASE_MASK) | S_PHASE_COMMAND;
            }
            recv_byte();
            again = true;
            break;
        case WAIT_CMD: {
            if (bus & S_SEL) break;
            if (bus & S_ATN) { st = IDLE; break; }
            static const uint8_t lengths[8] = {6, 10, 10, 0, 0, 12, 0, 0};
            uint8_t len = lengths[cmdbuf[0] >> 5];
            if (buf_pos && (!len || buf_pos == len)) {
                command();
                st = NEXT_CONTROL;
                again = true;
            } else {
                recv_byte();
                again = true;
            }
            break;
        }
        }
        if (!again) break;
    }
    return ctrl != old_ctrl || data != old_data;
}

void A3ScsiDisk::state(StateFile &s)
{
    s.tag("SCSD");
    disk.state(s);
    s.v(id); s.v(ctrl); s.v(data); s.v(st); s.v(sub);
    s.v(controls); s.v(c_read); s.v(c_write);
    s.v(cmdbuf); s.v(sense_buf); s.v(block);
    s.v(buf_id); s.v(buf_size); s.v(buf_pos); s.v(lba); s.v(cur_lba);
    if (s.loading) { c_read &= 7; c_write &= 7; }
}

/* the card and its 5380 */

A3CmsScsi::A3CmsScsi(const uint8_t r[0x2000])
{
    memcpy(rom, r, sizeof rom);
    memset(ram, 0, sizeof ram);
    targets[0].id = 6;
    targets[1].id = 5;
}

void A3CmsScsi::reset()
{
    rombank = 0;
    for (auto &t : targets) t.reset_bus();
    ncr_reset();
}

uint32_t A3CmsScsi::bus_ctrl() const
{
    uint32_t c = ini_ctrl;
    for (auto &t : targets) c |= t.ctrl;
    return c;
}

uint8_t A3CmsScsi::bus_data() const
{
    uint8_t d = ini_data;
    for (auto &t : targets) d |= t.data;
    return d;
}

void A3CmsScsi::ncr_reset()
{
    ncr_state = IDLE;
    odata = icmd = mode = tcmd = bas = idata = 0;
    ini_data = 0;
    ini_ctrl = 0;
    scsi_ctrl = 0;
    timer = false;
    set_irq(false);
    set_drq(false);
}

void A3CmsScsi::ini_ctrl_w(uint32_t lines, uint32_t mask)
{
    ini_ctrl = (ini_ctrl & ~mask) | (lines & mask);
}

void A3CmsScsi::scsi_data_w(uint8_t d)
{
    uint32_t c = bus_ctrl();
    if ((mode & 0x40) || (!(c & S_INP) && (c & S_PHASE_MASK) == (tcmd & S_PHASE_MASK)))
        ini_data_w(d);
}

/* MAME's scsi_ctrl_changed: the targets have changed the bus */
void A3CmsScsi::ctrl_changed()
{
    uint32_t c = bus_ctrl();
    bas &= ~0x04;
    if (c & S_RST) {
        ncr_reset();
        set_irq(true);
    } else if (!(mode & 0x40) && (scsi_ctrl & S_BSY) && !(c & S_BSY)) {
        /* bus free */
        icmd &= 0x80 | 0x40;
        if (mode & 0x02) {
            mode &= ~0x02;
            bas &= ~0x80;
            set_drq(false);
        }
        if (mode & 0x04) {
            bas |= 0x04;
            set_irq(true);
        }
        ncr_state = IDLE;
        timer = false;
        ini_data = 0;
        ini_ctrl = 0;
        c = bus_ctrl();
    } else if (!(scsi_ctrl & S_REQ) && (c & S_REQ)) {
        if (mode & 0x02) {
            if ((c & S_PHASE_MASK) == (tcmd & 7)) {
                if (ncr_state != IDLE && !timer) timer = true;
            } else {
                ncr_state = IDLE;
                timer = false;
                set_drq(true);
                set_irq(true);
            }
        }
    }
    scsi_ctrl = c;
}

/* MAME's state_step; returns its delay (-1: wait) */
int A3CmsScsi::state_step()
{
    uint32_t c = bus_ctrl();
    int delay = 0;
    switch (ncr_state) {
    case IDLE:
        break;
    case ARB_BUS_FREE:
        if (!(c & (S_SEL | S_BSY | S_RST))) {
            icmd |= 0x40;   /* arbitration in progress */
            ncr_state = ARB_START;
        } else {
            ncr_state = IDLE;
        }
        break;
    case ARB_START:
        icmd |= 0x08;
        ncr_state = ARB_EVALUATE;
        ini_data_w(odata);
        ini_ctrl_w(S_BSY, S_BSY);
        break;
    case ARB_EVALUATE:
        if ((c & S_SEL) || (bus_data() & ~((odata - 1) | odata))) {
            icmd &= ~0x08;
            icmd |= 0x20;   /* lost arbitration */
            ini_data_w(0);
            ini_ctrl_w(0, S_BSY);
        }
        ncr_state = IDLE;
        break;
    case DMA_IN_REQ:
        if (c & S_REQ) {
            if ((c & S_PHASE_MASK) == (tcmd & 7)) {
                idata = bus_data();
                ncr_state = DMA_IN_ACK;
                set_drq(true);
                ini_ctrl_w(S_ACK, S_ACK);
            }
            delay = -1;
        }
        break;
    case DMA_IN_ACK:
        if (!(c & S_REQ)) {
            ncr_state = (bas & 0x80) ? IDLE : DMA_IN_REQ;
            ini_ctrl_w(0, S_ACK);
        }
        break;
    case DMA_OUT_DRQ:
        ncr_state = DMA_OUT_REQ;
        set_drq(true);
        delay = -1;
        break;
    case DMA_OUT_REQ:
        if (c & S_REQ) {
            if ((c & S_PHASE_MASK) == (tcmd & 7)) {
                ncr_state = DMA_OUT_ACK;
                ini_data_w(odata);
                ini_ctrl_w(S_ACK, S_ACK);
            }
        }
        break;
    case DMA_OUT_ACK:
        if (!(c & S_REQ)) {
            ncr_state = (bas & 0x80) ? IDLE : DMA_OUT_DRQ;
            ini_data_w(0);
            ini_ctrl_w(0, S_ACK);
        }
        break;
    }
    return delay;
}

/* everything that happens at once after the 6502 touches the card: the
   targets answer, the 5380 notices, its steps run */
void A3CmsScsi::settle()
{
    for (int guard = 0; guard < 4096; guard++) {
        bool changed = false;
        uint32_t c = bus_ctrl();
        uint8_t d = bus_data();
        for (auto &t : targets)
            if (t.step(c, d)) { changed = true; c = bus_ctrl(); d = bus_data(); }
        uint32_t tl = 0;
        for (auto &t : targets) tl |= t.ctrl;
        if (tl != seen_targets) {
            seen_targets = tl;
            ctrl_changed();
            changed = true;
        }
        if (timer && ncr_state != IDLE) {
            int before = ncr_state;
            uint32_t ic = ini_ctrl;
            uint8_t id = ini_data;
            int delay = state_step();
            timer = delay >= 0 && ncr_state != IDLE;
            if (ncr_state != before || ini_ctrl != ic || ini_data != id) changed = true;
        }
        if (!changed) break;
    }
}

uint8_t A3CmsScsi::ncr_read(int reg)
{
    uint32_t c = bus_ctrl();
    switch (reg) {
    case 0: return bus_data();
    case 1: return icmd;
    case 2: return mode;
    case 3: return tcmd;
    case 4:
        return (uint8_t)(((c & S_RST) ? 0x80 : 0) | ((c & S_BSY) ? 0x40 : 0) | ((c & S_REQ) ? 0x20 : 0) |
                         ((c & S_MSG) ? 0x10 : 0) | ((c & S_CTL) ? 0x08 : 0) | ((c & S_INP) ? 0x04 : 0) |
                         ((c & S_SEL) ? 0x02 : 0));
    case 5:
        return (uint8_t)(bas | (((c & S_PHASE_MASK) == (tcmd & 7u)) ? 0x08 : 0) |
                         ((c & S_ATN) ? 0x02 : 0) | ((c & S_ACK) ? 0x01 : 0));
    case 6: return idata;
    default:
        bas &= ~(0x20 | 0x04);
        set_irq(false);
        return 0;
    }
}

void A3CmsScsi::ncr_write(int reg, uint8_t data)
{
    switch (reg) {
    case 0:
        if (icmd & 0x01) scsi_data_w(data);
        odata = data;
        break;
    case 1:
        if (!(data & 0x80)) {
            if ((data ^ icmd) & 0x01) scsi_data_w((data & 0x01) ? odata : 0);
            if ((data & 0x9e) ^ (icmd & 0x9e)) {
                uint32_t mask = (mode & 0x40) ? (S_RST | S_BSY | S_SEL) : (S_RST | S_ACK | S_BSY | S_SEL | S_ATN);
                uint32_t lines = ((data & 0x80) ? S_RST : 0) | ((data & 0x10) ? S_ACK : 0) |
                                 ((data & 0x08) ? S_BSY : 0) | ((data & 0x04) ? S_SEL : 0) |
                                 ((data & 0x02) ? S_ATN : 0);
                ini_ctrl_w(lines, mask);
            }
        } else {
            ncr_reset();
            ini_ctrl_w(S_RST, S_RST);
            set_irq(true);
        }
        icmd = (uint8_t)((icmd & ~0x9f) | (data & 0x9f));
        break;
    case 2:
        if (!(data & 0x04)) bas &= ~0x04;
        if ((mode & 0x02) && !(data & 0x02)) {
            ncr_state = IDLE;
            timer = false;
            bas &= ~0x80;
            set_drq(false);
            ini_ctrl_w(0, S_ACK);
        }
        if ((mode ^ data) & 0x01) {
            if (data & 0x01) {
                icmd &= ~0x20;
                ncr_state = ARB_BUS_FREE;
                timer = true;
            } else {
                ncr_state = IDLE;
                icmd &= ~(0x40 | 0x20);
            }
        }
        mode = data;
        break;
    case 3:
        tcmd = data;
        break;
    case 5:
        if (mode & 0x02) { ncr_state = DMA_OUT_DRQ; timer = true; }
        break;
    case 7:
        if ((mode & 0x02) && !(mode & 0x40)) { ncr_state = DMA_IN_REQ; timer = true; }
        break;
    }
}

uint8_t A3CmsScsi::read_c0nx(uint8_t offset)
{
    uint8_t v = 0xff;
    switch (offset) {
    case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7:
        v = ncr_read(offset);
        break;
    case 8: return 1;            /* the SCSI delay setting */
    case 0xa:                    /* DMA: read, DACK */
        set_drq(false);
        if (mode & 0x02) timer = true;
        v = idata;
        break;
    case 0xb: case 0xc: case 0xd: case 0xe: return 1;   /* the jumpers */
    case 0xf: return 0;          /* the card won't start unless 0 */
    default: return 0xff;
    }
    settle();
    return v;
}

void A3CmsScsi::write_c0nx(uint8_t offset, uint8_t data)
{
    switch (offset) {
    case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7:
        ncr_write(offset, data);
        break;
    case 9:
        rombank = (uint16_t)((data & 3) * 0x800);
        return;
    case 0xa:                    /* DMA: write, DACK */
        set_drq(false);
        if (mode & 0x02) { odata = data; timer = true; }
        break;
    default:
        return;
    }
    settle();
}

/* ----------------------------------------------------------------- states */

void A3AtaDisk::state(StateFile &s)
{
    s.tag("ATA ");
    bool was_mounted = file != nullptr;
    std::string path = image;
    bool ro = read_only;
    s.b(was_mounted);
    s.str(path);
    s.b(ro);
    if (s.loading && s.ok) {
        if (!was_mounted) {
            unmount();
        } else if (!file || image != path || read_only != ro) {
            if (!mount(path, ro))
                fprintf(stderr, "BMApple3: the state's hard disk %s isn't there\n", path.c_str());
        }
    }
    s.v(st); s.v(buffer); s.v(pos); s.v(remaining); s.v(lba); s.b(writing);
    if (s.loading && (pos < 0 || pos > 256)) { pos = 0; s.ok = false; }
}

void A3IdeCard::ide_state(StateFile &s)
{
    for (auto &d : disks) d.state(s);
    s.v(regs);
}

void A3Cffa2::state(StateFile &s)
{
    s.tag("CFFA");
    ide_state(s);
    s.v(eeprom);
    s.v(lastdata); s.v(lastreaddata);
    s.b(writeprotect); s.b(inwritecycle);
}

void A3FocusDrive::state(StateFile &s)
{
    s.tag("FOCU");
    ide_state(s);
    s.v(lastdata);
}

void A3Titan3Plus2::state(StateFile &s)
{
    s.tag("TITN");
    s.v(ram); s.v(inh_state); s.v(last_offset); s.v(dxxx_bank); s.v(main_bank);
    s.b(enabled); s.v(paddle_end);
    if (s.loading && (main_bank > 0x1c000 || dxxx_bank > 0x1000)) { reset(); s.ok = false; }
}

void A3SoftCard3::state(StateFile &s)
{
    s.tag("SC3 ");
    z80 &z = *cpu;
    s.v(z.cyc);
    s.v(z.pc); s.v(z.sp); s.v(z.ix); s.v(z.iy); s.v(z.mem_ptr);
    s.v(z.a); s.v(z.b); s.v(z.c); s.v(z.d); s.v(z.e); s.v(z.h); s.v(z.l);
    s.v(z.a_); s.v(z.b_); s.v(z.c_); s.v(z.d_); s.v(z.e_); s.v(z.h_); s.v(z.l_); s.v(z.f_);
    s.v(z.i); s.v(z.r);
    STATE_BIT(s, z.sf); STATE_BIT(s, z.zf); STATE_BIT(s, z.yf); STATE_BIT(s, z.hf);
    STATE_BIT(s, z.xf); STATE_BIT(s, z.pf); STATE_BIT(s, z.nf); STATE_BIT(s, z.cf);
    s.v(z.iff_delay); s.v(z.interrupt_mode); s.v(z.int_data);
    STATE_BIT(s, z.iff1); STATE_BIT(s, z.iff2); STATE_BIT(s, z.halted);
    STATE_BIT(s, z.int_pending); STATE_BIT(s, z.nmi_pending);
    s.b(enabled); s.b(reset_z80); s.b(enable_fffx);
    s.v(timer_end); s.v(last); s.v(frac); s.b(started);
}

void A3Mockingboard::state(StateFile &s)
{
    s.tag("MOCK");
    for (auto &v : via) {
        s.v(v.ora); s.v(v.orb); s.v(v.ddra); s.v(v.ddrb);
        s.v(v.acr); s.v(v.pcr); s.v(v.ifr); s.v(v.ier); s.v(v.sr);
        s.v(v.t1); s.v(v.t1_latch); s.v(v.t2); s.v(v.t2_latch_lo);
        s.b(v.t1_armed); s.b(v.t1_reload); s.b(v.t2_armed); s.b(v.pb7);
        s.b(v.ca1); s.b(v.ca2); s.b(v.cb1); s.b(v.cb2); s.b(v.last_irq);
        s.v(v.sr_bits); s.v(v.sr_wait);
    }
    for (auto &p : psg) p.state(s);
    s.v(porta); s.v(via_last); s.v(psg_last); s.b(started); s.v(level);
}

void A3Mouse::state(StateFile &s)
{
    s.tag("MOUS");
    mcu.state(s);
    s.v(rom_bank); s.v(port_a_in); s.v(port_b_in); s.v(last); s.v(count);
    s.v(out_a); s.v(ddr_a); s.v(ctl_a); s.v(in_a);
    s.v(out_b); s.v(ddr_b); s.v(ctl_b); s.v(in_b);
    s.b(started);
    if (s.loading) rom_bank &= 0x700;
}

void A3CmsScsi::state(StateFile &s)
{
    s.tag("CMSS");
    for (auto &t : targets) t.state(s);
    s.v(ram); s.v(rombank);
    s.v(ncr_state); s.v(odata); s.v(icmd); s.v(mode); s.v(tcmd); s.v(bas); s.v(idata);
    s.v(scsi_ctrl); s.v(ini_ctrl); s.v(ini_data);
    s.b(irq); s.b(drq); s.b(timer); s.v(seen_targets);
    if (s.loading) rombank &= 0x1800;
}

void A3ThunderClock::state(StateFile &s)
{
    s.tag("THCL");
    s.v(shift_reg); s.v(mode); s.v(data_in); s.v(data_out); s.v(stb); s.v(clk);
}

void A3Applicard::state(StateFile &s)
{
    s.tag("APLC");
    s.io(ram, 0x10000);
    /* the Z80's registers, not its callbacks */
    z80 &z = *cpu;
    s.v(z.cyc);
    s.v(z.pc); s.v(z.sp); s.v(z.ix); s.v(z.iy); s.v(z.mem_ptr);
    s.v(z.a); s.v(z.b); s.v(z.c); s.v(z.d); s.v(z.e); s.v(z.h); s.v(z.l);
    s.v(z.a_); s.v(z.b_); s.v(z.c_); s.v(z.d_); s.v(z.e_); s.v(z.h_); s.v(z.l_); s.v(z.f_);
    s.v(z.i); s.v(z.r);
    STATE_BIT(s, z.sf); STATE_BIT(s, z.zf); STATE_BIT(s, z.yf); STATE_BIT(s, z.hf);
    STATE_BIT(s, z.xf); STATE_BIT(s, z.pf); STATE_BIT(s, z.nf); STATE_BIT(s, z.cf);
    s.v(z.iff_delay); s.v(z.interrupt_mode); s.v(z.int_data);
    STATE_BIT(s, z.iff1); STATE_BIT(s, z.iff2); STATE_BIT(s, z.halted);
    STATE_BIT(s, z.int_pending); STATE_BIT(s, z.nmi_pending);
    s.b(rom_at_zero); s.b(z80stat); s.b(stat6502);
    s.v(toz80); s.v(to6502);
    s.v(last); s.v(frac);
    s.b(started);
}

/* ---- Grafex-32 ---------------------------------------------------------- */

uint8_t A3Grafex::read_c0nx(uint8_t offset)
{
    uint64_t t = a3bus_time();
    uint64_t ns = t / A3BUS_HZ * 1000000000ull + (t % A3BUS_HZ) * 1000000000ull / A3BUS_HZ;
    return gdc.read(offset & 1, ns);
}

void A3Grafex::state(StateFile &s)
{
    s.tag("GRFX");
    gdc.state(s);
}
