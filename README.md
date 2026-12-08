# **Nintendo3DS** Arm11 WiFi Driver
## All code and documentation for a fully working bare metal Arm11 driver for using the 3DS Atheros AR6014 chip.

A from-scratch, bare-metal driver for the Nintendo 3DS Wi-Fi chip (Atheros
AR6014, DWM-W028 module), taken from the AuroraOS project. The chip is driven
directly from the ARM11 over its SDIO/TMIO host controller. Nintendo's NWM
sysmodule is not used at runtime: only its firmware blobs, which each console
supplies from its own NAND.

This copy matches AuroraOS ARM11 core **v157** (2026-12-08). Every source file
is a byte-for-byte copy of the AuroraOS file at the same path, except
`src/os/wifi_ui.c` (an excerpt, see below).

## Status

**It works.** Verified on real hardware (New 3DS), from power-on to the
internet:

- Subsystem power (`CFG11_WIFICNT` bit 0) and the chip reset pulse (GPIO
  `0x10147028` bit 0).
- SDIO enumeration (CMD5 / CMD3 / CMD7). The chip identifies as an Atheros
  AR6014 (vendor `0x0271`, device `0x0201`) from its CIS.
- Register and memory access (CMD52 / CMD53, diagnostic window).
- BMI: the NWM firmware (stub, database patch, `Main.type1`/`type4`) is uploaded
  from the SD card and started.
- HTC handshake and `WMI_READY`: the firmware reports the console's MAC.
- 2.4 GHz scan (channel, signal, BSSID, security, SSID).
- Joining **open** and **WPA2-PSK** networks (WPA2/WPA3 transition networks
  join as WPA2). The 4-way and group-key handshakes run on the ARM11.
- Its own small IP stack: DHCP, ARP, DNS, ICMP ping, TCP client, UDP.
- An HTTP exchange inside one command, a TCP connection driven by the ARM9
  through shared rings (AuroraOS runs TLS 1.2 over it with BearSSL), up to two
  **background TCP connections** and a **listening socket**, and one **UDP
  port** for apps.
- Faster reads in network operations: one 128-byte block per CMD53, with the
  SDIO clock up to 16.8 MHz (about 160 to 300 KB/s on a New 3DS).
- Sessions that stop working are ended with a reason, so the next request
  joins again by itself.

Not done yet: WPA3 (SAE), UDP datagrams larger than one frame, keeping
out-of-order TCP segments, real-time delays in the boot, the 4-bit bus, and a
larger TCP window. Some recent changes (the second connection and listening in
core 127, the uncached Wi-Fi of core 155) have been tested on a PC but not yet
on a console. See `docs/wifi-summary.md` for the short history and
`docs/wifi.md` for everything else.

## Layout

The layout follows AuroraOS, so files can be copied across unchanged.

```
include/
  wifi.h         The interface: shared FCRAM blocks (WifiShared, WifiReq,
                 WifiNetIo, WifiTcp, WifiUdp, WifiFw), addresses, commands,
                 options, stages and status codes. Shared by both CPUs.
  crypto.h       SHA-1, HMAC, PBKDF2, the 802.11 PRF, AES-128 key wrap.
  appnet.h       The network API for apps (join, DNS, ping, TCP, UDP, HTTP(S),
                 downloads).
src/os/
  WiFi11.c       ARM11. The driver: power, SDIO, CMD52/53, BMI upload, HTC,
                 WMI, scan, join, frame I/O, network operations, the TCP and
                 UDP background service.
  Wpa11.c/.h     ARM11. WPA2-PSK (CCMP) EAPOL-Key 4-way and group handshakes.
  Net11.c/.h     ARM11. DHCP, ARP, DNS, ICMP echo, TCP client and listener, UDP.
  Crypto.c       Both CPUs. The crypto in crypto.h (the ARM9 makes the PMK).
  WiFi9.c        ARM9. Posts Wi-Fi commands to the ARM11 and waits for them.
  WiFiJoin.c     ARM9. Stages the firmware from SD, fills the join request,
                 explains a failed join.
  WiFiTcp.c      ARM9. The TCP rings (two channels).
  WiFiUdp.c      ARM9. The UDP rings.
  AppNet.c       ARM9. The network for apps and the Terminal's curl, on top of
                 the above (HTTP/1.0, redirects, chunked bodies, Range downloads,
                 HTTPS through AuroraOS's Tls.c).
  wifi_ui.c      Reference excerpt of AuroraOS os_main.c: the Wi-Fi Test screen
                 and Settings > Wi-Fi. Not compilable on its own.
tools/
  nwm_extract.py Extracts the six firmware blobs from a dumped NWM .code.
docs/
  wifi.md          Full status, architecture, register reference, protocol
                   notes, rules for changing the driver, credits.
  wifi-summary.md  Short summary suitable for a forum/Discord post.
```

## Using it from another OS

The driver is written against AuroraOS and includes some of its headers, which
are GPL-3.0 and are **not** in this repository. A host has to provide them (or
equivalents):

