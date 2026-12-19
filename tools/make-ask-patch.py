#!/usr/bin/env python3
"""Developer helper: edits a muse-gadget-sdk clone that already has patches 0001-0006
applied (and committed, or the diff includes them) to add the "ask" turn (#12), then
prints `git diff` of the touched files (save it as patches/0007-stackchan-ask.patch).
Run: python3 make-ask-patch.py <sdk>/esp32

An ask is a text that stackchan_ask_post() queued (a double tap queues one, see
stackchan_tap_talk). The Muse voice task, which already starts a turn for a say
(muse_chat_say_begin), starts this one the same way, but the turn posts the text to
the chat and plays the reply like any other: spoken through Google TTS, shown, with the
speaking animation. muse_chat_text_turn() (the serial console's typed turn) reports to
the console and doesn't speak; an ask is a typed turn that does.
If Muse hasn't started answering within ASK_TIMEOUT_US, the turn says one of Stack-chan's
own lines (stackchan_fallback_phrase) instead; if the message can't be sent at all, that
line is queued as a say.
What is spoken of an ask's reply is the contents of its 「」 only (stackchan_quoted_speech);
a reply without 「」 is spoken whole. The captions show the whole reply."""
import sys, pathlib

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

def sub_any(s, pairs):
    """The first (old, new) whose old is in s, exactly once: anchors that differ between SDK versions."""
    for old, new in pairs:
        if s.count(old) == 1:
            return s.replace(old, new)
    raise AssertionError("none of: " + " | ".join(o for o, _ in pairs))

