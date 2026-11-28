#include "description.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { MAX_WORDS = 4, MAX_LINE = 256 };

typedef struct {
    char *error;
    size_t error_size;
    int line;   // 0 once the whole file is read
} parser;

static bool fail(parser *p, const char *format, ...)
{
    int n = p->line > 0 ? snprintf(p->error, p->error_size, "line %d: ", p->line)
                        : snprintf(p->error, p->error_size, "end of file: ");
    if (n >= 0 && (size_t)n < p->error_size) {
        va_list args;
        va_start(args, format);
        vsnprintf(p->error + n, p->error_size - (size_t)n, format, args);
        va_end(args);
    }
    return false;
}

static bool is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool valid_code_point(uint32_t cp)
{
    return cp <= FVF_MAX_CODE_POINT && (cp < 0xD800 || cp > 0xDFFF);
}

// "U+" and 4-6 hex digits.
static bool parse_u_plus(const char *word, uint32_t *cp)
{
    if (word[0] != 'U' || word[1] != '+')
        return false;
    size_t digits = strlen(word + 2);
    if (digits < 4 || digits > 6)
        return false;
    uint32_t value = 0;
    for (const char *c = word + 2; *c != '\0'; c++) {
        int d = hex_digit(*c);
        if (d < 0)
            return false;
        value = value * 16 + (uint32_t)d;
    }
    *cp = value;
    return true;
}

// Exactly one well-formed UTF-8 character (no overlong forms).
static bool parse_utf8_char(const char *word, uint32_t *cp)
{
    const unsigned char *s = (const unsigned char *)word;
    int length;
    uint32_t value, minimum;
    if (s[0] < 0x80)              { length = 1; value = s[0];        minimum = 0; }
    else if ((s[0] & 0xE0) == 0xC0) { length = 2; value = s[0] & 0x1F; minimum = 0x80; }
    else if ((s[0] & 0xF0) == 0xE0) { length = 3; value = s[0] & 0x0F; minimum = 0x800; }
    else if ((s[0] & 0xF8) == 0xF0) { length = 4; value = s[0] & 0x07; minimum = 0x10000; }
    else return false;
    for (int i = 1; i < length; i++) {
        if ((s[i] & 0xC0) != 0x80)
            return false;
        value = value << 6 | (s[i] & 0x3F);
    }
    if (s[length] != '\0' || value < minimum)
        return false;
    *cp = value;
    return true;
}

static bool parse_char(parser *p, const char *word, uint32_t *cp)
{
    if (!parse_u_plus(word, cp) && !parse_utf8_char(word, cp))
        return fail(p, "'%s' is not one character or U+ and 4-6 hex digits", word);
    if (!valid_code_point(*cp))
        return fail(p, "'%s' is not a Unicode code point", word);
    return true;
}

static bool parse_dimension(const char *text, const char *end, uint8_t *out)
{
    if (text == end || end - text > 3)
        return false;
    int value = 0;
    for (const char *c = text; c < end; c++) {
        if (*c < '0' || *c > '9')
            return false;
        value = value * 10 + (*c - '0');
    }
    if (value < 1 || value > 255)
        return false;
    *out = (uint8_t)value;
    return true;
}

static bool parse_size(parser *p, const char *word, font_description *d)
{
    const char *x = strchr(word, 'x');
    if (x == nullptr || !parse_dimension(word, x, &d->char_width)
        || !parse_dimension(x + 1, x + strlen(x), &d->char_height))
        return fail(p, "size '%s' is not WIDTHxHEIGHT, each 1-255", word);
    return true;
}

