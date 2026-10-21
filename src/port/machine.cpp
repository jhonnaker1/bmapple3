/*
 * machine.cpp - the emulated TI-99/4A, from ti99sim's core, for BMTI994A.
 *
 * ti99sim's SDL front end (src/sdl/) runs the TMS9900 in a thread of its
 * own, paced by the clock, draws the TMS9918A's picture as the TI writes
 * to it and makes the sound in SDL's audio callback, in a thread of its own
 * too. BMTI994A has one core for the emulator and runs it a frame at a
 * time instead, as its other emulators do:
 *
 * - cPiTI994A (ti99sim's cTI994A) stops its CPU at each vertical retrace
 *   of the TMS9918A (59.94 times a second on an American TI, 50 on a
 *   European one), when the picture is drawn from the video memory
 *   (vdp_render.cpp). ti_run_frame() runs one frame; the platform layer
 *   (platform.c) runs a frame for each display refresh.
 * - cPiTMS9919 (ti99sim's sound chip, the TMS9919, an SN76489) makes the
 *   sound as the CPU's clock goes: when the TI writes to the sound chip or
 *   the speech synthesizer, the sound up to that moment is made first, so
 *   every change comes at the right sample. The Speech Synthesizer
 *   (ti99sim's TMS5220) is mixed in as the SDL front end does, and its
 *   FIFO is emptied as the sound is made (when the TI waits for room in it
 *   the CPU's clock moves on, and the sound with it).
 *
 * The peripherals are ti99sim's: the Disk Controller (DSK1-DSK3), and the
 * Speech Synthesizer, with their ROMs from the card's roms folder (see
 * roms.c and ti_support.cpp). Disks are written back to the card by
 * ti_disk_flush(), which the platform layer calls when the TI has left
 * them alone for two seconds.
 *
 * This file is part of BMTI994A, a bare metal TI-99/4A emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "common.hpp"
#include "cartridge.hpp"
#include "device-support.hpp"
#include "itms9901.hpp"
#include "memory.hpp"
#include "option.hpp"
#include "ti-disk.hpp"
#include "ti994a.hpp"
#include "tms5220.hpp"
#include "tms9900.hpp"
#include "tms9918a.hpp"
#include "tms9919.hpp"

#include "ti_machine.h"

/* ---- The sound chip --------------------------------------------------------- */

/* The TMS9919's clock on the TI (its 3.58 MHz crystal); ti99sim keeps each
   tone's divider times 32. */
static constexpr double SOUND_CLOCK = 3579545.0;

/* From ti99sim's tms9919-sdl.cpp (taken there from MESS's). */
static constexpr int NOISE_RESET = 0x00f35;
static constexpr int NOISE_WHITE_GENERATOR = 0x12000;
static constexpr int NOISE_PERIODIC_GENERATOR = 0x08000;

static constexpr unsigned SOUND_BUFFER = 8192;

class cPiTMS9919 : public cTMS9919
{
	struct voice {
		double half;      /* half a period, in samples (0: silent) */
		double left;      /* samples until it changes */
		int level;        /* +1 or -1 */
	};

	unsigned m_Rate;
	int m_VolumeTable[16];
	voice m_Voice[4];
	int m_ShiftRegister;
	int m_NoiseGenerator;

	UINT32 m_Clock;          /* the CPU clock the sound is made up to */
	UINT64 m_Fraction;       /* of a sample, in CPU clocks times the rate */
	UINT32 m_ClockSpeed;

	int16_t m_Buffer[SOUND_BUFFER];
	unsigned m_Used;

	void SetVoice(int n)
	{
		voice &v = m_Voice[n];
		UINT16 freq = m_Frequency[n];
		if (freq == 0 || m_Rate == 0) {
			v.half = 0.0;
			return;
		}
		/* A tone changes level twice a period: SOUND_CLOCK / freq times a
		   second. The noise shifts at that rate (the SDL front end's). */
		v.half = m_Rate * (double) freq / SOUND_CLOCK / 2.0;
		if (v.half < 0.02)
			v.half = 0.02;
		if (v.left > v.half)
			v.left = v.half;
	}

	void SetNoise(uint8_t color, uint8_t type) override
	{
		bool reset = color != m_NoiseColor;
		cTMS9919::SetNoise(color, type);
		if (reset)
			m_ShiftRegister = NOISE_RESET;
		m_NoiseGenerator = color == NOISE_WHITE ? NOISE_WHITE_GENERATOR : NOISE_PERIODIC_GENERATOR;
		SetVoice(3);
	}

