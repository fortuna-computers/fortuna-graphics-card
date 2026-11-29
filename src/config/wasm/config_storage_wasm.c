// Web page's settings storage: the blob as hex text in the browser's
// localStorage, so the settings survive a reload.
#include "config/config_storage.h"

#include <emscripten.h>
#include <stdio.h>

static const char KEY[] = "fortuna.config";

// Copies the stored hex text into out (NUL-terminated); returns its length,
// 0 when nothing is stored or localStorage is unavailable.
EM_JS(int, storage_get, (const char *key, char *out, int max), {
    let text = null;
    try { text = localStorage.getItem(UTF8ToString(key)); } catch (e) { }
    if (text === null || text.length + 1 > max) return 0;
    stringToUTF8(text, out, max);
    return text.length;
});

EM_JS(bool, storage_set, (const char *key, const char *text), {
    try { localStorage.setItem(UTF8ToString(key), UTF8ToString(text)); return true; }
    catch (e) { console.error("config: localStorage:", e); return false; }
});

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

size_t config_storage_read(uint8_t *buf, size_t max)
{
    char text[2 * CONFIG_STORAGE_MAX + 1];
    int len = storage_get(KEY, text, sizeof text);
    if (len % 2 != 0 || (size_t)len / 2 > max) {
        fprintf(stderr, "config: localStorage %s has %d characters, ignored\n", KEY, len);
        return 0;
    }
    for (int i = 0; i < len / 2; i++) {
        int hi = hex_digit(text[2 * i]), lo = hex_digit(text[2 * i + 1]);
        if (hi < 0 || lo < 0) {
            fprintf(stderr, "config: localStorage %s isn't hex, ignored\n", KEY);
            return 0;
        }
        buf[i] = (uint8_t)(hi << 4 | lo);
    }
    return (size_t)len / 2;
}

bool config_storage_write(const uint8_t *buf, size_t size)
{
    char text[2 * CONFIG_STORAGE_MAX + 1];
    if (size > CONFIG_STORAGE_MAX)
        return false;
    for (size_t i = 0; i < size; i++)
        snprintf(text + 2 * i, 3, "%02x", buf[i]);
    text[2 * size] = '\0';
    if (!storage_set(KEY, text)) {
        fprintf(stderr, "config: cannot write localStorage %s\n", KEY);
        return false;
    }
    return true;
}
