#!/usr/bin/env python3
"""Developer helper: edits a muse-gadget-sdk clone that already has patches 0001-0007 applied
to add a "Zundamon voice" switch to Settings > Sound (Google TTS <-> TTS Quest's VOICEVOX),
then `git diff -- components/muse/muse_settings_ui.c` is saved as patches/0008-voice-setting.patch.
Run: python3 make-voice-setting-patch.py <sdk>/esp32

The switch is stackchan_tts_set_engine_quest(): the same setting as the serial command
">tts_engine=quest|google". It applies to the next spoken reply."""
import sys, pathlib

p = pathlib.Path(sys.argv[1]) / "components/muse/muse_settings_ui.c"
s = p.read_text()

def sub1(s, old, new):
    assert s.count(old) == 1, old
    return s.replace(old, new)

s = sub1(s, '#include "muse_restart.h"\n', '#include "muse_restart.h"\n#include "stackchan_tts.h"\n')
s = sub1(s, "static void build_sound_page(lv_obj_t *tile)\n{",
"""static lv_obj_t *s_zunda_sw;   /* Settings > Sound > Zundamon voice: TTS Quest (on) or Google (off) */

static void on_zunda_sw(lv_event_t *e)
{
    stackchan_tts_set_engine_quest(lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}

static void build_sound_page(lv_obj_t *tile)
{""")
s = sub1(s, "    s_gain_sl = slider(list, \"Mic gain\",",
"""    s_zunda_sw = switch_row(list, "Zundamon voice", stackchan_tts_engine_is_quest(), on_zunda_sw);
    note(list, "On: Zundamon (VOICEVOX, via TTS Quest). Off: Google voice. Applies to the next reply.");
    s_gain_sl = slider(list, "Mic gain",""")
s = sub1(s, "    bool on = muse_settings_speaker_on();   /* also toggled from the face, the phone and the console */\n",
"""    if (s_zunda_sw && !lv_obj_has_state(s_zunda_sw, LV_STATE_PRESSED)) {   /* also set by ">tts_engine=" */
        bool q = stackchan_tts_engine_is_quest();
        if (q != lv_obj_has_state(s_zunda_sw, LV_STATE_CHECKED)) lv_obj_set_state(s_zunda_sw, LV_STATE_CHECKED, q);
    }
    bool on = muse_settings_speaker_on();   /* also toggled from the face, the phone and the console */
""")
p.write_text(s)
