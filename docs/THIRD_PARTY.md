# Third-Party Software

BMApple3 incorporates software and other materials from third-party projects. Third-party components remain subject to their respective copyright and license terms.

The original copyright, license, and attribution notices supplied with these components are retained with their source where applicable. The notices and licences for code BMApple3 adapts from other projects are in [`sdcard/licenses/`](../sdcard/licenses/), which becomes the `licenses` folder of the SD card.

## MAME's Apple /// driver

BMApple3's Apple III ([`src/apple3/apple3.cpp`](../src/apple3/apple3.cpp)) is a port of [MAME](https://www.mamedev.org/)'s Apple /// driver (`src/mame/apple/apple3.cpp`, `apple3_m.cpp`, `apple3_v.cpp`, `apple3.h`, MAME 0.281) by Nathan Woods and R. Belmont, under the BSD 3-Clause licence: its memory map and banking, I/O, keyboard, clock, video modes, sound and paddles. The parts of MAME's devices BMApple3 follows are written fresh for its own core, with MAME's behaviour as the reference: the Apple III's floppy disk controller and drive selection (`appleiii_fdc_device` in `wozfdc.cpp`, R. Belmont and O. Galibert), the 6522 (`via6522.cpp`, Peter Trauner, Mathis Rosenhauer and Nathan Woods), the 6551, the slot interface (`a2bus.h`, R. Belmont) and the cards: the CFFA 2.0, the ThunderClock Plus, the PCPI Applicard, the Focus Drive, the CMS SCSI II, the Titan /// Plus II, the SoftCard ///, the Mockingboard, the Mouse Card and the Grafex-32 (R. Belmont, Vas Crabb and others), and the chips on them: the AY-3-8910 (`ay8910.cpp`, Couriersud and others), the 68705 (`m6805`, Aaron Giles, Vas Crabb and others), the 6821 (`6821pia.cpp`), the NCR 5380 and SCSI hard disk (`ncr5380.cpp`, `nscsi_bus`, `nscsi/hd.cpp`, Olivier Galibert and others) and the uPD7220 (`upd7220.cpp`, Angelo Salese, Miodrag Milanovic, Carl and others), all BSD 3-Clause. MAME's notice and licence are in [`sdcard/licenses/mame-apple3.txt`](../sdcard/licenses/mame-apple3.txt).

## GSSquared

BMApple3 runs the Apple III's 6502 on the 6502 core of [GSSquared](https://github.com/jawaidbazyar2/gssquared), the Apple II and IIgs emulator by Jawaid Bazyar, under the GNU General Public License version 3 or later, and uses its WOZ and disk image code. Its Disk III drives ([`src/apple3/a3disk.cpp`](../src/apple3/a3disk.cpp)) are adapted from GSSquared's floppy drive and Disk II controller. The files used are vendored in [`third_party/gssquared/`](../third_party/gssquared/), from commit `1d05a8b` (2026-11-17); BMApple3's changes to them are marked "BMApple3" and listed in [`third_party/gssquared/README.BMApple3.md`](../third_party/gssquared/README.BMApple3.md). See [`sdcard/licenses/gssquared.txt`](../sdcard/licenses/gssquared.txt).

## z80

The Z80s of the PCPI Applicard and the SoftCard /// are Nicolas Allemand's (superzazu) [Z80 emulator](https://github.com/superzazu/z80), under the MIT licence, vendored unchanged in [`third_party/z80/`](../third_party/z80/) from commit `d64fe10`. See [`sdcard/licenses/z80-MIT.txt`](../sdcard/licenses/z80-MIT.txt).

## SDLTRS and xtrs: the menu's font