	void SetFrequency(uint8_t tone, uint16_t freq) override
	{
		cTMS9919::SetFrequency(tone, freq);
		SetVoice(tone);
	}

	/* One sample of voice N, box filtered: the average of its level over
	   the sample. */
	double Sample(int n)
	{
		voice &v = m_Voice[n];
		double t = 1.0, sum = 0.0;
		if (v.half <= 0.0)
			return 0.0;
		while (v.left < t) {
			sum += v.level * v.left;
			t -= v.left;
			v.left = v.half;
			if (n < 3) {
				v.level = -v.level;
			} else {
				if (m_ShiftRegister & 1) {
					m_ShiftRegister ^= m_NoiseGenerator;
					if (m_ShiftRegister == 0)
						m_ShiftRegister = NOISE_RESET;
					v.level = -v.level;
				}
				m_ShiftRegister >>= 1;
			}
		}
		sum += v.level * t;
		v.left -= t;
		return sum;
	}

	void Make(unsigned n)
	{
		while (n-- > 0) {
			int mix = 0;
			for (int i = 0; i < 4; i++) {
				if (m_Attenuation[i] != 15)
					mix += (int) (Sample(i) * m_VolumeTable[m_Attenuation[i]]);
				else
					Sample(i);
			}
			if (m_Used < SOUND_BUFFER)
				m_Buffer[m_Used++] = (int16_t) mix;
		}
	}

public:
	cPiTMS9919(unsigned rate) :
		cBaseObject("cPiTMS9919"),
		m_Rate(rate),
		m_VolumeTable(),
		m_Voice(),
		m_ShiftRegister(NOISE_RESET),
		m_NoiseGenerator(NOISE_WHITE_GENERATOR),
		m_Clock(0),
		m_Fraction(0),
		m_ClockSpeed(CPU_SPEED_HZ),
		m_Buffer(),
		m_Used(0)
	{
		/* As the SDL front end: the loudest a quarter of the range, so the
		   four voices can't clip; 2 dB a step. */
		double volume = 32768.0 / 4.0;
		for (int i = 0; i < 15; i++) {
			m_VolumeTable[i] = (int) volume;
			volume /= 1.258925412;
		}
		m_VolumeTable[15] = 0;
		for (auto &v : m_Voice)
			v.level = 1;
	}

	int GetPlaybackFrequency() override
	{
		return m_Rate ? (int) m_Rate : 44100;
	}

	void SetClockSpeed(UINT32 speed)
	{
		m_ClockSpeed = speed;
	}

	/* Makes the sound up to CPU clock NOW. */
	void Advance(UINT32 now)
	{
		UINT32 delta = now - m_Clock;
		unsigned n;
		m_Clock = now;
		if (m_Rate == 0)
			return;
		/* A jump of more than a second (a state loaded, a reset) makes no
		   sound. */
		if (delta > m_ClockSpeed) {
			m_Fraction = 0;
			return;
		}
		m_Fraction += (UINT64) delta * m_Rate;
		n = (unsigned) (m_Fraction / m_ClockSpeed);
		m_Fraction %= m_ClockSpeed;
		if (n == 0)
			return;
		unsigned start = m_Used;
		Make(n);
		if (m_pSpeechSynthesizer != nullptr && m_Used > start)
			m_pSpeechSynthesizer->AudioCallback(m_Buffer + start, (int) (m_Used - start));
	}

	void Restart(UINT32 now)
	{
		m_Clock = now;
		m_Fraction = 0;
	}

	unsigned Read(int16_t *out, unsigned max)
	{
		unsigned n = m_Used < max ? m_Used : max;
		memcpy(out, m_Buffer, n * sizeof(*out));
		memmove(m_Buffer, m_Buffer + n, (m_Used - n) * sizeof(*out));
		m_Used -= n;
		return n;
	}

protected:
	~cPiTMS9919() override = default;
};

/* ---- The computer ----------------------------------------------------------- */

class cPiTI994A : public cTI994A
{
	cPiTMS9919 *m_Sound;
	cDiskDevice *m_Disk;
	bool m_Retraced;
	int m_SpriteLimit;
	unsigned m_Frames;
	uint8_t m_Picture[VDP_W * VDP_H];
	int m_Backdrop;

public:
	cPiTI994A(iCartridge *console, iTMS9918A *vdp, cPiTMS9919 *sound, iTMS5220 *speech,
	          double frame_rate) :
		cBaseObject("cPiTI994A"),
		cTI994A(console, vdp, sound, speech),
		m_Sound(sound),
		m_Disk(nullptr),
		m_Retraced(false),
		m_SpriteLimit(1),
		m_Frames(0),
		m_Picture(),
		m_Backdrop(0)
	{
		/* ti99sim retraces 60 (or 50) times a second of the CPU's clock;
		   an American TI's TMS9918A, 59.94. */
		m_RetraceInterval = (UINT32) lround(m_ClockSpeed / frame_rate);
		m_Sound->SetClockSpeed(m_ClockSpeed);
	}

