/* SPDX-License-Identifier: GPL-2.0 */
/* LICENSE: GPL-2.0, part of the Wi-Fi driver. See docs/wifi.md "License and
 * credits".
 *
 * REFERENCE EXCERPT, NOT A STANDALONE FILE. These are the Wi-Fi parts of
 * AuroraOS's src/os/os_main.c, copied unchanged: the Wi-Fi Test screen
 * (wifitest_draw, wifi_test_screen) and Settings > Wi-Fi (saved networks in
 * SD:/Aurora/wifi/network.txt and networks.txt, the network list, the
 * password keyboard, the join, wifi_screen). They call AuroraOS's UI,
 * drawing, animation, string, input, FatFs and localisation code (ui.h,
 * anim.h, lang.h, screen and settings helpers in os_main.c), which is
 * GPL-3.0 and not in this repository. Use it as a guide to driving the
 * driver from a front end; see README.md "Using it from another OS". */
#include "wifi.h"

/* ---- os_main.c: wifi_ip() ------------------------------------------------ */
/* a.b.c.d at p; returns the end. */
static char *wifi_ip(char *p, u32 ip) {
  for (int i = 3; i >= 0; i--) {
    snd_u32(p, (ip >> (i * 8)) & 0xFFu);
    while (*p)
      p++;
    if (i)
      *p++ = '.';
  }
  *p = '\0';
  return p;
}

/* ---- os_main.c: Wi-Fi Test and Settings > Wi-Fi ------------------------ */
/* Wi-Fi Test. GPL-2.0: part of the Wi-Fi driver (ath6kl-derived; credit
 * Octoblimp). See docs/wifi.md "License and credits". */
static void wifi_hex4(char *out, u32 v) {
  static const char d[] = "0123456789ABCDEF";
  for (int i = 0; i < 4; i++)
    out[i] = d[(v >> ((3 - i) * 4)) & 0xF];
  out[4] = '\0';
}

static void wifitest_draw(const WifiShared *w);

static int wifi_load_firmware(u32 main_type) {
  static FATFS fwfs;
  ((WifiFw *)WIFI_FW_ADDR)->magic = 0;
  if (f_mount(&fwfs, "", 1) != FR_OK) {
    f_mount(NULL, "", 0);
    return 0;
  }
  int ok = wifi_fw_stage(main_type);
  f_mount(NULL, "", 0);
  return ok;
}

/* The recipe L and R boot with; Y cycles it. */
static u32 wifi_opts = 0;
static int wifi_preset = 0;

/* A command's progress, then its outcome, right of the title. */
static char wifi_status[40];

