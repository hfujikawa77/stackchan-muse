// stackchan.say: text Muse asked Stack-chan to say, outside any chat turn.
// The command handler (Home Link task) posts it here and replies at once; the
// Muse voice task picks it up when idle and plays it like a reply, through
// stackchan_tts.
#include "stackchan_tts.h"

#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "sc.say";

#define SAY_STALE_US (60LL * 1000000)   // not played within this long (device busy): dropped

static SemaphoreHandle_t s_lock;
static char *volatile s_text;  // pending text, or NULL
static char s_voice[40];       // its voice, or "" (by language)
static bool s_ask;             // the text is for Muse (sent as a chat message, the reply spoken), not to be spoken
static int64_t s_posted_us;
static void (*s_wake)(void);

// An ask (#12) is answered by one spoken reply, and nothing else may speak for it:
// - no second ask while one is in flight (queued or being answered), up to ASK_INFLIGHT_US;
// - a say that comes while it is answered (Muse acting on the same cue with stackchan.say as
//   well as replying) waits for the ask turn, and is dropped if the reply was spoken, as is one
//   within SAY_AFTER_ASK_US after it. If no reply was spoken (the fallback line), it is played.
#define ASK_INFLIGHT_US (60LL * 1000000)
#define SAY_AFTER_ASK_US (5LL * 1000000)
static int64_t s_ask_inflight_until_us;   // 0: none
static int64_t s_ask_start_us;
static int64_t s_quiet_until_us;          // says before this are dropped

// Bytes of s (at most max) that end on a whole UTF-8 character.
static size_t whole_utf8(const char *s, size_t n, size_t max) {
    if (n <= max) return n;
    size_t i = max;
    while (i && ((unsigned char)s[i] & 0xC0) == 0x80) i--;   // s[i] must start a character
    return i;
}

// Created by the first post (only the command task posts); take() waits for it.
static bool ensure_lock(void) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    return s_lock != NULL;
}

void stackchan_say_set_wake(void (*wake)(void)) {
    s_wake = wake;
}

bool stackchan_say_post(const char *text, size_t *bytes, bool *truncated) {
    return stackchan_say_post_voice(text, NULL, bytes, truncated);
}

static bool post_text(const char *text, const char *voice, bool ask, size_t *bytes, bool *truncated) {
    if (!text || !text[0] || !ensure_lock()) return false;
    if (voice && strlen(voice) >= sizeof s_voice) return false;
    size_t n = strlen(text);
    if (!ask && esp_timer_get_time() < s_quiet_until_us) {   // the reply to an ask was just spoken
        ESP_LOGI(TAG, "ignoring a say right after the reply to an ask was spoken (%u bytes)", (unsigned)n);
        if (bytes) *bytes = n;
        if (truncated) *truncated = false;
        return true;
    }
    size_t keep = whole_utf8(text, n, STACKCHAN_SAY_MAX);
    char *copy = heap_caps_malloc(keep + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!copy) return false;
    memcpy(copy, text, keep);
    copy[keep] = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!ask && s_text && s_ask) {   // an ask is waiting to start: a say must not replace it
        xSemaphoreGive(s_lock);
        free(copy);
        ESP_LOGI(TAG, "ignoring a say: an ask is waiting to be sent");
        if (bytes) *bytes = keep;
        if (truncated) *truncated = keep < n;
        return true;
    }
    if (s_text) ESP_LOGI(TAG, "replacing a say not yet played");
    free(s_text);
    s_text = copy;
    strcpy(s_voice, voice ? voice : "");
    s_ask = ask;
    if (ask) {
        s_ask_start_us = s_posted_us = esp_timer_get_time();
        s_ask_inflight_until_us = s_ask_start_us + ASK_INFLIGHT_US;
    }
    s_posted_us = esp_timer_get_time();
    xSemaphoreGive(s_lock);
    if (bytes) *bytes = keep;
    if (truncated) *truncated = keep < n;
    ESP_LOGI(TAG, "queued %u bytes%s%s%s%s", (unsigned)keep, ask ? " (ask Muse)" : "", keep < n ? " (truncated)" : "",
             voice ? ", voice " : "", voice ? voice : "");
    if (s_wake) s_wake();
    return true;
}

bool stackchan_say_post_voice(const char *text, const char *voice, size_t *bytes, bool *truncated) {
    return post_text(text, voice, false, bytes, truncated);
}

bool stackchan_ask_post(const char *text) {
    return post_text(text, NULL, true, NULL, NULL);
}

// ---- double tap (#12) ----

// The message for Muse. It starts with STACKCHAN_TAP_MARKER, which Muse tells a spoken
// ask by; the rest asks for what to say, in case it doesn't know the marker.
bool stackchan_tap_talk(void) {
    if (esp_timer_get_time() < s_ask_inflight_until_us) {
        ESP_LOGI(TAG, "a tap is still being answered");
        return false;
    }
    return stackchan_ask_post(STACKCHAN_TAP_MARKER
                              "頭を2回タップされたよ。先読みしてある話題から1つ選んで、"
                              "そのまま声に出して話せる自然な口語で、1〜2文・80文字くらいで話して。");
}