	bool RegisterDevice(iDevice *device) override
	{
		if (device == nullptr)
			return false;
		bool ok = cTI994A::RegisterDevice(device);
		if (auto disk = dynamic_cast<cDiskDevice *>(device))
			m_Disk = disk;
		return ok;
	}

	cDiskDevice *Disk() const
	{
		return m_Disk;
	}

	iTMS9901 *PIC() const
	{
		return m_PIC;
	}

	iCartridge *Cartridge() const
	{
		return m_Cartridge;
	}

	bool DiskActive() const
	{
		return m_Disk != nullptr && m_ActiveDevice == static_cast<iDevice *>(m_Disk);
	}

	void SetSpriteLimit(int on)
	{
		m_SpriteLimit = on;
	}

	const uint8_t *Picture() const
	{
		return m_Picture;
	}

	int Backdrop() const
	{
		return m_Backdrop;
	}

	unsigned Frames() const
	{
		return m_Frames;
	}

	/* Runs until the next retrace. */
	void RunFrame()
	{
		m_Retraced = false;
		while (!m_Retraced)
			m_CPU->Run();
		m_Sound->Advance(m_CPU->GetClocks());
	}

	/* A saved state (ti99sim's cTI994A::LoadImage(), but with the
	   peripherals the TI has). ti99sim makes each peripheral a saved state
	   names again from its ROM file, which it recognises by the ROM's
	   SHA-1, and it knows one Disk Controller ROM; MAME's is another
	   revision. So the peripherals stay as they are, and get their saved
	   state (the disk controller's registers and disks). */
	bool LoadState(const char *path)
	{
		auto restore = SaveState();
		try {
			if (auto save = sStateSection::LoadImage(path)) {
				sStateSection devices;
				auto &subs = save->subsections;
				for (auto it = subs.begin(); it != subs.end(); ++it) {
					if (it->name == "Devices") {
						devices = *it;
						subs.erase(it);
						break;
					}
				}
				if (ParseState(*save)) {
					iDevice *pic = dynamic_cast<iDevice *>(m_PIC.get());
					for (auto &device : m_Device)
						if (device != nullptr && device.get() != pic)
							devices.loadSubSection(device);
					return true;
				}
			}
			printf("BMTI994A: %s is not a saved state\n", path);
		} catch (const std::string &error) {
			printf("BMTI994A: %s: %s\n", path, error.c_str());
		} catch (...) {
			printf("BMTI994A: %s can't be loaded\n", path);
		}
		if (restore)
			ParseState(*restore);
		return false;
	}

	void RestartSound()
	{
		m_Sound->Restart(m_CPU->GetClocks());
	}

	/* The TI waits (for the speech synthesizer's FIFO to have room): its
	   clock moves on, and the sound with it. */
	bool Sleep(int cycles, UINT32 timeout) override
	{
		cTI994A::Sleep(cycles, timeout);
		m_Sound->Advance(m_CPU->GetClocks());
		return false;
	}

	bool WakeCPU(UINT32) override
	{
		return false;
	}

protected:
	bool VideoRetrace() override
	{
		bool changed = cTI994A::VideoRetrace();
		cTMS9918A *vdp = dynamic_cast<cTMS9918A *>(m_VDP.get());
		uint8_t regs[8];
		for (int i = 0; i < 8; i++)
			regs[i] = vdp->ReadRegister(i);
		vdp_render(regs, m_VideoMemory, m_Picture, m_SpriteLimit);
		m_Backdrop = regs[7] & 15;
		m_Frames++;
		m_Retraced = true;
		m_CPU->Stop();
		return changed;
	}

	UINT8 SoundBreakPoint(ADDRESS address, UINT8 data) override
	{
		m_Sound->Advance(m_CPU->GetClocks());
		return cTI994A::SoundBreakPoint(address, data);
	}

	UINT8 SpeechWriteBreakPoint(ADDRESS address, UINT8 data) override
	{
		m_Sound->Advance(m_CPU->GetClocks());
		return cTI994A::SpeechWriteBreakPoint(address, data);
	}

	UINT8 SpeechReadBreakPoint(ADDRESS address, UINT8 data) override
	{
		m_Sound->Advance(m_CPU->GetClocks());
		return cTI994A::SpeechReadBreakPoint(address, data);
	}