static void wifitest_draw(const WifiShared *w) {
  clear_screen(VRAM_BOT_A, BOT_FB_SIZE, COLOR_HM_BG);
  draw_string(VRAM_BOT_A, 8, 6, BOT_SCREEN_HEIGHT, L(STR_WIFI_TEST),
              COLOR_HM_TEXT2, COLOR_HM_BG);
  if (wifi_status[0]) {
    int n = 0;
    while (wifi_status[n])
      n++;
    draw_string(VRAM_BOT_A, BOT_SCREEN_WIDTH - 8 - n * 8, 6, BOT_SCREEN_HEIGHT,
                wifi_status, COLOR_AURORA, COLOR_HM_BG);
  }

  /* Room for the longest line any values can make (about 90 characters):
   * WifiShared holds whatever was in FCRAM until a core writes it. */
  char line[128], num[16], *p;
  int alive = audio_alive();

  p = snd_cpy(line, alive ? "core v" : "core? v");
  snd_u32(num, audio_version());
  p = snd_cpy(p, num);
  p = snd_cpy(p, " ph ");
  snd_u32(num, w->phase);
  p = snd_cpy(p, num);
  p = snd_cpy(p, " clk ");
  wifi_hex4(num, w->clk);
  p = snd_cpy(p, num);
  p = snd_cpy(p, " t/o ");
  snd_u32(num, w->timeouts);
  snd_cpy(p, num);
  Color pc = (w->phase == WIFI_PH_DONE) ? COLOR_AURORA : COLOR_ORANGE;
  draw_string(VRAM_BOT_A, 8, 22, BOT_SCREEN_HEIGHT, line, pc, COLOR_HM_BG);

  draw_string(VRAM_BOT_A, 8, 38, BOT_SCREEN_HEIGHT,
              "idx  arg      resp      s0/s1", COLOR_HM_TEXT2, COLOR_HM_BG);

  u32 n = w->nlog;
  u32 nmax = (w->boot_step != WIFI_BOOT_NONE) ? 4u : 8u; /* room for the boot lines */
  if (n > nmax)
    n = nmax;
  for (u32 i = 0; i < n; i++) {
    const WifiCmd *e = &w->log[i];
    p = snd_cpy(line, "C");
    snd_u32(num, (u32)(e->cmd & 0x3F));
    if ((e->cmd & 0x3F) < 10) {
      *p++ = '0';
      *p = '\0';
    }
    p = snd_cpy(p, num);
    *p++ = ' ';
    wifi_hex4(num, (u16)(e->arg >> 16));
    p = snd_cpy(p, num);
    wifi_hex4(num, (u16)e->arg);
    p = snd_cpy(p, num);
    *p++ = ' ';
    snd_hex(num, e->resp);
    p = snd_cpy(p, num);
    *p++ = ' ';
    wifi_hex4(num, e->stat0);
    p = snd_cpy(p, num);
    *p++ = '/';
    wifi_hex4(num, e->stat1);
    snd_cpy(p, num);
    int good = (e->ok == 1) && (e->resp != 0) && (e->resp != 0xFFFFFFFF);
    draw_string(VRAM_BOT_A, 8, 52 + (int)i * 13, BOT_SCREEN_HEIGHT, line,
                good ? COLOR_AURORA : (e->ok == 2 ? COLOR_ORANGE : COLOR_HM_TEXT2),
                COLOR_HM_BG);
  }

  if (w->boot_step != WIFI_BOOT_NONE) {
    p = snd_cpy(line, "hb ");
    snd_hex(num, w->hb);
    p = snd_cpy(p, num + 2);
    p = snd_cpy(p, " sl ");
    snd_hex(num, w->soc_sleep);
    p = snd_cpy(p, num + 2);
    p = snd_cpy(p, " sc ");
    snd_hex(num, w->soc_scratch);
    snd_cpy(p, num + 2);
    draw_string(VRAM_BOT_A, 8, 122, BOT_SCREEN_HEIGHT, line, COLOR_HM_TEXT2,
               COLOR_HM_BG);

    p = snd_cpy(line, "drop ");
    snd_u32(num, w->htc_drained & 0xFFFFu);
    p = snd_cpy(p, num);
    *p++ = '/';
    wifi_hex4(num, w->htc_drained >> 16);
    p = snd_cpy(p, num);
    p = snd_cpy(p, " cc ");
    snd_hex(num, w->htc_regs2);
    p = snd_cpy(p, num + 2);
    p = snd_cpy(p, " t ");
    snd_u32(num, w->htc_try);
    p = snd_cpy(p, num);
    *p++ = '/';
    snd_u32(num, w->htc_err);
    snd_cpy(p, num);
    draw_string(VRAM_BOT_A, 8, 136, BOT_SCREEN_HEIGHT, line, COLOR_HM_TEXT2,
               COLOR_HM_BG);

    p = snd_cpy(line, "tr ");
    snd_u32(num, w->trace >> 24);
    p = snd_cpy(p, num);
    *p++ = '/';
    snd_u32(num, w->trace & 0xFFFFu);
    p = snd_cpy(p, num);
    p = snd_cpy(p, " f ");
    wifi_hex4(num, w->fail_cmd);
    p = snd_cpy(p, num);
    *p++ = ' ';
    snd_hex(num, w->fail_stat);
    p = snd_cpy(p, num + 2);
    p = snd_cpy(p, " @");
    snd_u32(num, (w->fail_at >> 28) & 0xFu);
    p = snd_cpy(p, num);
    *p++ = ':';
    snd_u32(num, w->fail_at & 0xFFFFFFu);
    p = snd_cpy(p, num);
    p = snd_cpy(p, " x ");
    snd_u32(num, w->bmi_extra);
    p = snd_cpy(p, num);
    *p++ = '/';
    snd_u32(num, w->bmi_bc);
    snd_cpy(p, num);
    draw_string(VRAM_BOT_A, 8, 108, BOT_SCREEN_HEIGHT, line, COLOR_HM_TEXT2,
               COLOR_HM_BG);

    if (w->wmi_stage != WIFI_WMI_NONE) {
      /* The scan: networks found, events, the last command error, the
       * strongest network's name. */
      static const char *const st[] = {"-", "setup", "scanning", "done",
                                       "timeout"};
      int best = -1;
      for (u32 i = 0; i < w->bss_count && i < WIFI_BSS_MAX; i++)
        if (best < 0 || w->bss[i].rssi > w->bss[best].rssi)
          best = (int)i;
      p = snd_cpy(line, w->fw_assert ? "ASSERT " : "scan ");
      p = snd_cpy(p, w->wmi_stage <= WIFI_WMI_TIMEOUT ? st[w->wmi_stage] : "?");
      *p++ = ' ';
      snd_u32(num, w->bss_count);
      p = snd_cpy(p, num);
      p = snd_cpy(p, " nets ");
      if (best >= 0) {
        u32 n = w->bss[best].ssid_len;
        for (u32 k = 0; k < n && k < 16; k++) {
          char ch = (char)w->bss[best].ssid[k];
          *p++ = (ch >= 32 && ch < 127) ? ch : '?';
        }
      } else if (w->wmi_errors) {
        p = snd_cpy(p, "err ");
        wifi_hex4(num, w->wmi_cmderr & 0xFFFFu);
        p = snd_cpy(p, num);
      }
      *p = 0;
      Color sc = w->bss_count ? COLOR_AURORA : COLOR_ORANGE;
      if (w->conn_stage != WIFI_CONN_NONE) {
        /* A join replaces it: how far it got, the address, pings. */
        static const char *const cs[] = {
            "-",      "noreq", "notfound", "secured", "assoc",
            "failed", "keys",  "badpass", "linked",  "dhcp", "nodhcp", "ip",
            "arp",    "ping",  "noping",   "done"};
        p = snd_cpy(line, "join ");
        p = snd_cpy(p, w->conn_stage <= WIFI_CONN_DONE ? cs[w->conn_stage]
                                                        : "?");
        if (w->ip) {
          *p++ = ' ';
          p = wifi_ip(p, w->ip);
        } else if (w->conn_reason) {
          p = snd_cpy(p, " r");
          snd_u32(num, w->conn_reason & 0xFFu);
          p = snd_cpy(p, num);
        }
        if (w->ping_sent) {
          *p++ = ' ';
          snd_u32(num, w->ping_ok);
          p = snd_cpy(p, num);
          *p++ = '/';
          snd_u32(num, w->ping_sent);
          p = snd_cpy(p, num);
        }
        *p = 0;
        sc = w->conn_stage == WIFI_CONN_DONE ? COLOR_AURORA : COLOR_ORANGE;
      }
      draw_string(VRAM_BOT_A, 8, 150, BOT_SCREEN_HEIGHT, line, sc,
                  COLOR_HM_BG);
    } else {
      /* The CMD53 write styles; style 2 is CMD52. */
      static const int styles[4] = {0, 1, 3, 4};
      p = snd_cpy(line, "s ");
      for (int i = 0; i < 4; i++) {
        snd_hex(num, w->htc_snap[styles[i]]);
        p = snd_cpy(p, num + 2);
        *p++ = ' ';
      }
      *p = 0;
      draw_string(VRAM_BOT_A, 8, 150, BOT_SCREEN_HEIGHT, line, COLOR_HM_TEXT2,
                  COLOR_HM_BG);
    }
  }

  /* Parse the CIS for the CISTPL_MANFID (0x20) tuple: manufacturer + card ID.
   * Atheros vendor = 0x0271. */
  {
    u32 manf = 0, card = 0;
    int found = 0, pos = 0;
    for (int g = 0; g < 24 && pos + 1 < 48; g++) {
      u8 code = w->cis[pos];
      if (code == 0xFF)
        break; /* end of CIS */
      if (code == 0x00) {
        pos++;
        continue;
      } /* null tuple */
      u8 link = w->cis[pos + 1];
      if (code == 0x20 && pos + 5 < 48) {
        manf = w->cis[pos + 2] | ((u32)w->cis[pos + 3] << 8);
        card = w->cis[pos + 4] | ((u32)w->cis[pos + 5] << 8);
        found = 1;
        break;
      }
      pos += 2 + link;
    }
    if (found && manf == 0x0271)
      p = snd_cpy(line, "ATHEROS ");
    else
      p = snd_cpy(line, "id ");
    wifi_hex4(num, manf);
    p = snd_cpy(p, num);
    *p++ = ':';
    wifi_hex4(num, card);
    p = snd_cpy(p, num);
    p = snd_cpy(p, "  fn1 ");
    p = snd_cpy(p, (w->ior & 0x02) ? "RDY" : "no");
    p = snd_cpy(p, "  wc ");
    wifi_hex4(num, w->wificnt & 0xFFu);
    p = snd_cpy(p, num);
    p = snd_cpy(p, " o ");
    snd_u32(num, wifi_opts);
    p = snd_cpy(p, num);
    Color mc = (found && manf == 0x0271) ? COLOR_AURORA : COLOR_WHITE;
    draw_string(VRAM_BOT_A, 8, BOT_SCREEN_HEIGHT - 72, BOT_SCREEN_HEIGHT, line,
                mc, COLOR_HM_BG);
  }

  /* Boot progress, or the probe's diag-window reads. */
  if (w->boot_step != WIFI_BOOT_NONE) {
    static const char *const bl[] = {"NONE", "NOFW", "BADVER", "HI",
                                     "STUB", "MAIN", "DONE"};
    u32 bs = w->boot_step;
    p = snd_cpy(line, "FW T");
    snd_u32(num, w->fw_type);
    p = snd_cpy(p, num);
    *p++ = ' ';
    p = snd_cpy(p, bs <= WIFI_BOOT_DONE ? bl[bs] : "?");
    p = snd_cpy(p, " rdy ");
    snd_u32(num, w->boot_ready);
    p = snd_cpy(p, num);
    p = snd_cpy(p, " s ");
    snd_u32(num, w->bmi_sends);
    p = snd_cpy(p, num);
    p = snd_cpy(p, " nc ");
    snd_u32(num, w->bmi_nocred);
    p = snd_cpy(p, num);
    if (w->boot_tries > 1) {
      p = snd_cpy(p, " b ");
      snd_u32(num, w->boot_tries);
      p = snd_cpy(p, num);
    }
    p = snd_cpy(p, " pl ");
    snd_u32(num, w->bmi_polls);
    p = snd_cpy(p, num);
    *p = 0;
    Color bc = w->boot_ready == 1  ? COLOR_AURORA
               : (bs == WIFI_BOOT_NOFW || bs == WIFI_BOOT_BADVER) ? COLOR_ORANGE
                                                                  : COLOR_HM_TEXT2;
    draw_string(VRAM_BOT_A, 8, BOT_SCREEN_HEIGHT - 58, BOT_SCREEN_HEIGHT, line,
                bc, COLOR_HM_BG);

    if (w->htc_ready) {
      p = snd_cpy(line, "HTC id ");
      wifi_hex4(num, w->htc_msgid);
      p = snd_cpy(p, num);
      p = snd_cpy(p, " cr ");
      snd_u32(num, w->htc_credits);
      p = snd_cpy(p, num);
      p = snd_cpy(p, " sz ");
      snd_u32(num, w->htc_credsz);
      p = snd_cpy(p, num);
      if (w->htc_stage >= WIFI_HTC_CONNECTED) {
        p = snd_cpy(p, " ep ");
        snd_u32(num, w->htc_ep);
        p = snd_cpy(p, num);
      }
      *p = 0;
    } else {
      /* mb is fw_dbrd: the stub readback, or a mailbox 0 peek if nothing was
       * flagged while waiting for HTC_READY. */
      p = snd_cpy(line, "r ");
      snd_hex(num, w->htc_regs);
      p = snd_cpy(p, num);
      p = snd_cpy(p, " mb ");
      snd_hex(num, w->fw_dbrd);
      snd_cpy(p, num);
    }
    draw_string(VRAM_BOT_A, 8, BOT_SCREEN_HEIGHT - 44, BOT_SCREEN_HEIGHT, line,
                (w->htc_msgid == 1) ? COLOR_AURORA : COLOR_HM_TEXT2, COLOR_HM_BG);
  } else {
    p = snd_cpy(line, "diag ");
    snd_hex(num, w->diag_a);
    p = snd_cpy(p, num);
    *p++ = ' ';
    snd_hex(num, w->diag_b);
    snd_cpy(p, num);
    int ok = (w->diag_a != 0 && w->diag_a != 0xFFFFFFFF) ||
             (w->diag_b != 0 && w->diag_b != 0xFFFFFFFF);
    draw_string(VRAM_BOT_A, 8, BOT_SCREEN_HEIGHT - 44, BOT_SCREEN_HEIGHT, line,
                ok ? COLOR_AURORA : COLOR_ORANGE, COLOR_HM_BG);
  }
  if (w->boot_step != WIFI_BOOT_NONE) {
    if (w->wmi_event) {
      p = snd_cpy(line, "WMI ");
      wifi_hex4(num, w->wmi_event);
      p = snd_cpy(p, num);
      p = snd_cpy(p, " MAC ");
      for (int i = 0; i < 6; i++) {
        u32 b = (i < 4) ? ((w->wmi_mac0 >> (i * 8)) & 0xFFu)
                        : ((w->wmi_mac1 >> ((i - 4) * 8)) & 0xFFu);
        wifi_hex4(num, b);
        p = snd_cpy(p, num + 2); /* the low two digits */
      }
      *p = 0;
    } else {
      p = snd_cpy(line, "HTC ep ");
      snd_u32(num, w->htc_ep);
      p = snd_cpy(p, num);
      p = snd_cpy(p, " st ");
      snd_u32(num, w->htc_status);
      p = snd_cpy(p, num);
      p = snd_cpy(p, " sg ");
      snd_u32(num, w->htc_stage);
      p = snd_cpy(p, num);
      p = snd_cpy(p, " r ");
      snd_hex(num, w->htc_regs);
      snd_cpy(p, num);
    }
    draw_string(VRAM_BOT_A, 8, BOT_SCREEN_HEIGHT - 30, BOT_SCREEN_HEIGHT, line,
                (w->wmi_event == 0x1001) ? COLOR_AURORA : COLOR_ORANGE,
                COLOR_HM_BG);
  } else {
    p = snd_cpy(line, "BMI ver ");
    snd_hex(num, w->bmi_ver);
    p = snd_cpy(p, num);
    p = snd_cpy(p, " ty ");
    snd_hex(num, w->bmi_type);
    snd_cpy(p, num);
    int bmi_ok = w->bmi_ver != 0 && w->bmi_ver != 0xFFFFFFFF;
    draw_string(VRAM_BOT_A, 8, BOT_SCREEN_HEIGHT - 30, BOT_SCREEN_HEIGHT, line,
                bmi_ok ? COLOR_AURORA : COLOR_HM_TEXT2, COLOR_HM_BG);
  }

  draw_string(VRAM_BOT_A, 8, BOT_SCREEN_HEIGHT - 15, BOT_SCREEN_HEIGHT,
              "A:Probe R:T4 L:T1 Y:opt B", COLOR_HM_TEXT2,
              COLOR_HM_BG);
  screen_present_bottom();
}

