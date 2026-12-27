// Text-to-speech for Muse replies (MP3 out, fetched on its own task): Google Cloud TTS, or TTS Quest's
// VOICEVOX (Zundamon, credit "VOICEVOX:ずんだもん"), chosen by stackchan_tts_set_engine_quest().
#pragma once
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// True when an API key is stored (set it over serial: ">tts_key=<key>").
bool stackchan_tts_enabled(void);

// The speech engine: Google Cloud TTS (false, the default) or TTS Quest's VOICEVOX, Zundamon (true).
// Also set over serial (">tts_engine=quest|google") and from Settings > Sound. Takes effect on the next reply.
bool stackchan_tts_engine_is_quest(void);
bool stackchan_tts_set_engine_quest(bool quest);

// Opens the connection to Google ahead of time (call when a turn starts). Returns at once.
void stackchan_tts_prewarm(void);

// Starts fetching speech for `text` in the background. Replaces any request in
// flight. Returns false when TTS isn't configured or can't start.
bool stackchan_tts_begin(const char *text);

// Copies up to `max` bytes of MP3 into dst without blocking. *ended is set once
// the request is complete and fully read; *failed when it ended with no audio.
size_t stackchan_tts_read(unsigned char *dst, size_t max, bool *ended, bool *failed);

// Muse's text-to-speech provider hook (muse_tts.h): the four calls muse_app.c registers. The
// session asks start() to speak a reply and plays the MP3 read() returns. state() is the
// value of muse_tts_state_t (0 idle, 1 running, 2 done, 3 failed): it turns 3 when no audio
// came within 12 s. cancel() drops the request in flight, if any.
bool stackchan_tts_provider_start(const char *text);
size_t stackchan_tts_provider_read(unsigned char *dst, size_t max);
int stackchan_tts_provider_state(void);
void stackchan_tts_provider_cancel(void);

// Serial commands (line without the leading '>'): "tts_key=...", "tts_voice=...",
// "tts_voice_en=...", "tts_voice_mn=..." ("" restores the default), "tts_key=" (clear),
// "say=TEXT", "sayv=VOICE,TEXT". Returns true if the line was one of them.
bool stackchan_tts_console_command(const char *line);

// ---- stackchan.say (stackchan_say.c) ----

// Longest text spoken, in bytes; longer text is cut at a whole UTF-8 character.
// Below the Muse turn's TEXT_MAX (1024 on the CoreS3), which a message holds.
#define STACKCHAN_SAY_MAX 1023

// Queues text to be spoken outside any chat turn, replacing one not yet played,
// and returns at once. *bytes gets the length kept, *truncated whether it was cut.
bool stackchan_say_post(const char *text, size_t *bytes, bool *truncated);
// The same with a Google TTS voice for it (e.g. "en-US-Neural2-C"), or NULL for the voice of
// each sentence's language (#13). False also for a voice name 40 bytes or longer.
bool stackchan_say_post_voice(const char *text, const char *voice, size_t *bytes, bool *truncated);

// The voice for the next stackchan_tts_begin() only (it expires after 15 s if none comes).
// Without one, each sentence is read in the voice for its language: Japanese tts_voice,
// English tts_voice_en, Mongolian tts_voice_mn (by its letters; mixed: the most letters).
void stackchan_tts_set_next_voice(const char *voice);

// For the Muse voice task while idle: whether a say is queued, and taking it
// (malloc'd, the caller frees; NULL if none, or dropped as stale).
bool stackchan_say_waiting(void);
char *stackchan_say_take(void);
// The same, saying whether the text is an ask (below) rather than something to speak.
char *stackchan_say_take_kind(bool *ask);

// Queues text for Muse, as a chat message from the device: the reply is spoken (and shown) like
// any other reply, by the same voice task that plays a say. Replaces a say or ask not yet taken.
bool stackchan_ask_post(const char *text);

// ---- Double tap (#12) ----

// Starts every double-tap message. Muse tells a spoken ask by it, and answers in 1-2 spoken
// sentences from its prepared topics. Change it here and in Muse's instructions together.
#define STACKCHAN_TAP_MARKER "「なでなで」"

// The Muse session tells when an ask's turn is over (or never started): `spoke` says a reply
// to it was spoken. Lets the next tap in, and drops a say that came while the reply was spoken.
void stackchan_ask_end(bool spoke);

// Asks Muse for something to say (an ask starting with the marker). Called on a double tap and by ">dtap".
bool stackchan_tap_talk(void);

// What to speak of a reply to an ask: only what is inside its 「」 (several are joined; text
// outside them, like a lead-in, is not spoken). Writes it to out (cap bytes, NUL-terminated) and
// returns true; returns false when the reply has no 「」 or they are empty, and then all of it is
// spoken. Only asks use it: other replies are spoken whole.
bool stackchan_quoted_speech(const char *text, char *out, size_t cap);

// A short line for Stack-chan to say when Muse doesn't answer a tap in time (one of several).
const char *stackchan_fallback_phrase(void);

// Called after each post, so a resting voice task wakes for it.
void stackchan_say_set_wake(void (*wake)(void));

#ifdef __cplusplus
}
#endif