	~cPiTI994A() override = default;
};

/* ---- The machine ------------------------------------------------------------ */

static cRefPtr<cPiTI994A> ti;
static double frame_rate = 59.94;
static bool speech_on;
static std::string cartridge_path, cartridge_title, console_title;
static std::string disk_paths[TI_DRIVES];

static void unload()
{
	if (ti == nullptr)
		return;
	ti_disk_flush();
	/* ti99sim's memory map and CPU traps are global: nothing of this TI's
	   is left in them for the next. */
	ti->RemoveCartridge();
	ti = nullptr;
	cpuMemory.SetMemory(0x0000, 0x10000, nullptr, true);
	gplMemory.SetMemory(0x0000, 0x10000, nullptr, true);
}

extern "C" int ti_start(const struct ti_settings *s)
{
	unload();
	frame_rate = s->pal ? 50.0 : 59.94;
	verbose = 2;   /* ti99sim says which ROMs it uses */

	cRefPtr<cCartridge> console = new cCartridge(s->console ? s->console : "");
	if (!console->IsValid() || console->GetCpuMemory(0)->NumBanks == 0) {
		printf("BMTI994A: %s is not a TI console ROM cartridge\n", s->console ? s->console : "");
		return -1;
	}
	console_title = console->GetTitle() ? console->GetTitle() : "TI-99/4A";

	cRefPtr<iTMS9918A> vdp = new cTMS9918A(s->pal ? 50 : 60);
	cRefPtr<cPiTMS9919> sound = new cPiTMS9919(s->sound_rate);
	cRefPtr<iTMS5220> speech;
	speech_on = false;
	if (s->speech) {
		speech = new cTMS5220;
		speech_on = true;
	}

	ti = new cPiTI994A(console, vdp, sound, speech, frame_rate);

	/* The disks in the drives, which the Disk Controller loads when it
	   starts (rather than ti99sim's dsk1.dsk to dsk3.dsk). */
	for (int d = 0; d < TI_DRIVES; d++)
		cDiskDevice::DiskImage[d] = disk_paths[d];
	bool disk = s->disk != 0;
	LoadDevices(ti, [=](const char *name) {
		/* The Disk Controller; not ti99sim's CF7+ (a compact flash card
		   for disks) or the p-code card. */
		return disk && strcmp(name, "ti-disk.ctg") == 0;
	});

	if (!cartridge_path.empty()) {
		std::string path = cartridge_path;
		cartridge_path.clear();
		ti_cartridge_insert(path.c_str());
	}
	ti->Reset();
	ti->RestartSound();
	printf("BMTI994A: %s, %.2f Hz%s%s\n", console_title.c_str(), frame_rate,
	       speech_on ? ", speech" : "", ti->Disk() ? ", disk controller" : "");
	return 0;
}

extern "C" void ti_stop(void)
{
	unload();
}

extern "C" int ti_running(void)
{
	return ti != nullptr;
}

extern "C" void ti_run_frame(void)
{
	if (ti != nullptr)
		ti->RunFrame();
}

extern "C" double ti_frame_rate(void)
{
	return frame_rate;
}

extern "C" const uint8_t *ti_picture(void)
{
	static const uint8_t blank[VDP_W * VDP_H] = {0};
	return ti != nullptr ? ti->Picture() : blank;
}

extern "C" int ti_backdrop(void)
{
	return ti != nullptr ? ti->Backdrop() : 0;
}

extern "C" unsigned ti_frames(void)
{
	return ti != nullptr ? ti->Frames() : 0;
}

extern "C" void ti_set_sprite_limit(int on)
{
	if (ti != nullptr)
		ti->SetSpriteLimit(on);
}

extern "C" unsigned ti_sound_read(int16_t *samples, unsigned max)
{
	if (ti == nullptr)
		return 0;
	return dynamic_cast<cPiTMS9919 *>(ti->GetSoundGenerator())->Read(samples, max);
}

extern "C" int ti_has_speech(void)
{
	return speech_on;
}

extern "C" void ti_reset(void)
{
	if (ti == nullptr)
		return;
	ti->Reset();
	ti->RestartSound();
}

/* ---- Cartridges --------------------------------------------------------------- */

extern "C" int ti_cartridge_insert(const char *path)
{
	if (ti == nullptr)
		return -1;
	cRefPtr<cCartridge> ctg = new cCartridge(path);
	if (!ctg->IsValid()) {
		printf("BMTI994A: %s is not a cartridge\n", path);
		return -1;
	}
	ti->RemoveCartridge();
	ti->InsertCartridge(ctg);
	ti->RestartSound();
	cartridge_path = path;
	cartridge_title = ctg->GetTitle() ? ctg->GetTitle() : "";
	printf("BMTI994A: cartridge %s (%s)\n", path, cartridge_title.c_str());
	return 0;
}