def chat(s):
    # the command
    s = sub1(s, "CMD_OPTION, CMD_SAY,\n", "CMD_OPTION, CMD_SAY, CMD_ASK,\n")
    s = sub1(s, "    char *text;              /* CMD_TEXT, CMD_SAY: malloc'd",
             "    char *text;              /* CMD_TEXT, CMD_SAY, CMD_ASK: malloc'd")
    # the turn's flag
    s = sub1(s, "    bool local;              /* stackchan.say: nothing from the chat belongs to it */\n",
             "    bool local;              /* stackchan.say: nothing from the chat belongs to it */\n"
             "    bool ask;                /* a double tap's ask: no reply in ASK_TIMEOUT_US -> a line of its own */\n"
             "    bool ask_spoke;          /* ... and one reply message was spoken: no other speaks for it */\n")
    s = sub1(s, "#define TEXT_REPLY_TIMEOUT_US (5 * 60 * 1000000LL)",
             "#define ASK_TIMEOUT_US (10 * 1000000LL)    /* Stack-chan's ask: chat posted -> first assistant message */\n"
             "#define ASK_HOLD_US (2 * 1000000LL)        /* ... a reply without 「」 waits this long for one that has */\n"
             "#define TEXT_REPLY_TIMEOUT_US (5 * 60 * 1000000LL)")
    # ask_begin and ask_fallback: after say_begin, before the speech section
    s = sub1(s, "/* ---- Turn: speech ---- */\n",
"""/*
 * Stack-chan's ask (a double tap): the text goes to the chat as a typed message and the
 * reply is played like a spoken one. Replies arrive through the ordinary path (on_message,
 * start_tts). If the message can't go out, the fallback line is queued as a say instead.
 */
static void ask_begin(uint32_t gen, const char *text)
{
    if (turn_start(gen, false)) {   /* ends a typed turn in progress, as a press does */
        s_turn.ask = true;
        stackchan_tts_prewarm();   /* TLS to Google while Muse thinks */
        ESP_LOGI(TAG, "stackchan ask: %u bytes", (unsigned)strlen(text));
        send_chat(text, "text", false);
        if (s_turn.phase == P_WAIT_REPLY) {
            return;
        }
    }
    /* turn_fail told the voice task; the line follows its error. */
    stackchan_ask_end(false);
    stackchan_say_post(stackchan_fallback_phrase(), nullptr, nullptr);
}

/* No answer from Muse in time: this turn says a line of Stack-chan's own, as a say does. */
static void ask_fallback(void)
{
    ESP_LOGW(TAG, "stackchan ask: no reply in %d s, saying a line of its own", (int)(ASK_TIMEOUT_US / 1000000));
    int64_t t = now_us();
    s_turn.local = true;   /* a late reply is left alone (on_event) */
    s_turn.agent_busy = s_turn.detached = false;
    s_turn.last_event_us = s_turn.last_content_us = t - SETTLE_US;
    msg_t &m = s_turn.msgs[s_turn.nmsgs++];
    m = msg_t{};
    strlcpy(m.id, "local-fallback", sizeof(m.id));
    append_text(m, stackchan_fallback_phrase());
    message_done(0, nullptr);
}

/* ---- Turn: speech ---- */
""")
    # the timeout: while no message has started
    # (newer SDKs: `ours` counts the messages that are this turn's own, `!ours` where `!nmsgs` was)
    for cond in ("ours", "s_turn.nmsgs"):
        old = "    if (!%s) {\n        /* Muse says it's still on it" % cond
        if s.count(old) == 1:
            break
    s = sub1(s, old,
             "    if (!%s && s_turn.ask && t - s_turn.chat_us > ASK_TIMEOUT_US) {\n"
             "        ask_fallback();\n"
             "        return;\n"
             "    }\n"
             "    if (!%s) {\n        /* Muse says it's still on it" % (cond, cond))
    # An ask is answered by one spoken message: only what is inside 「」 (all of a reply without
    # any), and once one is spoken no other message of the turn speaks. A reply without 「」 waits
    # a moment for one that has them (narration in one message, the line in the next).
    # The speech filter runs in start_tts() before a message is taken for speaking; what it
    # picks goes to the SDK's tts_speak() (muse_tts.h provider) in place of the message's own text.
    s = sub1(s, "        m.pcm_start = s_turn.pcm_out;\n        m.tts = TTS_ACTIVE;\n        s_turn.tts_msg = i;\n",
             "        const char *speech = nullptr;   /* what to speak instead of the message's own text */\n"
             "        static char quoted[TEXT_MAX];   /* the start_tts caller is the one session task */\n"
             "        const char *own = s_turn.texts ? s_turn.texts + i * TEXT_MAX : nullptr;\n"
             "        if (s_turn.ask && !s_turn.local && own && own[0]) {\n"
             "            if (s_turn.ask_spoke) {   /* already answered: not twice */\n"
             "                m.tts = TTS_FINISHED;\n"
             "                continue;\n"
             "            }\n"
             "            if (!strstr(own, \"\\xE3\\x80\\x8C\")) {   /* no 「 in it */\n"
             "                bool quoted_elsewhere = false;\n"
             "                for (int j = 0; j < s_turn.nmsgs && s_turn.texts; j++) {\n"
             "                    quoted_elsewhere |= j != i && s_turn.msgs[j].len && strstr(s_turn.texts + j * TEXT_MAX, \"\\xE3\\x80\\x8C\");\n"
             "                }\n"
             "                if (quoted_elsewhere) {   /* the narration around the line */\n"
             "                    m.tts = TTS_FINISHED;\n"
             "                    continue;\n"
             "                }\n"
             "                if (now_us() - s_turn.last_content_us < ASK_HOLD_US) {\n"
             "                    return;   /* a message with 「」 may follow */\n"
             "                }\n"
             "            } else if (stackchan_quoted_speech(own, quoted, sizeof(quoted))) {\n"
             "                speech = quoted;   /* the captions keep the whole reply */\n"
             "            }\n"
             "            s_turn.ask_spoke = true;\n"
             "        }\n"
             "        m.pcm_start = s_turn.pcm_out;\n        m.tts = TTS_ACTIVE;\n        s_turn.tts_msg = i;\n")
    s = sub1(s, "static bool tts_speak(int i)\n{\n    const muse_tts_provider_t *tts = s_tts.load();\n"
                "    const char *text = s_turn.texts ? s_turn.texts + i * TEXT_MAX : nullptr;\n",
             "static bool tts_speak(int i, const char *speech)\n{\n    const muse_tts_provider_t *tts = s_tts.load();\n"
             "    const char *text = speech ? speech : s_turn.texts ? s_turn.texts + i * TEXT_MAX : nullptr;\n")
    s = sub1(s, "        if (voiced && tts_speak(i)) {\n", "        if (voiced && tts_speak(i, speech)) {\n")
    # one turn's end: let the next tap in, and tell whether a reply was spoken
    s = sub_any(s, [
        ("    turn_reset_streams();\n    for (int i = 0; i < s_turn.nheld; i++) {",
         "    if (s_turn.ask) {\n        stackchan_ask_end(s_turn.ask_spoke);\n        s_turn.ask = false;\n    }\n"
         "    turn_reset_streams();\n    for (int i = 0; i < s_turn.nheld; i++) {"),
        ("    turn_reset_streams();\n    s_turn.phase = P_IDLE;\n",
         "    if (s_turn.ask) {\n        stackchan_ask_end(s_turn.ask_spoke);\n        s_turn.ask = false;\n    }\n"
         "    turn_reset_streams();\n    s_turn.phase = P_IDLE;\n"),
    ])
    # a late reply to an ask is not played afterwards as an incoming one
    s = sub1(s, "    bool more = !text && s_incoming_used && (s_turn.detached || s_turn.agent_busy);",
             "    bool more = !text && !s_turn.ask && s_incoming_used && (s_turn.detached || s_turn.agent_busy);")
    # the dispatch
    s = sub1(s, "    case CMD_SAY:\n        if (cmd.gen == s_gen.load()) {\n            say_begin(cmd.gen, cmd.text);\n        }\n        free(cmd.text);\n        break;\n",
             "    case CMD_SAY:\n        if (cmd.gen == s_gen.load()) {\n            say_begin(cmd.gen, cmd.text);\n        }\n        free(cmd.text);\n        break;\n"
             "    case CMD_ASK:\n        if (cmd.gen == s_gen.load()) {\n            ask_begin(cmd.gen, cmd.text);\n        } else {\n            stackchan_ask_end(false);   /* a press came first */\n        }\n        free(cmd.text);\n        break;\n")
    # the voice task's entry point: a say or an ask
    s = sub1(s, "    char *text = stackchan_say_take();\n    if (!text) {\n        return false;\n    }\n",
             "    bool ask = false;\n    char *text = stackchan_say_take_kind(&ask);\n    if (!text) {\n        return false;\n    }\n")
    s = sub1(s, "    cmd_t cmd{ CMD_SAY, gen, text };\n", "    cmd_t cmd{ ask ? CMD_ASK : CMD_SAY, gen, text };\n")
    s = sub1(s, 'ESP_LOGW(TAG, "stackchan.say dropped: session busy");',
             'ESP_LOGW(TAG, "stackchan.%s dropped: session busy", ask ? "ask" : "say");\n        if (ask) stackchan_ask_end(false);')
    return s

edit("components/muse/muse_chat_session.cpp", chat)

edit("components/muse/muse_chat.h", lambda s: sub1(s,
    " * waiting (stackchan_say_take); it then starts a turn of its own that speaks\n"
    " * that text, played like any reply (muse_chat_turn_event and the rest),\n"
    " * without posting anything to the chat.\n",
    " * waiting (stackchan_say_take_kind); it then starts a turn of its own that speaks\n"
    " * that text, played like any reply (muse_chat_turn_event and the rest),\n"
    " * without posting anything to the chat. An ask (a double tap) instead posts\n"
    " * the text to the chat and plays Muse's reply the same way.\n"))