static bool parse_range(parser *p, char *const words[], font_description *d)
{
    uint32_t first, last;
    if (!parse_char(p, words[1], &first) || !parse_char(p, words[2], &last))
        return false;
    if (last < first)
        return fail(p, "range %s %s ends before it starts", words[1], words[2]);
    if (last - first >= UINT16_MAX)
        return fail(p, "range %s %s has more than %d characters", words[1], words[2], UINT16_MAX);
    if (d->range_count == DESCRIPTION_MAX_RANGES)
        return fail(p, "more than %d ranges", DESCRIPTION_MAX_RANGES);
    for (int i = 0; i < d->range_count; i++) {
        const fvf_range *r = &d->ranges[i];
        if (first < r->first + r->count && r->first <= last)
            return fail(p, "range %s %s overlaps range %d (U+%04X to U+%04X)", words[1], words[2],
                        i + 1, (unsigned)r->first, (unsigned)(r->first + r->count - 1));
    }
    d->ranges[d->range_count++] = (fvf_range){ first, (uint16_t)(last - first + 1) };
    d->char_count += last - first + 1;
    return true;
}

static bool parse_statement(parser *p, char *const words[], int count, font_description *d,
                            bool *has_size, bool *has_replacement)
{
    const char *keyword = words[0];
    if (strcmp(keyword, "size") == 0) {
        if (count != 2)
            return fail(p, "usage: size WIDTHxHEIGHT");
        if (*has_size)
            return fail(p, "size given twice");
        *has_size = true;
        return parse_size(p, words[1], d);
    }
    if (strcmp(keyword, "replacement") == 0) {
        if (count != 2)
            return fail(p, "usage: replacement CHARACTER");
        if (*has_replacement)
            return fail(p, "replacement given twice");
        *has_replacement = true;
        return parse_char(p, words[1], &d->replacement);
    }
    if (strcmp(keyword, "range") == 0) {
        if (count != 3)
            return fail(p, "usage: range FIRST LAST");
        return parse_range(p, words, d);
    }
    return fail(p, "unknown keyword '%s' (expected size, replacement or range)", keyword);
}

// Splits line in place into words; returns the count, or -1 if there are
// more than MAX_WORDS.
static int split_words(char *line, char *words[MAX_WORDS])
{
    int count = 0;
    char *c = line;
    while (true) {
        while (is_space(*c))
            c++;
        if (*c == '\0')
            return count;
        if (count == MAX_WORDS)
            return -1;
        words[count++] = c;
        while (*c != '\0' && !is_space(*c))
            c++;
        if (*c != '\0')
            *c++ = '\0';
    }
}

static bool replacement_in_font(const font_description *d)
{
    for (int i = 0; i < d->range_count; i++)
        if (d->replacement >= d->ranges[i].first
            && d->replacement - d->ranges[i].first < d->ranges[i].count)
            return true;
    return false;
}

bool description_parse(const char *text, font_description *d, char *error, size_t error_size)
{
    *d = (font_description){};
    parser p = { error, error_size, 0 };
    bool has_size = false, has_replacement = false;

    if (strncmp(text, "\xEF\xBB\xBF", 3) == 0)   // UTF-8 byte order mark
        text += 3;
    while (*text != '\0') {
        p.line++;
        size_t length = strcspn(text, "\n");
        if (length >= MAX_LINE)
            return fail(&p, "longer than %d bytes", MAX_LINE - 1);
        char line[MAX_LINE];
        memcpy(line, text, length);
        line[length] = '\0';
        text += length + (text[length] == '\n');

        char *words[MAX_WORDS];
        int count = split_words(line, words);
        if (count == 0 || words[0][0] == '#')
            continue;
        if (count < 0)
            return fail(&p, "too many words");
        if (!parse_statement(&p, words, count, d, &has_size, &has_replacement))
            return false;
    }

    p.line = 0;
    if (!has_size)
        return fail(&p, "missing 'size WIDTHxHEIGHT'");
    if (!has_replacement)
        return fail(&p, "missing 'replacement CHARACTER'");
    if (d->range_count == 0)
        return fail(&p, "missing 'range FIRST LAST'");
    if (!replacement_in_font(d))
        return fail(&p, "the replacement character U+%04X is in none of the ranges",
                    (unsigned)d->replacement);
    return true;
}