/* Set while Settings > Wi-Fi runs a command: draws its progress, with CPU
 * drawing only, in place of the test screen. */
static void (*wifi_run_draw)(const WifiShared *w, u32 ms);

/* 1 while a command whose wait was abandoned is still running: the core would
 * skip a command posted on top of it. */
static int wifi_core_busy(WifiShared *w) {
  if (wifi_direct_off())
    return 0;
  if (!wifi_run_draw) {
    snd_cpy(wifi_status, "core still busy");
    wifitest_draw(w);
  }
  return 1;
}

/* Posts a probe (boot 0) or a boot with the staged firmware, and waits for
 * the core, redrawing every half second with `label` and the seconds waited.
 * B once sets *stop and keeps waiting; B again stops waiting. Returns 1 when
 * the core finished. */
static int wifi_run(WifiShared *w, int boot, u32 opts, u32 max_ms, int *stop,
                    u32 *waited_ms, const char *label) {
  u32 shown = 0xFFFFFFFFu, polled = 0xFFFFFFFFu;
  int done = 0;

  *waited_ms = 0;
  if (wifi_core_busy(w))
    return 0;
  wifi_direct_on();
  if (boot)
    wifi_boot(opts);
  else
    wifi_probe();

  u32 t0 = timer_ticks();
  for (;;) {
    u32 ms = timer_us_since(t0) / 1000u;
    if (ms / 20u != polled) { /* wifi_get flushes the caches */
      polled = ms / 20u;
      wifi_get(w);
      if (wifi_done()) {
        done = 1;
        break;
      }
    }
    if (ms >= max_ms || *stop >= 2)
      break;
    if (wifi_run_draw) {
      if (ms / 100u != shown) {
        shown = ms / 100u;
        wifi_run_draw(w, ms);
      }
    } else if (ms / 500u != shown) {
      shown = ms / 500u;
      char *p = wifi_status, num[12];
      p = snd_cpy(p, *stop ? "stop " : "");
      p = snd_cpy(p, label);
      *p++ = ' ';
      snd_u32(num, ms / 1000u);
      p = snd_cpy(p, num);
      snd_cpy(p, "s");
      wifitest_draw(w);
    }
    if (get_keys_down() & BUTTON_B)
      (*stop)++;
    ui_idle();
  }
  *waited_ms = timer_us_since(t0) / 1000u;
  wifi_direct_off();
  wifi_get(w);
  return done;
}

/* A, R and L: one command, its outcome left on screen. */
static void wifi_run_one(WifiShared *w, int boot, u32 main_type, u32 opts) {
  int stop = 0;
  u32 ms;
  char label[16], *p = label;
  if (boot) {
    if (!wifi_load_firmware(main_type)) {
      snd_cpy(wifi_status, "no firmware");
      wifitest_draw(w);
      return;
    }
    p = snd_cpy(p, main_type == WIFI_FW_TYPE4 ? "T4 o" : "T1 o");
    snd_u32(p, opts);
  } else {
    snd_cpy(p, "probe");
  }
  int done = wifi_run(w, boot, opts, boot ? 300000u : 30000u, &stop, &ms, label);
  if (done)
    wifi_status[0] = '\0';
  else
    snd_cpy(wifi_status, "core still busy");
  wifitest_draw(w);
}

static void wifi_test_screen(void) {
  settings_header(ASSET_ICON_GLOBE_64, icon_wifi_bits, L(STR_WIFI_TEST),
                  COLOR_WHITE);
  static WifiShared w;
  wifi_status[0] = '\0';
  wifi_get(&w);
  wifitest_draw(&w); /* lets the screen's slide run before the core is busy */
  wifi_run_one(&w, 0, 0, 0);
  while (1) {
    u32 k = get_keys_down();
    int tx, ty;
    if (k & (BUTTON_A | BUTTON_R | BUTTON_L))
      wifi_status[0] = '\0';
    if ((k & BUTTON_A) || touch_tap(&tx, &ty)) {
      ui_sound_select();
      wifi_run_one(&w, 0, 0, 0);
    }
    if (k & BUTTON_R)
      wifi_run_one(&w, 1, WIFI_FW_TYPE4, wifi_opts);
    if (k & BUTTON_L)
      wifi_run_one(&w, 1, WIFI_FW_TYPE1, wifi_opts);
    if (k & BUTTON_Y) {
      /* 0 (default) boots with the firmware patch registered, connects every
       * service and scans actively; 64 scans passively, 32 connects WMI
       * control alone, 16 skips the stub_data rewrite. */
      static const u32 presets[] = {0, WIFI_OPT_PASSIVE, WIFI_OPT_CTRL_ONLY,
                                    WIFI_OPT_NO_STUB2};
      wifi_preset = (wifi_preset + 1) % 4;
      wifi_opts = presets[wifi_preset];
      wifitest_draw(&w);
    }
    if (k & BUTTON_B) {
      wifi_direct_off(); /* stays direct if the core is still busy */
      ui_sound_back();
      return;
    }
    ui_idle();
  }
}

