/* EA2OY fork - Beta 2 "after" states for sim/b2_main_demo.c (included, not compiled alone). */
static uint32_t t_ms = 1000;

static void set_enc(MainScreenState* ms, int i, const char* l, const char* v)
{
    snprintf(ms->enc_labels[i], sizeof ms->enc_labels[i], "%s", l);
    snprintf(ms->enc_values[i], sizeof ms->enc_values[i], "%s", v);
}

static void after_base(MainScreenState* ms)
{
    base_state(ms);
    set_enc(ms, 0, "AF", "12"); set_enc(ms, 1, "RF", "30"); set_enc(ms, 2, "RIT", "0");
    ms->enc_active = 0;
    snprintf(ms->enc_sec[0], sizeof ms->enc_sec[0], "CMP08");
    snprintf(ms->enc_sec[2], sizeof ms->enc_sec[2], "MIC25");
    snprintf(ms->power_str, sizeof ms->power_str, "5W");
    snprintf(ms->band_name, sizeof ms->band_name, "20m");
    ms->tuning_step_hz = 1000u;
    snprintf(ms->temp_str, sizeof ms->temp_str, "34.5C");
    ms->tcxo_on = 1;
}

static void pump(void) { Screen_Update(); }

int main(int argc, char** argv)
{
    if (argc > 1) { snprintf(outdir, sizeof outdir, "%s", argv[1]); }
    prefix = "b2_after_";
    Gfx_SetTheme(GFX_THEME_DARK);
    mock_signals();
    Osd_Reset();
    MainScreenState* ms = MainScreen_State();
    after_base(ms);
    draw();
    save("rx");

    /* AF turned: encoder bar value + popup (label, big value, bar) */
    Sim_ResetStats();
    set_enc(ms, 0, "AF", "25");
    Osd_Show("AF GAIN", "25", 83, t_ms);
    pump();
    printf("popup first draw: %lu px\n", Sim_PixelsWritten());
    save("popup_af");
    Sim_ResetStats();
    set_enc(ms, 0, "AF", "26");
    Osd_Show("AF GAIN", "26", 87, t_ms + 100);
    pump();
    printf("popup value/bar refresh (+ enc cell): %lu px\n", Sim_PixelsWritten());
    /* spectrum frame while the popup is up: must not repaint under the popup */
    Sim_ResetStats();
    ms->spectrum_seq++;
    pump();
    printf("spectrum frame with popup up: %lu px\n", Sim_PixelsWritten());
    save("popup_af_spectrum_frame");
    /* expiry: covered scope area repainted */
    Osd_Tick(t_ms + 5000);
    ms->spectrum_seq++;
    pump();
    save("popup_expired");

    /* encoder 2 selected: NR level, active highlight on cell 2 */
    after_base(ms);
    set_enc(ms, 1, "NR", "35"); ms->enc_active = 1;
    Osd_Show("NOISE RED.", "35", 17, t_ms + 6000);
    draw();
    save("enc_nr_active");

    /* tuning step underline (10 kHz step, 7 MHz) + DYN, frequency lock */
    after_base(ms);
    ms->freq_hz = 7074500u; ms->spec_center_hz = 7074500u;
    ms->tuning_step_hz = 10000u; ms->dyn_tune = 1;
    Osd_Show("TUNING STEP", "10 kHz", -1, t_ms + 7000);
    draw();
    save("step_10k");
    ms->tuning_step_hz = 10u; ms->step_temp = 1;
    pump();
    save("step_10hz_temp");
    ms->freq_lock = 1; ms->tuning_step_hz = 100u; ms->step_temp = 0;
    Osd_Tick(t_ms + 20000);
    pump();
    save("lock_100hz");

    /* TX with MIC source, power pill, lower meter = AUDIO */
    after_base(ms);
    ms->tx_active = true; ms->po_mw = 4800; ms->swr_x100 = 130; ms->alc_pct = 40; ms->audio_pct = 62;
    snprintf(ms->tx_src, sizeof ms->tx_src, "MIC");
    ms->meter_mode = MAINSCR_METER_AUDIO;
    set_enc(ms, 2, "MIC", "25");
    draw();
    save("tx_mic_audio_meter");
    ms->meter_mode = MAINSCR_METER_ALC; pump();
    save("tx_alc_meter");

    /* split + power reduced (orange) + CAT memory label */
    after_base(ms);
    ms->split = true; ms->power_state = 3; snprintf(ms->power_str, sizeof ms->power_str, "FULL");
    snprintf(ms->mem_label, sizeof ms->mem_label, "CAT");
    draw();
    save("split_cat_fullpower");

    /* split + TX MIC + LOCK + CAT: the TX (B) frequency must stay visible */
    after_base(ms);
    ms->split = true; ms->tx_active = true; ms->freq_lock = 1; ms->power_state = 3;
    snprintf(ms->power_str, sizeof ms->power_str, "FULL");
    snprintf(ms->mem_label, sizeof ms->mem_label, "CAT");
    snprintf(ms->tx_src, sizeof ms->tx_src, "MIC");
    draw();
    save("split_tx_lock_cat");

    /* decoder strip (RTTY) */
    after_base(ms);
    ms->decoder_active = 1;
    snprintf(ms->decoder_text, sizeof ms->decoder_text, "CQ CQ DE EA2OY EA2OY PSE K");
    draw();
    save("decoder_strip");
    snprintf(ms->decoder_text, sizeof ms->decoder_text, "CQ CQ DE EA2OY EA2OY PSE K RYRY 599");
    Sim_ResetStats(); pump();
    printf("decoder text update: %lu px\n", Sim_PixelsWritten());

    /* message toast */
    after_base(ms);
    draw();
    Osd_ShowMsg("PA TX Power Factor is 0.\nAdjust TX power for band!", t_ms + 30000);
    pump();
    save("toast_message");
    Osd_Tick(t_ms + 40000); pump();

    /* band selector */
    {
        BandSelItem it[17];
        static const uint8_t ord[17] = { 14, 15, 16, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
        static const char* const nm[18] = { "80m","60m","40m","30m","20m","17m","15m","12m","10m","6m","4m","2m","70cm","23cm","2200m","630m","160m","GEN" };
        for (int i = 0; i < 17; i++) {
            snprintf(it[i].name, sizeof it[i].name, "%s", nm[ord[i]]);
            it[i].id = ord[i];
            it[i].enabled = (ord[i] <= 8 || ord[i] == 16) ? 1 : 0;
        }
        MainScreen_OpenBandSel(it, 17, 4);
        pump();
        save("band_selector");
    }
    Gfx_SetTheme(GFX_THEME_NIGHT_RED);
    MainScreen_Invalidate(); pump();
    save("band_selector_night");
    return 0;
}