The menu's font ([`src/port/font_trs.h`](../src/port/font_trs.h), made by [`tools/make_font.py`](../tools/make_font.py)) is the TRS-80 Model 4's character set from [SDLTRS](https://codeberg.org/JenGun/SDLTRS)'s `trs_chars.c`, which comes from Tim Mann's [xtrs](https://tim-mann.org/xtrs.html): SDLTRS is under the BSD 2-Clause licence, xtrs under Clarendon Hill Software's and Timothy P. Mann's MIT-style notice. Both are in [`sdcard/licenses/sdltrs.txt`](../sdcard/licenses/sdltrs.txt). No other SDLTRS code is in BMApple3.

## The Apple III's ROMs and software

Apple's boot ROM and the cards' ROMs are not included: the user supplies them (see [ROMS.txt](ROMS.txt)). BMApple3 reads them under the names in MAME's ROM sets (`apple3`, `a2cffa02`, `a2thunpl`, `a2aplcrd`, `a2focdrv`, `cmsscsi`, `softcard3`, `a2mouse`). SOS and Apple III software are not included either. The PC tests fetch disks from the [Asimov archive](https://mirrors.apple2.org.za/ftp.apple.asimov.net/images/apple3/) and [apple3.org](https://www.apple3.org/) into a cache, to run them; none is in the repository or on the SD card.

## zlib

BMApple3 uses [zlib](https://zlib.net) 1.3.1 by Jean-loup Gailly and Mark Adler, unmodified, for its screen captures (PNG files) and the release zips its updater reads, under the zlib licence. The `third_party/zlib` submodule is [its repository](https://github.com/madler/zlib) at that release; its notice is in [`sdcard/licenses/zlib.txt`](../sdcard/licenses/zlib.txt).

## BMTRS80

BMApple3 is based on [BMTRS80](https://github.com/jhonnaker1/bmtrs80), the bare metal TRS-80 emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMTI994A

BMTRS80, and so BMApple3, is based on [BMTI994A](https://github.com/jhonnaker1/bmti994a), the bare metal TI-99/4A emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMAtariST

BMTI994A is based on [BMAtariST](https://github.com/jhonnaker1/bmatarist), the bare metal Atari ST emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMApple2

BMAtariST is based on [BMApple2](https://github.com/jhonnaker1/bmapple2), the bare metal Apple II emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMCoco

BMApple2 is based on [BMCoco](https://github.com/jhonnaker1/bmcoco), the bare metal Tandy Color Computer emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMA800XL

BMCoco is a fork of [BMA800XL](https://github.com/aminch/bma800xl), the bare metal Atari 800XL emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network and web UI code is used here, including its Raspberry Pi 4 and Pi 5 display, sound and GPU drivers, merged up to BMA800XL 1.4.7 (through BMAtariST).

## BMAmiga

BMApple3's screen captures, profiles, updater, video mode menu and the web UI's pages for them are adapted from [BMAmiga](https://github.com/jhonnaker1/bmamiga), the bare metal Amiga emulator for the Raspberry Pi, and [BMA800XL](https://github.com/aminch/bma800xl) (the updater from [BMC64](https://github.com/randyrossi/bmc64)), under the GNU General Public License version 3.

## circle-stdlib

BMApple3 uses the [circle-stdlib project](https://github.com/smuehlst/circle-stdlib), v21, which includes [Circle](https://github.com/rsta2/circle) by Rene Stange and the newlib C library.

See [`third_party/circle-stdlib/`](https://github.com/smuehlst/circle-stdlib/tree/v21) for the version used by BMApple3 and its accompanying copyright and license information. newlib's notices are in [`sdcard/licenses/newlib.txt`](../sdcard/licenses/newlib.txt) and [`sdcard/licenses/libgloss.txt`](../sdcard/licenses/libgloss.txt).

The Raspberry Pi 4 and Pi 5 HDMI sound ([`src/av/hdmisound.cpp`](../src/av/hdmisound.cpp)) is adapted from Circle's HDMI sound driver, under Circle's GNU General Public License version 3 or later.

## GCC Runtime

BMApple3 links runtime code from the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) 15.2.rel1 (GCC), under the GNU General Public License version 3 with the GCC Runtime Library Exception 3.1. The toolchain's GCC licence section is in [`sdcard/licenses/GCC-Runtime.txt`](../sdcard/licenses/GCC-Runtime.txt).

## BMC64

BMApple3 incorporates source code from the [BMC64 project](https://github.com/randyrossi/bmc64) by Randy Rossi and contributors.

See [BMC64](https://github.com/randyrossi/bmc64) for its source and its accompanying copyright and license information.

BMC64-derived files retain their original license and attribution notices: the Apache License 2.0 (see [the included license](../sdcard/licenses/Apache-2.0.txt)) or BMC64's GNU General Public License version 3. Modifications are identified in their headers.

## Raspberry Pi Firmware

BMApple3 includes the Raspberry Pi boot firmware (`bootcode.bin`, `start.elf`, `fixup.dat`, and for the Raspberry Pi 4 `start4.elf` and `fixup4.dat`) and the Raspberry Pi 4 and Pi 5 device trees from the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware).

Their licences are next to them, in [`sdcard/firmware/`](../sdcard/firmware/) and on the SD card: `LICENCE.broadcom` for the firmware and `COPYING.linux` for the device trees. See the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware/tree/master/boot) for more.

## crt-pi

BMApple3 uses the crt-pi CRT shader by davej, as included in BMC64, under the GNU General Public License version 2 or later: on the ARM, and compiled for the Raspberry Pi 4 and Pi 5's 3D GPU from [`tools/v3dshader/crt.frag`](../tools/v3dshader/crt.frag). See [`sdcard/licenses/crt-pi.txt`](../sdcard/licenses/crt-pi.txt) and [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt).

## Mesa

BMApple3 uses the [Mesa 3D graphics library](https://mesa3d.org/)'s Broadcom V3D drivers in three ways. The adapted files, with their copyright notices, and Mesa's MIT licence are in [`sdcard/licenses/Mesa-MIT.txt`](../sdcard/licenses/Mesa-MIT.txt).

- **Adapted into the Raspberry Pi 4 and Pi 5 kernels** ([`src/v3d/`](../src/v3d/)): control list packet layouts and packing rules, the rendering job, texture and tile layouts, and the GPU's device facts. The V3D 4.2 (Pi 4) material is from Mesa 26.2.4, the V3D 7.1 (Pi 5) material from Mesa 25.2.8.
- **Adapted into the shader compiler tool** ([`tools/v3dshader/`](../tools/v3dshader/)): the shader preparation that Mesa's drivers do before compiling. The tool is built on a PC against Mesa 25.2.8 and is not part of the SD card.
- **As the shader compiler:** the compiled shaders in `src/v3d/` (`shader_*.h`, `shader71_*.h`) are output of Mesa 25.2.8's V3D compiler. Compiling with Mesa doesn't make them Mesa code: the crt-pi shaders are under crt-pi's licence (above), the others are BMApple3's.

## Linux

For the 3D GPU of the Raspberry Pi 4 and Pi 5, BMApple3 adapts parts of the Linux kernel's V3D driver and BCM2835 power domain driver ([`src/v3d/`](../src/v3d/)), from the [Raspberry Pi kernel](https://github.com/raspberrypi/linux/tree/rpi-6.18.y) (`rpi-6.18.y`), under the GNU General Public License version 2 or later. See [`sdcard/licenses/Linux-V3D.txt`](../sdcard/licenses/Linux-V3D.txt) and [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt).

The Raspberry Pi 4 and Pi 5 display implementation ([`src/kms/pi4/`](../src/kms/pi4/), [`src/kms/pi5/`](../src/kms/pi5/) and the HDMI sound in [`src/av/`](../src/av/)) was independently written using hardware information documented in the Linux vc4 driver (`rpi-6.18.y`). No code from that driver was copied or incorporated.

## Circle ARM stub

For the Raspberry Pi 4, BMApple3 includes `armstub8-rpi4.bin`, built from [Circle's `boot/armstub`](https://github.com/rsta2/circle/tree/master/boot/armstub) source, under Circle's [GNU General Public License version 3](https://github.com/rsta2/circle/blob/master/COPYING).

## Wi-Fi Firmware

BMApple3 includes the Wi-Fi firmware for the Raspberry Pi's wireless chip from the [RPi-Distro firmware-nonfree repository](https://github.com/RPi-Distro/firmware-nonfree), downloaded when BMApple3 is built.

See the `firmware/` folder on the SD card for the Broadcom, Cypress and Synaptics licenses that accompany it.

The Pi 5's files (`brcmfmac43455-sdio.raspberrypi,5-model-b.*`) are copies of the `brcmfmac43455-sdio.*` files under the name Circle looks for on the Pi 5, under the same Cypress license.

## Other Third-Party Components

Additional third-party components and supporting materials may be present in the BMApple3 source tree. Where such material is accompanied by its own copyright, license, or attribution notices, those notices and terms continue to apply.
