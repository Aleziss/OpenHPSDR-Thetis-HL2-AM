# Thetis AM — VA2CST edition

A modified build of **OpenHPSDR Thetis** (MI0BOT fork, for the Hermes-Lite 2) with extra **AM transmit features**, an improved **TX monitor**, and **HL2 IO Board / ATU** improvements.

> Based on Thetis MI0BOT **2.10.3.15** (HL2, protocol 1).
> Every change in the source is wrapped in `// VA2CST - ... - begin` / `// VA2CST - ... - end` comments, so it is easy to find, review, or remove.

**Design rule:** nothing here changes the normal behaviour of Thetis unless you turn the new option on. The signal sent to the HL2 is never modified by the monitor features, and PureSignal keeps working as before.

---

## Contents

- [AM transmit features](#am-transmit-features)
  - [AM Transmit Asymmetry](#1-am-transmit-asymmetry)
  - [AM Carrier Control (AMC / DCC)](#2-am-carrier-control-amc--dcc)
- [TX monitor improvements](#tx-monitor-improvements)
  - [Mono monitor (I only)](#3-mono-monitor-i-only)
  - [Pre-PureSignal monitor](#4-pre-puresignal-monitor)
  - [Right-click on MON](#5-right-click-on-mon)
- [HL2 IO Board / ATU](#hl2-io-board--atu)
- [Roadmap](#roadmap)
- [Installation](#installation)
- [For developers](#for-developers)
- [Operating notes](#operating-notes)
- [Credits and license](#credits-and-license)

---

## AM transmit features

All AM options are in **Setup → DSP → AM/SAM**.

![AM/SAM setup page](docs/images/setup-dsp-am-sam.png)

### 1. AM Transmit Asymmetry

Group **"AM Transmit Asymmetry"**

Lets the positive modulation peaks go above 100 % while the negative peaks stay limited, as broadcast and vintage AM transmitters often do. This gives a louder, fuller AM signal without over-modulating on the negative side (no carrier pinch-off, no splatter from it).

| Setting | Range | Default | What it does |
|---|---|---|---|
| Enable | on / off | off | Turns the feature on |
| Positive peak | 100 – 300 % | 150 % | Maximum positive modulation |
| Negative limit | 50 – 100 % | 95 % | Maximum negative modulation |

Verified on an oscilloscope: negative peaks unchanged, positive peaks exactly ×1.50 at the 150 % setting.

> **Headroom:** keep the AM Carrier Level (Setup → Transmit → AM) at **100 %**, as in normal AM. The positive peaks are multiplied by *Positive peak* as long as the audio stays below about **65 % modulation**. Above that, a safety limit clips the top of the peaks at full scale (no splatter from going over). If you want positive peaks above 100 % modulation, lower the Carrier Level (for example about 64 % for 150 % positive with 100 % negative).
>
> ⚠️ **PEP:** PEP = (1 + positive modulation)² × carrier power. At Carrier Level 100 % the safety limit keeps it at **4 × the carrier power** or less. Make sure your amplifier can handle it.

![Asymmetric AM on the scope](docs/images/scope-am-asymmetry.png)

### 2. AM Carrier Control (AMC / DCC)

Group **"AM Carrier Control"**

Changes the carrier level according to the audio level.

- **AMC (AM Companding):** reduces the carrier during loud audio, for more talk power at the same PEP.
- **DCC (Dynamic Carrier Control):** reduces the carrier during pauses and low audio, to save power and reduce amplifier heating.

| Setting | Range | Default |
|---|---|---|
| Mode | Off / AMC / DCC | Off |
| Depth | 1 – 6 dB | 3 dB |
| Attack | 1 – 100 ms | 5 ms |
| Release | 20 – 2000 ms | 300 ms |

Note: in DCC mode, the carrier only returns to full level at about 100 % audio. A sensitivity setting may be added later.

---

## TX monitor improvements

Both options are in **Setup → Transmit → Monitor**.

![Monitor group](docs/images/setup-transmit-monitor.png)

### 3. Mono monitor (I only)

Checkbox **"Mono (I only)"** (default: on)

The TX monitor plays the I channel in both ears, in every mode. Before, the monitor was I in one ear and Q in the other, which sounds strange in headphones.

Only the monitor buffer is changed (`cmaster.c`); the TX signal is not touched.

### 4. Pre-PureSignal monitor

Checkbox **"Pre-PS"** (default: on)

With PureSignal active, the normal monitor plays the **predistorted** signal, which sounds rough or crackly. With this option, the monitor listens to the signal **before** the PureSignal correction, so you hear clean audio, while the HL2 still receives the corrected signal.

- Same latency and same TX→RX ramp as the original monitor, so no added click.
- Off in CW (CW sidetone is unchanged).

Technical summary (for developers):

- `wdsp/TXA.c` — `premon_capture()` takes a copy just before `xiqc` and resamples it to the output rate.
- `wdsp/main.c` — `premon_to_r2()` writes the copy into a shadow of the output ring `r2`, at the same index as the real output.
- `wdsp/iobuffs.c` — `fexchange0` reads it back at the same `r2_outidx`, with the same downslew gains (read-only copy of the state machine).
- `ChannelMaster/cmaster.c` — fills the monitor buffer from this copy when enabled.
- New exports: `SetTXAPreIQCMonitorRun`, `GetTXAPreIQCMonitor`, `SetMonitorPrePS`, `SetMonitorMono`.

### 5. Right-click on MON

Right-clicking the **MON** button on the main window opens **Setup → Transmit** directly.

---

## HL2 IO Board / ATU

These changes are also included in this build.

- **Longer ATU timeout:** raised from about 20 s to about **35 s**, longer than the IO Board firmware's own 30 s timeout. Slow tuners (for example the LDG AT-1000 Pro II) are no longer cut off.
- **SHIFT+TUN = tuner reset / bypass:** sends the reset/bypass command through the IO Board (AH-4: pass-through, LDG: toggles bypass). No RF is sent.
- **Hardware TUNE button:** a button on the KEY line (In2) starts an auto tune, like CTRL+TUN. Needs an external pull-up on KEY. No IO Board firmware change is needed.
- **CAT commands:**

  | Command | Action |
  |---|---|
  | `ZZTT1;` | Start an auto tune (same as CTRL+TUN) |
  | `ZZTT0;` | Stop the auto tune |
  | `ZZTT;` | Read: `1` while tuning, `0` otherwise |
  | `ZZTY1;` | Tuner reset/bypass (same as SHIFT+TUN) |

- **MIDI commands:** *HL2AutoTune* and *HL2TunerResetBypass*.

Companion IO Board firmware for the LDG AT-1000 Pro II:
[Aleziss/HL2IOBoard-LDG-AT1000-ProII](https://github.com/Aleziss/HL2IOBoard-LDG-AT1000-ProII)

---

## Roadmap

- [x] AM Transmit Asymmetry
- [x] AM Carrier Control (AMC / DCC)
- [x] Mono monitor
- [x] Pre-PureSignal monitor
- [ ] **SAM receive:** independent LSB / USB filter widths, and optional stereo output (LSB = left, USB = right) to help with selective fading
- [ ] DCC sensitivity setting

---

## Installation

This build replaces **three files** in an existing installation of Thetis MI0BOT **2.10.3.15**. There is no installer.

1. Close Thetis and back up your Thetis database.
2. In your Thetis program folder, rename the three original files:
   - `Thetis.exe` → `Thetis.exe.org`
   - `wdsp.dll` → `wdsp.dll.org`
   - `ChannelMaster.dll` → `ChannelMaster.dll.org`
3. Copy the three files from the [Releases](../../releases) zip into the same folder.
4. Start Thetis. The new options are off by default (except the two monitor options).

⚠️ **The three files must be replaced together.** Replacing only `Thetis.exe` will not work: the new options call functions that only exist in the new DLLs.

To go back to the original version, delete the three new files and remove `.org` from the originals.

<!-- VA2CST: confirm whether the database can be shared with the stock version -->

## For developers

- [DEVELOPERS.md](DEVELOPERS.md) explains how and why the code was changed.
- [`patches/`](patches/) has the exact differences from stock 2.10.3.15, ready for `git apply`.
- The modified source files are in [`Project Files/Source`](Project%20Files/Source). Every change is marked with `VA2CST` comments.

Building: same as upstream Thetis (Visual Studio, **Release / x64**). <!-- VA2CST: confirm the Visual Studio version -->

To see all changes, search the source for `VA2CST`.

---

## Operating notes

- **PureSignal in AM:** calibrate in 2TONE at the same power, then switch to AM (or use *Relax Tolerance*).
- **Checking PureSignal after changes:** "Correcting" status, feedback about 146, AmpView unchanged.
- **Monitor latency:** can be reduced in Setup → DSP → Options (Low Latency filter type, filter size, TX buffer size) and in the ASIO buffer settings.
- A low "thump" can be heard in the monitor at RX/TX transitions in AM. This also exists in stock Thetis (the carrier is DC in the I channel).

---

## Credits and license

- **Thetis** — Richard Samphire MW0LGE and contributors
- **HL2 fork** — Reid Campbell MI0BOT
- **WDSP** — Warren Pratt NR0V
- Original **PowerSDR** — FlexRadio Systems
- AM and monitor changes — **Claude Perreault, VA2CST / VA2HZ**

This project is distributed under the same license as Thetis (GNU GPL). See [LICENSE](LICENSE).

This is an experimental, unofficial build. Use at your own risk, and always check your transmitted signal.
