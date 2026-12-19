#!/usr/bin/env python3
"""Developer helper: edits a clean muse-gadget-sdk clone to add Google TTS, then
prints `git diff` of the touched files (save it as patches/0002-google-tts.patch).
Run in the SDK root: python3 make-tts-patch.py <sdk>/esp32

The speech itself is the SDK's own text-to-speech hook (muse_tts.h, upstream #828): the chat
session asks a provider to speak each voice reply and plays the MP3 it returns. This patch
only registers stackchan_tts as that provider (muse_app.c), starts its connection to Google
while the user is still talking (prewarm), and adds the serial key command."""
import sys, re, subprocess, pathlib

root = pathlib.Path(sys.argv[1])

def edit(rel, fn):
    p = root / rel
    s = p.read_text()
    n = fn(s)
    assert n != s, rel
    p.write_text(n)

def sub1(s, old, new):
    assert s.count(old) == 1, old
    return s.replace(old, new)

# muse component -> stackchan_tts
edit("components/muse/CMakeLists.txt",
     lambda s: sub1(s, "list(APPEND muse_priv_requires camera)",
                    "list(APPEND muse_priv_requires camera stackchan_tts)"))
# main -> stackchan_tts (serial key command)
edit("main/CMakeLists.txt",
     lambda s: sub1(s, "set(GADGET_REQUIRES\n",
                    "set(GADGET_REQUIRES\n    stackchan_tts\n"))
edit("main/sdk_token_console.c", lambda s: sub1(
    sub1(s, '#include "identity.h"\n', '#include "identity.h"\n#include "stackchan_tts.h"\n'),
    "bool sdk_token_console_command(const char *line) {\n",
    "bool sdk_token_console_command(const char *line) {\n    if (stackchan_tts_console_command(line)) return true;\n"))

# muse_app.c: register stackchan_tts as the session's speech provider, before the session starts
def app(s):
    s = sub1(s, '#include "muse_chat.h"\n',
             '#include "muse_chat.h"\n#include "muse_tts.h"\n#include "stackchan_tts.h"\n')
    s = sub1(s, 'static const char *TAG = "muse";\n',
'''static const char *TAG = "muse";

/* Stack-chan: replies are spoken through Google Cloud TTS (stackchan_tts), as the SDK's
 * muse_tts.h provider. */
static muse_tts_state_t stackchan_tts_state(void)
{
    return (muse_tts_state_t)stackchan_tts_provider_state();
}
static const muse_tts_provider_t s_stackchan_tts = {
    .start = stackchan_tts_provider_start,
    .read = stackchan_tts_provider_read,
    .state = stackchan_tts_state,
    .cancel = stackchan_tts_provider_cancel,
};
''')
    s = sub1(s, "    muse_f2_boot();   /* the F2 flash check, when armed (muse_f2.h) */\n    muse_chat_start();\n",
             "    muse_f2_boot();   /* the F2 flash check, when armed (muse_f2.h) */\n"
             "    muse_tts_set_provider(&s_stackchan_tts);\n"
             "    muse_chat_start();\n")
    return s
edit("components/muse/muse_app.c", app)

def chat(s):
    s = sub1(s, '#include "muse_settings.h"\n', '#include "muse_settings.h"\n#include "stackchan_tts.h"\n')
    s = sub1(s, "static void turn_begin(uint32_t gen)\n{\n    if (!turn_start(gen, false)) {\n        return;\n    }\n",
             "static void turn_begin(uint32_t gen)\n{\n    if (!turn_start(gen, false)) {\n        return;\n    }\n    stackchan_tts_prewarm();   /* TLS to Google while the user is still talking */\n")
    return s
edit("components/muse/muse_chat_session.cpp", chat)

print(subprocess.run(["git", "diff", "--", "components/muse/CMakeLists.txt", "main/CMakeLists.txt",
                      "main/sdk_token_console.c", "components/muse/muse_app.c",
                      "components/muse/muse_chat_session.cpp"],
                     cwd=root, capture_output=True, text=True).stdout)