/* Settings > Wi-Fi: search, pick a network, type a secured one's password,
 * join an open one. GPL-2.0: part of the Wi-Fi driver (docs/wifi.md "License
 * and credits"). The network is kept in SD:/Aurora/wifi/network.txt
 * (WIFI_NET_FILE). */

static FATFS wifi_fs;

static int wifi_len(const char *s) {
  int n = 0;
  while (s[n])
    n++;
  return n;
}

static int wifi_streq(const char *a, const char *b) {
  while (*a && *a == *b) {
    a++;
    b++;
  }
  return *a == *b;
}

static void wifi_wipe(char *s, int n) {
  volatile char *v = s;
  for (int i = 0; i < n; i++)
    v[i] = 0;
}

/* `line` starting with `key`: the rest of it into `out`. */
static int wifi_kv(const char *line, const char *key, char *out, int size) {
  int k = 0, n = 0;
  for (; key[k]; k++)
    if (line[k] != key[k])
      return 0;
  while (line[k + n] && n < size - 1) {
    out[n] = line[k + n];
    n++;
  }
  out[n] = '\0';
  return 1;
}

#define WIFI_SAVED_MAX 8

typedef struct {
  char ssid[33];
  char pass[WIFI_PASS_MAX];
} WifiProfile;

static WifiProfile wifi_profiles[WIFI_SAVED_MAX];
static int wifi_profile_count;

static int wifi_profile_find(const char *ssid) {
  for (int i = 0; i < wifi_profile_count; i++)
    if (wifi_streq(wifi_profiles[i].ssid, ssid))
      return i;
  return -1;
}

