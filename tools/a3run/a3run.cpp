/*
 * BMApple3 - a3run: runs the Apple III core without the front end, for
 * development. Writes the screen as PPM and/or prints the text screen.
 *
 *   a3run -rom apple3.rom [-ram 256] [-d1 disk.dsk ...] [-frames N]
 *         [-ppm out.ppm] [-text] [-trace FROM TO]
 *         [-cffa cffa20ee02.bin [-cffaslot N] -hd1 image.hdv [-hd2 image]]
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "a3core.h"

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    /* double the lines so the 560x192 picture has the right shape */
    fprintf(f, "P6\n%d %d\n255\n", A3_SCREEN_W, A3_SCREEN_H * 2);
    const uint8_t *s = a3_screen();
    const uint32_t *pal = a3_palette();
    for (int y = 0; y < A3_SCREEN_H * 2; y++)
        for (int x = 0; x < A3_SCREEN_W; x++) {
            uint32_t c = pal[s[(y / 2) * A3_SCREEN_W + x] & 31];
            uint8_t rgb[3] = {(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c};
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *rom = nullptr, *ppm = nullptr, *disks[4] = {0};
    const char *cffa_rom = nullptr, *hds[2] = {0};
    int cffa_slot = 1;
    int frames = 600, ram = 256, text = 0, trace_from = -1, trace_to = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-rom") && i + 1 < argc) rom = argv[++i];
        else if (!strcmp(argv[i], "-ram") && i + 1 < argc) ram = atoi(argv[++i]);
        else if (!strncmp(argv[i], "-d", 2) && argv[i][2] >= '1' && argv[i][2] <= '4' && i + 1 < argc)
        {
            int d = argv[i][2] - '1';
            disks[d] = argv[++i];
        }
        else if (!strcmp(argv[i], "-cffa") && i + 1 < argc) cffa_rom = argv[++i];
        else if (!strcmp(argv[i], "-cffaslot") && i + 1 < argc) cffa_slot = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-hd1") && i + 1 < argc) hds[0] = argv[++i];
        else if (!strcmp(argv[i], "-hd2") && i + 1 < argc) hds[1] = argv[++i];
        else if (!strcmp(argv[i], "-frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-ppm") && i + 1 < argc) ppm = argv[++i];
        else if (!strcmp(argv[i], "-text")) text = 1;
        else if (!strcmp(argv[i], "-trace") && i + 2 < argc) { trace_from = atoi(argv[++i]); trace_to = atoi(argv[++i]); }
        else { fprintf(stderr, "unknown argument %s\n", argv[i]); return 2; }
    }
    if (!rom) { fprintf(stderr, "need -rom\n"); return 2; }
    uint8_t buf[4096];
    FILE *f = fopen(rom, "rb");
    if (!f || fread(buf, 1, 4096, f) != 4096) { fprintf(stderr, "can't read %s\n", rom); return 1; }
    fclose(f);
    a3_init(buf, ram);
    if (cffa_rom) {
        uint8_t crom[4096];
        FILE *cf = fopen(cffa_rom, "rb");
        if (!cf || fread(crom, 1, 4096, cf) != 4096 || a3_slot_set(cffa_slot, "cffa2", crom, 4096) != 0) {
            fprintf(stderr, "can't set up the CFFA card with %s\n", cffa_rom);
            return 1;
        }
        fclose(cf);
        for (int u = 0; u < 2; u++)
            if (hds[u] && a3_hd_mount(u, hds[u], 0) != 0) { fprintf(stderr, "can't mount %s\n", hds[u]); return 1; }
        a3_power_on();
    }
    for (int d = 0; d < 4; d++)
        if (disks[d] && a3_mount(d, disks[d], 1) != 0) { fprintf(stderr, "can't mount %s\n", disks[d]); return 1; }
    for (int i = 0; i < frames; i++) {
        a3_trace(i >= trace_from && i < trace_to);
        a3_run_frame();
    }
    fprintf(stderr, "frames %d, cycles %llu, pc %04X, mode %d\n", frames,
            (unsigned long long)a3_cycles(), a3_pc(), a3_video_mode());
    if (ppm) write_ppm(ppm);
    if (text) {
        static char t[4096];
        a3_screen_text(t, sizeof t);
        fputs(t, stdout);
    }
    return 0;
}