extern "C" void ti_cartridge_remove(void)
{
	cartridge_path.clear();
	cartridge_title.clear();
	if (ti == nullptr)
		return;
	ti->RemoveCartridge();
	ti->RestartSound();
}

extern "C" const char *ti_cartridge_title(void)
{
	return cartridge_title.c_str();
}

extern "C" const char *ti_cartridge_path(void)
{
	return cartridge_path.c_str();
}

extern "C" const char *ti_console_title(void)
{
	return console_title.c_str();
}

/* ---- Disks ------------------------------------------------------------------- */

extern "C" int ti_has_disk_controller(void)
{
	return ti != nullptr && ti->Disk() != nullptr;
}

extern "C" int ti_disk_insert(int drive, const char *path)
{
	FILE *f;
	if (drive < 0 || drive >= TI_DRIVES)
		return -1;
	f = fopen(path, "rb");
	if (f == nullptr)
		return -1;
	fclose(f);
	ti_disk_flush();
	disk_paths[drive] = path;
	if (ti != nullptr && ti->Disk() != nullptr)
		ti->Disk()->LoadDisk(drive, path);
	printf("BMTI994A: DSK%d %s\n", drive + 1, path);
	return 0;
}

extern "C" void ti_disk_eject(int drive)
{
	if (drive < 0 || drive >= TI_DRIVES)
		return;
	ti_disk_flush();
	disk_paths[drive].clear();
	if (ti != nullptr && ti->Disk() != nullptr)
		ti->Disk()->UnLoadDisk(drive);
}

extern "C" const char *ti_disk_path(int drive)
{
	return drive >= 0 && drive < TI_DRIVES ? disk_paths[drive].c_str() : "";
}

extern "C" int ti_disk_active(void)
{
	return ti != nullptr && ti->DiskActive();
}

/* The disk controller writes each disk it changed when its state is
   saved (ti-disk.cpp, FlushDisk()). */
extern "C" void ti_disk_flush(void)
{
	if (ti != nullptr && ti->Disk() != nullptr)
		ti->Disk()->SaveState();
}

/* ---- Saved states ------------------------------------------------------------- */

extern "C" int ti_save_state(const char *path)
{
	if (ti == nullptr)
		return -1;
	return ti->SaveImage(path) ? 0 : -1;
}

extern "C" int ti_load_state(const char *path)
{
	if (ti == nullptr)
		return -1;
	ti_disk_flush();
	if (!ti->LoadState(path))
		return -1;
	ti->RestartSound();
	/* The cartridge and disks are the state's. */
	if (iCartridge *ctg = ti->Cartridge()) {
		cartridge_path = ctg->GetFileName() ? ctg->GetFileName() : "";
		cartridge_title = ctg->GetTitle() ? ctg->GetTitle() : "";
	} else {
		cartridge_path.clear();
		cartridge_title.clear();
	}
	if (ti->Disk() != nullptr) {
		if (auto state = ti->Disk()->SaveState()) {
			for (int d = 0; d < TI_DRIVES; d++) {
				std::string key = std::string("DSK") + "123"[d];
				disk_paths[d] = state->hasValue(key) ? state->getValue(key) : "";
			}
		}
	}
	return 0;
}

/* ---- Keyboard and joysticks ------------------------------------------------- */

extern "C" void ti_keys_down(int sym, int vk1, int vk2)
{
	if (ti != nullptr)
		ti->PIC()->VKeysDown(sym, (VIRTUAL_KEY_E) vk1, (VIRTUAL_KEY_E) vk2);
}

extern "C" void ti_key_up(int sym)
{
	if (ti != nullptr)
		ti->PIC()->VKeyUp(sym);
}

extern "C" void ti_hide_shift(int hide)
{
	if (ti == nullptr)
		return;
	if (hide)
		ti->PIC()->HideShiftKey();
	else
		ti->PIC()->UnHideShiftKey();
}

extern "C" int ti_key_state(int vk)
{
	return ti != nullptr ? ti->PIC()->GetKeyState((VIRTUAL_KEY_E) vk) : 0;
}

extern "C" void ti_joystick(int n, int x, int y, int fire)
{
	if (ti == nullptr || n < 0 || n > 1)
		return;
	ti->PIC()->SetJoystickX(n, x);
	ti->PIC()->SetJoystickY(n, y);
	ti->PIC()->SetJoystickButton(n, fire != 0);
}