**ARM11 side** (`WiFi11.c`, `Wpa11.c`, `Net11.c`, `Crypto.c`)

- `core11.h`: `MMIO8`/`MMIO16`, the data-cache helpers (`dcache_clean`,
  `dcache_clean_line`, `dcache_clean_inval`), `core11_now_us()` (a
  free-running microsecond clock), and `audio.h`.
- `audio.h`: the cross-core command block (`AudioCtrl` at `AUDIO_CTRL_ADDR`),
  the commands `AUDIO_CMD_WIFI`, `AUDIO_CMD_WIFI_BOOT`, `AUDIO_CMD_WIFI_NET`,
  `AUDIO_PCM_ADDR`, and the core version constants AppNet checks
  (`AUDIO_TCP_VERSION`, `AUDIO_TCP_BG_VERSION`, `AUDIO_UDP_VERSION`,
  `AUDIO_TCP_LISTEN_VERSION`).
- The ARM11 main loop (AuroraOS `Core11.c`) calls `wifi11_init()` once, then
  `wifi11_probe()`, `wifi11_boot(opts)` or `wifi11_net(op)` when the ARM9 posts
  the matching command, and `wifi11_tick()` plus `wifi11_background()` on every
  pass. Since core 155 AuroraOS also turns the ARM11 caches and L2 off around
  Wi-Fi work (`wifi_pace()`); see `docs/wifi.md`, *Wi-Fi runs uncached*.
- Build the ARM11 code with **`-mno-unaligned-access`**. Without it GCC emits
  unaligned accesses that this core silently misplaces, which corrupts BMI
  command headers (`docs/wifi.md`, *Rules for changing the driver*).

**ARM9 side** (`WiFi9.c`, `WiFiJoin.c`, `WiFiTcp.c`, `WiFiUdp.c`, `AppNet.c`)

- `aurora.h` (types), `os_cache_sync()` (ARM9 data-cache clean and invalidate;
  FCRAM is not coherent between the cores), `timer.h` (`timer_ticks`,
  `timer_hz`, `timer_us_since`), FatFs (`ff.h`, for the firmware and saved
  network on SD).
- `WiFi9.c` and `AppNet.c` also call AuroraOS's screen and TLS code while they
  wait (`gpu_show_a`, `gpu_wait_idle`, `anim_flush`, `ui_idle`, `tls_*`). Stub
  or replace these for another front end.

Fixed addresses (adjust for your memory map; all are in `include/wifi.h`):
Wi-Fi SDIO controller at logical `0x10122000`, chip reset GPIO `0x10147028`,
`CFG11_WIFICNT` `0x10140180`, `WifiShared` at `0x233B0000`, firmware staging at
`0x23E00000`, HTTP reply buffer at `0x23200000`, TCP rings at `0x233F0000` and
`0x232F0000`, UDP rings at `0x233FC100`.

## Firmware

The Atheros firmware is Nintendo's copyright and is **not** included. It must
be loaded from removable storage at runtime and never embedded in a binary.
The driver expects `STUBDATA.BIN`, `STUBCODE.BIN`, `DATABASE.BIN`,
`MAINTYP1.BIN` and `MAINTYP4.BIN` in `SD:/Aurora/wifi/`.

- **On the console:** AuroraOS's Settings > Wi-Fi offers to copy them from the
  console's own NWM module when they are missing. It only reads the NAND. That
  copier (`FwDump.c`, `Nand.c`, `Aes.c`) is GPL-3.0 AuroraOS code and is not
  part of this repository.
- **On a PC:** dump the NWM sysmodule (title `0004013000002d02`) with
  GodMode9, then run:

```
python tools/nwm_extract.py <nwm.dec.code> fw/
```

## License

The Wi-Fi driver is licensed **GPL-2.0** (see `LICENSE`), separately from the
rest of AuroraOS (GPL-3.0). It derives from the ath6kl legacy driver (GPL-2.0)
as ported to the 3DS by Octoblimp, and from the Linux 3DS port, and GPL-2.0-only
code cannot be relicensed to GPL-3.0. Every source file carries an
`SPDX-License-Identifier: GPL-2.0` header.

## Credits

- **Octoblimp**: the ath6kl legacy driver ported to the 3DS. Register facts,
  the BMI/HIF bring-up, the firmware address map, the WMI scan and connect
  sequences.
- **The Linux 3DS port** (techflashYT, Peugeot205GTI): subsystem power, the
  boot finish sequence, HTC timing, the AR6014's auth and cipher values. It
  follows nocash's wifiboot (GBATEK).
- **ath6kl** (Linux, GPL-2.0): the protocol reference for BMI, HTC and WMI.
- **Cracko298**: the second TCP connection and listening (core 127, PR 45).
- **Belligerently**: frames over 512 bytes (core 156, PR 59).
- GBATEK, 3dbrew, the retail NWM module (reverse-engineered with rizin), and
  the RFCs and IEEE standards named in `docs/wifi.md`.

Full credits, with which fact came from where, are in `docs/wifi.md`,
*License and credits*.