// What is spoken of a reply to an ask (#12): the contents of its 「」 only, not the narration
// around them. Several 「」 are joined in order (a 。 between them unless one already ends in
// punctuation); a nested 「」 / 『』 stays inside its outer one; one never closed runs to the end.
// Returns false, with out untouched, when there is no 「」 or nothing inside them: speak all of it.
bool stackchan_quoted_speech(const char *text, char *out, size_t cap) {
    static const char OPEN[] = "\xE3\x80\x8C", CLOSE[] = "\xE3\x80\x8D";       // 「 」
    static const char OPEN2[] = "\xE3\x80\x8E", CLOSE2[] = "\xE3\x80\x8F";     // 『 』
    if (!text || !out || cap < 2) return false;
    size_t n = 0;
    int depth = 0;
    const char *last = NULL;   // the start of the last character copied
    for (const char *p = text; *p;) {
        bool open = !strncmp(p, OPEN, 3) || !strncmp(p, OPEN2, 3);
        bool close = !strncmp(p, CLOSE, 3) || !strncmp(p, CLOSE2, 3);
        if (open && depth++ == 0) {   // an outer 「: a new piece starts
            if (n) {
                // Join: a 。 unless the previous piece ends in 。！？ (or ! ?).
                bool stop = !strncmp(last, "\xE3\x80\x82", 3) || !strncmp(last, "\xEF\xBC\x81", 3) ||
                            !strncmp(last, "\xEF\xBC\x9F", 3) || *last == '!' || *last == '?';
                if (!stop && n + 3 < cap) {
                    memcpy(out + n, "\xE3\x80\x82", 3);
                    last = out + n;
                    n += 3;
                }
            }
            p += 3;
            continue;
        }
        if (close && depth > 0) {
            if (--depth == 0) { p += 3; continue; }   // the outer 」: the piece ends
        }
        if (depth > 0) {
            size_t len = 1;
            if ((unsigned char)*p >= 0xF0) len = 4;
            else if ((unsigned char)*p >= 0xE0) len = 3;
            else if ((unsigned char)*p >= 0xC0) len = 2;
            if (n + len >= cap) break;   // no room: stop on a whole character
            for (size_t i = 0; i < len && p[i]; i++) out[n + i] = p[i];
            last = out + n;
            n += len;
            p += len;
        } else {
            p++;
        }
    }
    // `last` points into out, which may have been joined past: recheck non-blank content.
    bool any = false;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)out[i];
        if (c != ' ' && c != '\n' && c != '\t') { any = true; break; }
    }
    if (!any) return false;
    out[n] = 0;
    return true;
}

// What Stack-chan says when Muse doesn't answer in time.
static const char *const k_fallback[] = {
    "えへへ、さわってくれてありがとう。",
    "ん？呼んだ？",
    "ふふっ、くすぐったいよ。",
    "お話ししたいことがあったんだけど、忘れちゃった。",
    "今日もいい一日になるといいね。",
    "ちょっと考え中なんだ。またあとでね。",
};

const char *stackchan_fallback_phrase(void) {
    static int last = -1;
    int n = (int)(sizeof k_fallback / sizeof k_fallback[0]);
    int i = (int)(esp_random() % (uint32_t)n);
    if (i == last) i = (i + 1) % n;   // not the same one twice running
    last = i;
    return k_fallback[i];
}

// The ask is over (its turn ended, or it never started). `spoke`: a reply to it was spoken.
void stackchan_ask_end(bool spoke) {
    if (!ensure_lock()) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_ask_inflight_until_us = 0;
    if (spoke) {
        s_quiet_until_us = esp_timer_get_time() + SAY_AFTER_ASK_US;
        if (s_text && !s_ask && s_posted_us >= s_ask_start_us) {   // a say that came while it was answered
            ESP_LOGI(TAG, "dropping a say queued while the reply to an ask was spoken");
            free(s_text);
            s_text = NULL;
        }
    }
    xSemaphoreGive(s_lock);
}

bool stackchan_say_waiting(void) {
    return s_text != NULL;   // a peek; stackchan_say_take() decides under the lock
}

char *stackchan_say_take(void) {
    return stackchan_say_take_kind(NULL);
}

char *stackchan_say_take_kind(bool *ask) {
    if (ask) *ask = false;
    if (!s_lock) return NULL;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    char *t = s_text;
    s_text = NULL;
    bool is_ask = s_ask;
    s_ask = false;
    bool stale = t && esp_timer_get_time() - s_posted_us > SAY_STALE_US;
    // The voice goes to the TTS request that speaks this text (the next one started).
    if (t && !stale && s_voice[0]) stackchan_tts_set_next_voice(s_voice);
    xSemaphoreGive(s_lock);
    if (stale) {
        ESP_LOGW(TAG, "dropping a say queued %d s ago", (int)(SAY_STALE_US / 1000000));
        if (is_ask) s_ask_inflight_until_us = 0;
        free(t);
        return NULL;
    }
    if (ask) *ask = is_ask;
    return t;
}