static int wifi_profiles_write_fs(void) {
  static FIL f;
  static char buf[WIFI_SAVED_MAX * 112 + 16];
  char *p = buf;
  for (int i = 0; i < wifi_profile_count; i++) {
    p = snd_cpy(p, "ssid=");
    p = snd_cpy(p, wifi_profiles[i].ssid);
    p = snd_cpy(p, "\r\npassword=");
    p = snd_cpy(p, wifi_profiles[i].pass);
    p = snd_cpy(p, "\r\n");
  }
  UINT n = (UINT)(p - buf), bw = 0;
  int ok = 0;
  if (f_open(&f, WIFI_NETS_FILE, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK) {
    ok = (n == 0) || (f_write(&f, buf, n, &bw) == FR_OK && bw == n);
    ok = f_close(&f) == FR_OK && ok;
  }
  wifi_wipe(buf, sizeof(buf));
  return ok;
}

static int wifi_active_write_fs(const char *ssid, const char *pass) {
  static FIL f;
  static char buf[160];
  char *p = snd_cpy(buf, "ssid=");
  p = snd_cpy(p, ssid);
  p = snd_cpy(p, "\r\npassword=");
  p = snd_cpy(p, pass);
  p = snd_cpy(p, "\r\n");
  UINT n = (UINT)(p - buf), bw = 0;
  int ok = 0;
  if (f_open(&f, WIFI_NET_FILE, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK) {
    ok = f_write(&f, buf, n, &bw) == FR_OK && bw == n;
    ok = f_close(&f) == FR_OK && ok;
  }
  wifi_wipe(buf, sizeof(buf));
  return ok;
}

static void wifi_saved_load(void) {
  static FIL f;
  static char buf[WIFI_SAVED_MAX * 112 + 64];
  UINT br = 0;
  wifi_saved_ssid[0] = '\0';
  wifi_saved_pass[0] = '\0';
  wifi_profile_count = 0;
  if (f_mount(&wifi_fs, "", 1) == FR_OK) {
    /* 1. Active network (WIFI_NET_FILE, also read by C SDK apps) */
    if (f_open(&f, WIFI_NET_FILE, FA_READ) == FR_OK) {
      if (f_read(&f, buf, 255, &br) != FR_OK)
        br = 0;
      f_close(&f);
      buf[br] = '\0';
      for (char *l = buf; *l;) {
        char *e = l;
        while (*e && *e != '\r' && *e != '\n')
          e++;
        int more = *e != '\0';
        *e = '\0';
        if (!wifi_kv(l, "ssid=", wifi_saved_ssid, sizeof(wifi_saved_ssid)))
          wifi_kv(l, "password=", wifi_saved_pass, sizeof(wifi_saved_pass));
        l = more ? e + 1 : e;
      }
      wifi_wipe(buf, 256);
    }
    /* 2. Multi-network list (WIFI_NETS_FILE) */
    if (f_open(&f, WIFI_NETS_FILE, FA_READ) == FR_OK) {
      if (f_read(&f, buf, sizeof(buf) - 1, &br) != FR_OK)
        br = 0;
      f_close(&f);
      buf[br] = '\0';
      char cur_ssid[33], cur_pass[WIFI_PASS_MAX];
      cur_ssid[0] = '\0';
      cur_pass[0] = '\0';
      for (char *l = buf; *l;) {
        char *e = l;
        while (*e && *e != '\r' && *e != '\n')
          e++;
        int more = *e != '\0';
        *e = '\0';
        char tmp_ssid[33];
        if (wifi_kv(l, "ssid=", tmp_ssid, sizeof(tmp_ssid))) {
          if (cur_ssid[0] && wifi_profile_find(cur_ssid) < 0 &&
              wifi_profile_count < WIFI_SAVED_MAX) {
            hm_str_copy(wifi_profiles[wifi_profile_count].ssid, cur_ssid);
            hm_str_copy(wifi_profiles[wifi_profile_count].pass, cur_pass);
            wifi_profile_count++;
          }
          hm_str_copy(cur_ssid, tmp_ssid);
          cur_pass[0] = '\0';
        } else {
          wifi_kv(l, "password=", cur_pass, sizeof(cur_pass));
        }
        l = more ? e + 1 : e;
      }
      if (cur_ssid[0] && wifi_profile_find(cur_ssid) < 0 &&
          wifi_profile_count < WIFI_SAVED_MAX) {
        hm_str_copy(wifi_profiles[wifi_profile_count].ssid, cur_ssid);
        hm_str_copy(wifi_profiles[wifi_profile_count].pass, cur_pass);
        wifi_profile_count++;
      }
      wifi_wipe(cur_pass, sizeof(cur_pass));
      wifi_wipe(buf, sizeof(buf));
    }
  }
  f_mount(NULL, "", 0);
  /* Ensure legacy single saved network is always present in the list. */
  if (wifi_saved_ssid[0] && wifi_profile_find(wifi_saved_ssid) < 0 &&
      wifi_profile_count < WIFI_SAVED_MAX) {
    hm_str_copy(wifi_profiles[wifi_profile_count].ssid, wifi_saved_ssid);
    hm_str_copy(wifi_profiles[wifi_profile_count].pass, wifi_saved_pass);
    wifi_profile_count++;
  }
}

static int wifi_saved_store(const char *ssid, const char *pass) {
  int idx = wifi_profile_find(ssid);
  if (idx >= 0) {
    /* Move existing network to slot 0 (most recently used) and update pass */
    for (int i = idx; i > 0; i--)
      wifi_profiles[i] = wifi_profiles[i - 1];
  } else {
    if (wifi_profile_count < WIFI_SAVED_MAX)
      wifi_profile_count++;
    for (int i = wifi_profile_count - 1; i > 0; i--)
      wifi_profiles[i] = wifi_profiles[i - 1];
  }
  wifi_kv(ssid, "", wifi_profiles[0].ssid, sizeof(wifi_profiles[0].ssid));
  wifi_kv(pass, "", wifi_profiles[0].pass, sizeof(wifi_profiles[0].pass));

  int ok = 0;
  if (f_mount(&wifi_fs, "", 1) == FR_OK) {
    f_mkdir("Aurora");
    f_mkdir("Aurora/wifi");
    ok = wifi_active_write_fs(ssid, pass);
    wifi_profiles_write_fs();
  }
  f_mount(NULL, "", 0);
  if (ok) {
    wifi_kv(ssid, "", wifi_saved_ssid, sizeof(wifi_saved_ssid));
    wifi_kv(pass, "", wifi_saved_pass, sizeof(wifi_saved_pass));
  }
  return ok;
}

static int wifi_saved_forget_one(const char *ssid) {
  int idx = wifi_profile_find(ssid);
  if (idx >= 0) {
    wifi_wipe(wifi_profiles[idx].pass, sizeof(wifi_profiles[idx].pass));
    for (int i = idx; i + 1 < wifi_profile_count; i++)
      wifi_profiles[i] = wifi_profiles[i + 1];
    wifi_profile_count--;
  }
  int was_active = wifi_saved_ssid[0] && wifi_streq(ssid, wifi_saved_ssid);
  int ok = 0;
  if (f_mount(&wifi_fs, "", 1) == FR_OK) {
    f_mkdir("Aurora");
    f_mkdir("Aurora/wifi");
    ok = wifi_profiles_write_fs();
    if (was_active) {
      if (wifi_profile_count > 0) {
        ok = wifi_active_write_fs(wifi_profiles[0].ssid,
                                  wifi_profiles[0].pass) && ok;
      } else {
        FRESULT fr = f_unlink(WIFI_NET_FILE);
        ok = (fr == FR_OK || fr == FR_NO_FILE) && ok;
      }
    }
  }
  f_mount(NULL, "", 0);
  if (was_active) {
    if (wifi_profile_count > 0) {
      hm_str_copy(wifi_saved_ssid, wifi_profiles[0].ssid);
      hm_str_copy(wifi_saved_pass, wifi_profiles[0].pass);
    } else {
      wifi_wipe(wifi_saved_ssid, sizeof(wifi_saved_ssid));
      wifi_wipe(wifi_saved_pass, sizeof(wifi_saved_pass));
    }
  }
  return ok;
}

typedef struct {
  char ssid[33];
  int rssi;    /* dBm; 0 when the last search did not see it */
  int secured; /* privacy bit; for a saved network unseen, a password kept */
  int sec;     /* WIFI_SEC_*: the best any of its access points offers */
} WifiNet;

static WifiNet wn[WIFI_BSS_MAX + WIFI_SAVED_MAX];
static int wn_count, wn_searched;
static AnimList wn_list = {.count = 1, .visible = SET_VISIBLE,
                           .step = ROW_STEP};

static int wn_find(const char *ssid) {
  for (int i = 0; i < wn_count; i++)
    if (wifi_streq(wn[i].ssid, ssid))
      return i;
  return -1;
}

/* All saved networks are listed whether the last search saw them or not. */
static void wn_add_saved(void) {
  for (int i = 0; i < wifi_profile_count; i++) {
    if (wifi_profiles[i].ssid[0] && wn_find(wifi_profiles[i].ssid) < 0 &&
        wn_count < WIFI_BSS_MAX + WIFI_SAVED_MAX) {
      WifiNet *n = &wn[wn_count++];
      hm_str_copy(n->ssid, wifi_profiles[i].ssid);
      n->rssi = 0;
      n->secured = wifi_profiles[i].pass[0] != '\0';
      n->sec = n->secured ? WIFI_SEC_WPA2 : WIFI_SEC_OPEN;
    }
  }
  wn_list.count = 1 + wn_count;
}

/* Drops what was listed only because it was saved. */
static void wn_drop_unseen(void) {
  int j = 0;
  for (int i = 0; i < wn_count; i++)
    if (wn[i].rssi)
      wn[j++] = wn[i];
  wn_count = j;
  wn_list.count = 1 + wn_count;
}

/* One entry per name, strongest first; hidden networks are left out. */
static void wn_build(const WifiShared *w) {
  wn_count = 0;
  for (u32 i = 0; i < w->bss_count && i < WIFI_BSS_MAX; i++) {
    const WifiBss *b = &w->bss[i];
    u32 len = b->ssid_len < 32u ? b->ssid_len : 32u;
    char s[33];
    for (u32 k = 0; k < len; k++)
      s[k] = (char)b->ssid[k];
    s[len] = '\0';
    if (!s[0])
      continue;
    int j = wn_find(s);
    if (j < 0) {
      j = wn_count++;
      hm_str_copy(wn[j].ssid, s);
      wn[j].rssi = b->rssi;
      wn[j].secured = 0;
      wn[j].sec = b->sec;
    }
    if (b->rssi > wn[j].rssi)
      wn[j].rssi = b->rssi;
    if (b->caps & 0x10u)
      wn[j].secured = 1;
    if (b->sec == WIFI_SEC_WPA2 || b->sec == WIFI_SEC_OPEN)
      wn[j].sec = b->sec;
  }
  for (int i = 1; i < wn_count; i++)
    for (int j = i; j > 0 && wn[j].rssi > wn[j - 1].rssi; j--) {
      WifiNet t = wn[j];
      wn[j] = wn[j - 1];
      wn[j - 1] = t;
    }
  wn_add_saved();
}

/* The top screen's three lines, the first in `wifi_msg_color`. */
static char wifi_msg[3][80];
static Color wifi_msg_color;
static const char *wifi_top_hint;

static void wifi_say(Color c, const char *a, const char *a2, const char *b,
                     const char *d) {
  wifi_msg_color = c;
  snd_cpy(snd_cpy(wifi_msg[0], a), a2 ? a2 : "");
  snd_cpy(wifi_msg[1], b);
  snd_cpy(wifi_msg[2], d);
}

static void wifi_say_saved(void) {
  if (wifi_saved_ssid[0])
    wifi_say(COLOR_WHITE, L(STR_WF_SAVED_NET), wifi_saved_ssid,
             L(wifi_saved_pass[0] ? STR_WF_WITH_PASS : STR_WF_OPEN),
             L(STR_WF_PICK_SAVED));
  else
    wifi_say(COLOR_WHITE, L(STR_WF_NO_SAVED), 0, L(STR_WF_SEARCH_PICK), "");
}

static void wifi_top(void) {
  hm_top_static();
  ui_icon(VRAM_TOP_LA, (TOP_SCREEN_WIDTH - 96) / 2, 32, 96, TOP_SCREEN_HEIGHT,
          ASSET_ICON_WIFI_64, icon_wifi_bits, COLOR_WHITE);
  ui_text_mid(VRAM_TOP_LA, TOP_SCREEN_WIDTH / 2, 130, TOP_SCREEN_HEIGHT,
              L(STR_WIFI), COLOR_WHITE, COLOR_HM_BG_BOT, &ui_title);
  for (int i = 0; i < 3; i++)
    ui_text_mid_fit(VRAM_TOP_LA, TOP_SCREEN_WIDTH / 2, 164 + i * 19,
                    TOP_SCREEN_HEIGHT, wifi_msg[i], TOP_SCREEN_WIDTH - 24,
                    i ? COLOR_HM_TEXT2 : wifi_msg_color, COLOR_HM_BG_BOT,
                    &ui_font);
  ui_text_mid(VRAM_TOP_LA, TOP_SCREEN_WIDTH / 2, 224, TOP_SCREEN_HEIGHT,
              wifi_top_hint ? wifi_top_hint : L(STR_WF_HINT),
              COLOR_HM_TEXT2, COLOR_HM_BG_BOT, &ui_small);
  screen_present_top();
}

static void wifi_bars(int x, int y, int rssi) {
  static const Color off = {0x50, 0x50, 0x56};
  int lit = !rssi ? 0 : rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    int h = 6 + i * 4;
    draw_filled_rect(VRAM_BOT_A, x + i * 6, y + 18 - h, 4, h,
                     BOT_SCREEN_HEIGHT, i < lit ? COLOR_WHITE : off);
  }
}

static void wifi_lock(int x, int y) {
  draw_round_ring(VRAM_BOT_A, x + 1, y, 8, 10, 4, 2, BOT_SCREEN_HEIGHT,
                  COLOR_HM_TEXT2);
  draw_filled_round_rect(VRAM_BOT_A, x, y + 6, 10, 8, 2, BOT_SCREEN_HEIGHT,
                         COLOR_HM_TEXT2);
}

static const char *wifi_sec_tag(int sec);

/* Row 0 is the search button, then the networks. */
static void wifi_row(int y, int i) {
  int ty = y + (ROW_H - ui_th(&ui_font)) / 2;
  if (i == 0) {
    draw_filled_round_rect(VRAM_BOT_A, ROW_X, y, ROW_W, ROW_H, 8,
                           BOT_SCREEN_HEIGHT, g_accent);
    ui_icon(VRAM_BOT_A, ROW_X + 6, y, ROW_H, BOT_SCREEN_HEIGHT,
            ASSET_ICON_WIFI_32, icon_wifi_bits, COLOR_WHITE);
    ui_text(VRAM_BOT_A, ROW_X + 44, y + (ROW_H - ui_th(&ui_bold)) / 2,
            BOT_SCREEN_HEIGHT,
            L(wn_searched ? STR_WF_SEARCH_AGAIN : STR_WF_SEARCH), COLOR_WHITE,
            g_accent, &ui_bold);
    return;
  }
  const WifiNet *n = &wn[i - 1];
  int right = ROW_X + ROW_W - 12;
  draw_gradient_round_rect(VRAM_BOT_A, ROW_X, y, ROW_W, ROW_H, 8,
                           BOT_SCREEN_HEIGHT, COLOR_HM_SLOT_TOP,
                           COLOR_HM_SLOT_BOT);
  if (n->rssi) {
    wifi_bars(right - 22, y + 8, n->rssi);
    right -= 30;
  }
  if (n->secured) {
    wifi_lock(right - 10, y + 10);
    right -= 18;
  }
  const char *tag = n->secured ? wifi_sec_tag(n->sec) : 0;
  if (tag) {
    int tw = ui_tw(&ui_small, tag);
    ui_text(VRAM_BOT_A, right - tw, y + (ROW_H - ui_th(&ui_small)) / 2,
            BOT_SCREEN_HEIGHT, tag, COLOR_HM_TEXT2, COLOR_HM_SLOT, &ui_small);
    right -= tw + 8;
  } else if (wifi_saved_ssid[0] && wifi_streq(n->ssid, wifi_saved_ssid)) {
    const char *lbl = "Active";
    int tw = ui_tw(&ui_small, lbl);
    ui_text(VRAM_BOT_A, right - tw, y + (ROW_H - ui_th(&ui_small)) / 2,
            BOT_SCREEN_HEIGHT, lbl, g_accent, COLOR_HM_SLOT, &ui_small);
    right -= tw + 8;
  } else if (wifi_profile_find(n->ssid) >= 0) {
    int tw = ui_tw(&ui_small, L(STR_WF_SAVED_TAG));
    ui_text(VRAM_BOT_A, right - tw, y + (ROW_H - ui_th(&ui_small)) / 2,
            BOT_SCREEN_HEIGHT, L(STR_WF_SAVED_TAG), COLOR_HM_TEXT2,
            COLOR_HM_SLOT, &ui_small);
    right -= tw + 8;
  }
  ui_text_fit(VRAM_BOT_A, ROW_X + 12, ty, BOT_SCREEN_HEIGHT, n->ssid,
              right - ROW_X - 12, COLOR_WHITE, COLOR_HM_SLOT, &ui_font);
}

/* Security AuroraOS cannot join, as a short tag; 0 when it can. */
static const char *wifi_sec_tag(int sec) {
  switch (sec) {
    case WIFI_SEC_WEP: return "WEP";
    case WIFI_SEC_WPA1: return "WPA";
    case WIFI_SEC_WPA3: return "WPA3";
    case WIFI_SEC_EAP: return "802.1X";
    case WIFI_SEC_TKIP: return "TKIP";
    default: return 0;
  }
}

static void wifi_paint(void) {
  int scroll = anim_px(&wn_list.scroll);
  ui_wallpaper(VRAM_BOT_A, BOT_SCREEN_WIDTH, BOT_SCREEN_HEIGHT,
               BOT_SCREEN_HEIGHT);
  for (int i = 0; i < wn_list.count; i++) {
    int y = ROW_Y0 + i * ROW_STEP - scroll;
    if (y + ROW_H > 0 && y < BOT_SCREEN_HEIGHT)
      wifi_row(y, i);
  }
  if (wn_count == 0)
    ui_text_mid(VRAM_BOT_A, BOT_SCREEN_WIDTH / 2, ROW_Y0 + ROW_STEP + 10,
                BOT_SCREEN_HEIGHT,
                L(wn_searched ? STR_WF_NONE_FOUND : STR_WF_NONE_YET),
                COLOR_HM_TEXT2, COLOR_HM_BG_TOP, &ui_font);
  draw_round_ring(VRAM_BOT_A, ROW_X - 3,
                  ROW_Y0 + anim_px(&wn_list.ring) - scroll - 3, ROW_W + 6,
                  ROW_H + 6, 11, 4, BOT_SCREEN_HEIGHT, g_accent);
  screen_present_bottom();
}

/* What a command is doing, drawn while it runs: the core is busy, so with the
 * CPU only, into the framebuffer on screen. */
static char wifi_job_title[64];
static const char *wifi_job_hint;
static int wifi_job_drawn;

static const char *wifi_progress(const WifiShared *w, u32 ms) {
  if (ms < 1000u || w->boot_step < WIFI_BOOT_DONE)
    return L(STR_WF_P_CHIP);
  if (w->htc_stage < WIFI_HTC_WMI)
    return L(STR_WF_P_FW);
  switch (w->conn_stage) {
    case WIFI_CONN_NONE:
      return L(STR_WF_P_LOOK);
    case WIFI_CONN_ASSOC:
      return L(STR_WF_P_JOIN);
    case WIFI_CONN_KEYS:
      return L(STR_WF_P_PASS);
    case WIFI_CONN_LINKED:
    case WIFI_CONN_DHCP:
      return L(STR_WF_P_ADDR);
    case WIFI_CONN_IP:
    case WIFI_CONN_ARP:
      return L(STR_WF_P_ROUTER);
    case WIFI_CONN_PING:
      return L(STR_WF_P_PING);
    default:
      return L(STR_WF_P_FINISH);
  }
}

static void wifi_progress_draw(const WifiShared *w, u32 ms) {
  static const s8 dx[8] = {0, 14, 20, 14, 0, -14, -20, -14};
  static const s8 dy[8] = {-20, -14, 0, 14, 20, 14, 0, -14};
  static const Color dim = {0x44, 0x44, 0x48};
  volatile u8 *fb = VRAM_BOT_A;
  const int sh = BOT_SCREEN_HEIGHT, cx = BOT_SCREEN_WIDTH / 2, cy = 136;
  if (!wifi_job_drawn) {
    wifi_job_drawn = 1;
    ui_wallpaper_rect(fb, 0, 0, BOT_SCREEN_WIDTH, sh, sh);
    ui_text_mid_fit(fb, cx, 34, sh, wifi_job_title, BOT_SCREEN_WIDTH - 24,
                    COLOR_WHITE, COLOR_HM_BG_TOP, &ui_bold);
    ui_text_mid(fb, cx, 214, sh, wifi_job_hint, COLOR_HM_TEXT2,
                COLOR_HM_BG_BOT, &ui_small);
  }
  ui_wallpaper_rect(fb, 0, 62, BOT_SCREEN_WIDTH, 24, sh);
  ui_text_mid_fit(fb, cx, 64, sh, wifi_progress(w, ms), BOT_SCREEN_WIDTH - 24,
                  COLOR_HM_TEXT2, COLOR_HM_BG_TOP, &ui_font);
  int lit = (int)(ms / 100u) % 8;
  ui_wallpaper_rect(fb, cx - 26, cy - 26, 52, 52, sh);
  for (int i = 0; i < 8; i++) {
    int age = (lit - i + 8) % 8;
    Color c = age == 0 ? g_accent : age < 3 ? COLOR_HM_TEXT2 : dim;
    draw_filled_round_rect(fb, cx + dx[i] - 3, cy + dy[i] - 3, 7, 7, 3, sh, c);
  }
  char t[16], *p = t;
  snd_u32(p, ms / 1000u);
  while (*p)
    p++;
  snd_cpy(p, " s");
  ui_wallpaper_rect(fb, 0, 176, BOT_SCREEN_WIDTH, 22, sh);
  ui_text_mid(fb, cx, 178, sh, t, COLOR_HM_TEXT2, COLOR_HM_BG_BOT, &ui_font);
  screen_present_bottom();
}

/* After waiting was stopped: the core is still on the command, so the screen
 * stays drawn directly until it is done. B leaves anyway. */
static int wifi_job_wait(WifiShared *w, u32 *waited) {
  u32 t0 = timer_ticks(), shown = 0xFFFFFFFFu, base = *waited;
  hm_str_copy(wifi_job_title, L(STR_WF_STILL));
  wifi_job_hint = L(STR_WF_LEAVE);
  wifi_job_drawn = 0;
  for (;;) {
    wifi_get(w);
    if (wifi_direct_off())
      return 1;
    u32 ms = timer_us_since(t0) / 1000u;
    *waited = base + ms;
    if (ms / 100u != shown) {
      shown = ms / 100u;
      wifi_progress_draw(w, base + ms);
    }
    if (get_keys_down() & BUTTON_B)
      return 0;
    ui_idle();
  }
}

/* A boot that scans and, given `ssid`, joins it. 1 once the core is done, 0
 * if B left first (the screen then still drawn directly), -1 without the
 * firmware on the card. */
static int wifi_job(WifiShared *w, const char *ssid, const char *pass) {
  int stop = 0;
  u32 waited = 0;
  if (!wifi_load_firmware(WIFI_FW_TYPE4))
    return -1;
  snd_cpy(snd_cpy(wifi_job_title,
                  L(ssid ? STR_WF_CONNECTING : STR_WF_SEARCHING)),
          ssid ? ssid : "");
  wifi_job_hint = L(STR_WF_WAIT);
  wifi_job_drawn = 0;
  if (ssid)
    wifi_request(ssid, pass);
  wifi_run_draw = wifi_progress_draw;
  int done = wifi_run(w, 1, ssid ? WIFI_OPT_CONNECT | WIFI_OPT_STAY : 0u,
                      180000u, &stop, &waited, "");
  wifi_run_draw = 0;
  if (!done)
    done = wifi_job_wait(w, &waited);
  if (ssid)
    wifi_request_clear();
  if (!done)
    return 0;
  wifi_get(w);
  return 1;
}

static const char *wifi_reason(u32 r) {
  switch (r) {
    case 1: return L(STR_WF_R1);
    case 2: return L(STR_WF_R2);
    case 4: return L(STR_WF_R4);
    case 5: return L(STR_WF_R5);
    case 6: return L(STR_WF_R6);
    case 7: return L(STR_WF_R7);
    default: return "";
  }
}

/* Whether the chip came up and scanned; says so on the top screen if not. */
static int wifi_chip_ok(const WifiShared *w) {
  if (w->fw_assert)
    wifi_say(COLOR_RED, L(STR_WF_FW_STOPPED), 0, L(STR_WF_TRY), "");
  else if (w->wmi_event != 0x1001u)
    wifi_say(COLOR_RED, L(STR_WF_NO_START), 0, L(STR_WF_TRY),
             L(STR_WF_TEST_HINT));
  else
    return 1;
  return 0;
}

/* What a network's security is, when AuroraOS cannot join it. */
static const char *wifi_sec_text(u32 sec) {
  switch (sec) {
    case WIFI_SEC_WEP: return L(STR_WF_SEC_WEP);
    case WIFI_SEC_WPA1: return L(STR_WF_SEC_WPA1);
    case WIFI_SEC_WPA3: return L(STR_WF_SEC_WPA3);
    case WIFI_SEC_EAP: return L(STR_WF_SEC_EAP);
    case WIFI_SEC_TKIP: return L(STR_WF_SEC_TKIP);
    default: return L(STR_WF_SEC_OTHER);
  }
}

static void wifi_say_result(const WifiShared *w, const char *ssid) {
  char a[64], b[64], *p;
  a[0] = b[0] = '\0';
  if (!wifi_chip_ok(w))
    return;
  switch (w->conn_stage) {
    case WIFI_CONN_DONE:
    case WIFI_CONN_NOPING:
      p = wifi_ip(snd_cpy(a, L(STR_WF_ADDRESS)), w->ip);
      p = wifi_ip(snd_cpy(p, L(STR_WF_ROUTER)), w->gw);
      if (w->ping_ok) {
        p = snd_cpy(b, L(STR_WF_PING));
        snd_u32(p, w->ping_ok);
        p = snd_cpy(p + wifi_len(p), L(STR_WF_OF));
        snd_u32(p, w->ping_sent);
        p = snd_cpy(p + wifi_len(p), L(STR_WF_ANSWERED));
        snd_u32(p, (w->ping_best_us + 500u) / 1000u);
        snd_cpy(p + wifi_len(p), " ms");
      } else {
        snd_cpy(b, L(STR_WF_NO_PINGS));
      }
      wifi_say(COLOR_AURORA, L(STR_WF_CONNECTED), ssid, a, b);
      break;
    case WIFI_CONN_NODHCP:
      /* Reason 3 is the core's own disconnect at the end. */
      wifi_say(COLOR_ORANGE, L(STR_WF_NO_ADDR), ssid,
               L((w->conn_reason & 0xFFu) && (w->conn_reason & 0xFFu) != 3u
                     ? STR_WF_DROPPED
                     : STR_WF_NO_DHCP),
               L(STR_WF_TRY));
      break;
    case WIFI_CONN_FAILED:
      p = snd_cpy(a, L(STR_WF_REASON));
      snd_u32(p, w->conn_reason & 0xFFu);
      p = snd_cpy(p + wifi_len(p), " ");
      snd_cpy(p, wifi_reason(w->conn_reason & 0xFFu));
      wifi_say(COLOR_RED, L(STR_WF_NOT_JOINED), ssid, a, L(STR_WF_TRY));
      break;
    case WIFI_CONN_NOTFOUND:
      wifi_say(COLOR_RED, L(STR_WF_NOT_FOUND), ssid, L(STR_WF_24GHZ),
               L(STR_WF_CHANNELS));
      break;
    case WIFI_CONN_BADPASS:
      wifi_say(COLOR_RED, L(STR_WF_BADPASS), ssid, L(STR_WF_REFUSED),
               L(STR_WF_PICK_CHANGE));
      break;
    case WIFI_CONN_SECURED:
      if ((w->conn_stage == WIFI_CONN_SECURED) &&
          (w->sec == WIFI_SEC_WPA2 || w->sec == WIFI_SEC_OPEN))
        wifi_say(COLOR_ORANGE, L(STR_WF_NEEDS_PASS), ssid, L(STR_WF_PICK_TYPE),
                 "");
      else
        wifi_say(COLOR_ORANGE, L(STR_WF_CANNOT), ssid, wifi_sec_text(w->sec),
                 L(STR_WF_JOINS));
      break;
    case WIFI_CONN_KEYS:
      wifi_say(COLOR_ORANGE, L(STR_WF_KEYS), ssid, L(STR_WF_TRY), "");
      break;
    default:
      wifi_say(COLOR_ORANGE, L(STR_WF_EARLY), ssid, L(STR_WF_TRY), "");
      break;
  }
}

static int wifi_do_search(WifiShared *w) {
  wifi_say(COLOR_WHITE, L(STR_WF_SEARCHING_NETS), 0, L(STR_WF_20S), "");
  wifi_top_hint = "";
  wifi_top();
  wifi_top_hint = 0;
  int r = wifi_job(w, 0, 0);
  if (r < 0) {
    wifi_say(COLOR_RED, L(STR_WF_NO_FW), 0, L(STR_WF_REOPEN), "");
    return 1;
  }
  if (!r)
    return 0;
  if (!wifi_chip_ok(w))
    return 1;
  wn_searched = 1;
  wn_build(w);
  char a[32], *p = a;
  int n = 0;
  for (int i = 0; i < wn_count; i++)
    n += wn[i].rssi != 0;
  snd_u32(p, (u32)n);
  snd_cpy(p + wifi_len(p), L(n == 1 ? STR_WF_FOUND1 : STR_WF_FOUNDN));
  wifi_say(n ? COLOR_AURORA : COLOR_ORANGE, n ? a : L(STR_WF_NONE_FOUND), 0,
           L(n ? STR_WF_PICK_YOURS : STR_WF_HIDDEN), "");
  return 1;
}

static int wifi_connect(WifiShared *w, const char *ssid, const char *pass,
                        int saved);

/* A secured network: its password on the keyboard, kept with it, then the
 * join. 0 when B left a command still running. */
static int wifi_password(WifiShared *w, const char *ssid) {
  static char pass[WIFI_PASS_MAX];
  int r = 1;
  pass[0] = '\0';
  int pidx = wifi_profile_find(ssid);
  if (pidx >= 0)
    hm_str_copy(pass, wifi_profiles[pidx].pass);
  wifi_say(COLOR_WHITE, L(STR_WF_PASS_FOR), ssid, L(STR_WF_CAPS), "");
  wifi_top_hint = L(STR_WF_KB_HINT);
  anim_transition(ANIM_PUSH, ANIM_BOTH);
  wifi_top();
  int ok = keyboard_edit(pass, WIFI_PASS_MAX, KB_PASSWORD,
                         L(STR_WF_PASSWORD), g_accent);
  anim_transition(ANIM_POP, ANIM_BOTH);
  wifi_top_hint = 0;
  while (get_keys() & (BUTTON_B | BUTTON_A | BUTTON_START | BUTTON_SELECT))
    ui_idle();
  get_keys_down();
  int n = (int)wifi_len(pass);
  if (!ok)
    wifi_say_saved();
  else if (n < 8 || n > 64)
    wifi_say(COLOR_ORANGE, L(STR_WF_PASS_LEN), 0, L(STR_WF_PASS_HEX), "");
  else
    r = wifi_connect(w, ssid, pass, wifi_saved_store(ssid, pass));
  wifi_wipe(pass, sizeof(pass));
  wn_add_saved();
  return r;
}

/* 0 when B left a command still running. force_edit=1 opens the keyboard even
 * for a saved secured network (X button) so its password can be updated. */
static int wifi_do_pick(WifiShared *w, int i, int force_edit) {
  static char ssid[33];
  hm_str_copy(ssid, wn[i].ssid);
  if (wn[i].secured && wifi_sec_tag(wn[i].sec)) {
    wifi_say(COLOR_ORANGE, L(STR_WF_CANNOT), ssid,
             wifi_sec_text((u32)wn[i].sec), L(STR_WF_JOINS));
    return 1;
  }
  int pidx = wifi_profile_find(ssid);
  if (!force_edit && pidx >= 0) {
    /* Already saved: switch active network and connect immediately. */
    static char pass[WIFI_PASS_MAX];
    hm_str_copy(pass, wifi_profiles[pidx].pass);
    int r = wifi_connect(w, ssid, pass, wifi_saved_store(ssid, pass));
    wifi_wipe(pass, sizeof(pass));
    wn_add_saved();
    return r;
  }
  if (wn[i].secured)
    return wifi_password(w, ssid);
  return wifi_connect(w, ssid, "", wifi_saved_store(ssid, ""));
}

static int wifi_connect(WifiShared *w, const char *ssid, const char *pass,
                        int saved) {
  wifi_say(COLOR_WHITE, L(STR_WF_CONNECTING), ssid, L(STR_WF_30S),
           saved ? "" : L(STR_WF_NOT_SAVED));
  wifi_top_hint = "";
  wifi_top();
  wifi_top_hint = 0;
  int r = wifi_job(w, ssid, pass);
  if (r < 0) {
    wifi_say(COLOR_RED, L(STR_WF_NO_FW), 0, L(STR_WF_REOPEN), "");
    return 1;
  }
  if (!r)
    return 0;
  if (w->bss_count) {
    wn_searched = 1;
    wn_build(w);
  }
  wifi_say_result(w, ssid);
  return 1;
}

int wifi_net_join(char *ssid, int ssid_size, char *why, int why_size,
                  void (*tick)(u32 ms)) {
  static WifiShared w;
  wifi_saved_load();
  wifi_kv(wifi_saved_ssid, "", ssid, ssid_size);
  if (!wifi_saved_ssid[0]) {
    wifi_kv("no network saved: pick one in Settings > Wi-Fi", "", why,
            why_size);
    return 0;
  }
  if (!wifi_direct_off()) {
    wifi_kv("the Wi-Fi chip is still busy", "", why, why_size);
    return 0;
  }
  if (!wifi_load_firmware(WIFI_FW_TYPE4)) {
    wifi_kv("no Wi-Fi firmware in /Aurora/wifi (Settings > Wi-Fi copies it)",
            "", why, why_size);
    return 0;
  }
  wifi_request(wifi_saved_ssid, wifi_saved_pass);
  wifi_direct_on();
  wifi_boot(WIFI_OPT_CONNECT | WIFI_OPT_STAY);
  int done = wifi_wait(tick, 180000u);
  wifi_direct_off();
  wifi_request_clear();
  if (!done) {
    wifi_kv("the Wi-Fi chip did not finish in time", "", why, why_size);
    return 0;
  }
  wifi_get(&w);
  if (w.session)
    return 1;
  wifi_join_why(&w, wifi_saved_ssid, why, (u32)why_size);
  return 0;
}

static void wifi_screen(void) {
  static WifiShared w;
  int sel = 0;
  u32 frame_at = 0;
  wifi_saved_load();
  if (!wn_searched)
    wn_count = 0;
  wn_drop_unseen();
  wn_add_saved();
  wifi_say_saved();
  if (!fwdump_present()) {
    wifi_say(COLOR_ORANGE, L(STR_WF_NO_FW), 0, L(STR_WF_CAN_COPY), "");
    wifi_top();
    anim_list_jump(&wn_list, sel);
    wifi_paint();
    if (fv_confirm(L(STR_WF_FW_REQUIRED), L(STR_WF_COPY_Q), L(STR_YES),
                   L(STR_NOT_NOW)) &&
        fwdump_run())
      wifi_say(COLOR_WHITE, L(STR_WF_COPIED), 0, L(STR_WF_SEARCH_PICK), "");
  }
  wifi_top();
  anim_list_jump(&wn_list, sel);
  wifi_paint();
  for (;;) {
    u32 k = get_keys_down();
    int prev = sel, activate = 0, tx, ty;
    if ((k & BUTTON_DUP) && sel > 0)
      sel--;
    if ((k & BUTTON_DDOWN) && sel < wn_list.count - 1)
      sel++;
    if (touch_tap(&tx, &ty)) {
      int top = anim_list_top(&wn_list, sel);
      for (int r = 0; r < SET_VISIBLE && top + r < wn_list.count; r++) {
        int y = ROW_Y0 + r * ROW_STEP;
        if (touch_in(tx, ty, ROW_X - 3, y - 3, ROW_W + 6, ROW_H + 6)) {
          sel = top + r;
          activate = 1;
          break;
        }
      }
    }
    if (sel != prev) {
      if (!activate)
        ui_sound_move();
      anim_list_to(&wn_list, sel);
      if (!anim_list_moving(&wn_list))
        wifi_paint();
    }
    int redraw = 0;
    if ((k & BUTTON_A) || activate) {
      ui_sound_select();
      if (!(sel == 0 ? wifi_do_search(&w) : wifi_do_pick(&w, sel - 1, 0))) {
        wifi_direct_off(); /* stays direct while the core is busy */
        return;
      }
      redraw = 1;
    }
    if ((k & BUTTON_X) && sel > 0 && wn[sel - 1].secured) {
      ui_sound_select();
      if (!wifi_do_pick(&w, sel - 1, 1)) {
        wifi_direct_off();
        return;
      }
      redraw = 1;
    }
    if ((k & BUTTON_Y) && sel > 0 && wifi_profile_find(wn[sel - 1].ssid) >= 0) {
      static char was[33];
      ui_sound_select();
      hm_str_copy(was, wn[sel - 1].ssid);
      if (wifi_saved_forget_one(was)) {
        wn_drop_unseen();
        wn_add_saved();
        wifi_say(COLOR_WHITE, L(STR_WF_FORGOT), was, "", "");
      } else {
        wifi_say(COLOR_RED, L(STR_WF_SD_FAIL), 0, "", "");
      }
      redraw = 1;
    }
    if (redraw) {
      if (sel > wn_list.count - 1)
        sel = wn_list.count - 1;
      wifi_top();
      anim_list_jump(&wn_list, sel);
      wifi_paint();
    }
    if (k & BUTTON_B) {
      ui_sound_back();
      return;
    }
    int ms = anim_frame(&frame_at);
    if (ms && anim_list_step(&wn_list, ms))
      wifi_paint();
    ui_idle();
  }
}

static const char *wifi_saved_name(void) {
  wifi_saved_load();
  return wifi_saved_ssid;
}

static const SetupWifi setup_wifi = {wifi_screen, wifi_saved_name};
