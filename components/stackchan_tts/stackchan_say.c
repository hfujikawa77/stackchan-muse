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
    size_t keep = whole_utf8(text, n, STACKCHAN_SAY_MAX);
    char *copy = heap_caps_malloc(keep + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!copy) return false;
    memcpy(copy, text, keep);
    copy[keep] = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_text) ESP_LOGI(TAG, "replacing a say not yet played");
    free(s_text);
    s_text = copy;
    strcpy(s_voice, voice ? voice : "");
    s_ask = ask;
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
    return stackchan_ask_post(STACKCHAN_TAP_MARKER
                              "頭を2回タップされたよ。先読みしてある話題から1つ選んで、"
                              "そのまま声に出して話せる自然な口語で、1〜2文・80文字くらいで話して。");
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
        free(t);
        return NULL;
    }
    if (ask) *ask = is_ask;
    return t;
}
