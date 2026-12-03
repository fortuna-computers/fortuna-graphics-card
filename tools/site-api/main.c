// site-api: the web site's API reference page, from the same tables the
// demo's API reference draws (src/demo/api_*.c), so the two never drift.
//
//   site-api TEMPLATE OUTDIR
//
// Reads TEMPLATE (site/api.html), replaces its "<!-- API -->" line with the
// reference, and writes OUTDIR/api.html plus OUTDIR/api/<name>.png: each
// example's picture, or the whole page for the pages drawn by hand (the
// guides, the connector).
#include "comm/comm.h"
#include "demo/api_doc.h"
#include "framebuffer/framebuffer.h"
#include "framebuffer/palette.h"
#include "input/input.h"
#include "output/output.h"

#include "stb_image_write.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char MARKER[] = "<!-- API -->";

static bool save_png(const Framebuffer *fb, const char *path)
{
    uint8_t *rgb = malloc((size_t)fb->width * (size_t)fb->height * 3);
    if (rgb == nullptr) {
        fprintf(stderr, "site-api: out of memory writing %s\n", path);
        return false;
    }
    uint8_t *p = rgb;
    for (int y = 0; y < fb->height; y++)
        for (int x = 0; x < fb->width; x++) {
            uint32_t c = fb_palette[fb_get_pixel(fb, (int16_t)x, (int16_t)y)];
            *p++ = (uint8_t)(c >> 16);
            *p++ = (uint8_t)(c >> 8);
            *p++ = (uint8_t)c;
        }
    bool ok = stbi_write_png(path, fb->width, fb->height, 3, rgb, fb->width * 3) != 0;
    free(rgb);
    if (!ok)
        fprintf(stderr, "site-api: cannot write %s\n", path);
    return ok;
}

static void html_text(FILE *out, const char *text)
{
    for (; *text != '\0'; text++) {
        switch (*text) {
        case '<': fputs("&lt;", out); break;
        case '>': fputs("&gt;", out); break;
        case '&': fputs("&amp;", out); break;
        case '"': fputs("&quot;", out); break;
        default: fputc(*text, out);
        }
    }
}

// An anchor or file name: the name in lower case, a dash for each run of
// other characters ("Text & images" -> "text-images"; "fc_line" stays).
typedef struct {
    char text[64];
} Slug;

static Slug slug(const char *name)
{
    Slug out = { 0 };
    size_t n = 0;
    bool dash = false;
    for (; *name != '\0' && n + 2 < sizeof out.text; name++) {
        char c = *name >= 'A' && *name <= 'Z' ? (char)(*name - 'A' + 'a') : *name;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
            dash = n > 0;
            continue;
        }
        if (dash)
            out.text[n++] = '-';
        dash = false;
        out.text[n++] = c;
    }
    return out;
}

static void css_color(FILE *out, uint8_t color)
{
    fprintf(out, "#%06X", (unsigned)fb_palette[color]);
}

// The demo wraps its explanation in short lines; the page joins them.
static void explain(FILE *out, const ApiFunc *f)
{
    fputs("<p>", out);
    for (int i = 0; i < API_MAX_EXPLAIN && f->explain[i] != nullptr; i++) {
        if (i > 0)
            fputc(' ', out);
        html_text(out, f->explain[i]);
    }
    fputs("</p>\n", out);
}

static void params(FILE *out, const ApiFunc *f)
{
    // An event's "signature" is the struct the parser fills: fields.
    bool fields = strchr(f->signature, '(') == nullptr;
    fprintf(out, "<h4>%s</h4>\n", fields ? "Fields" : "Parameters");
    if (f->params[0].name == nullptr)
        fprintf(out, "<p>%s</p>\n", fields ? "None." : "None besides buf and max.");
    else {
        fputs("<dl class=\"params\">\n", out);
        for (int i = 0; i < API_MAX_PARAMS && f->params[i].name != nullptr; i++) {
            fputs("<dt><code>", out);
            html_text(out, f->params[i].name);
            fputs("</code></dt><dd>", out);
            html_text(out, f->params[i].meaning);
            fputs("</dd>\n", out);
        }
        fputs("</dl>\n", out);
    }
    if (!f->event) {
        fputs("<p class=\"note\">", out);
        html_text(out, api_buf_max_note);
        fputs("</p>\n", out);
    }
}

// The bytes, a colored run per field with its label under it, as on the
// demo's page.
static void bytes(FILE *out, const ApiFunc *f, const ApiExample *ex)
{
    fprintf(out, "<h4>%s: %d</h4>\n", f->event ? "Bytes from the card" : "SPI bytes", ex->len);
    fputs("<div class=\"bytes\">", out);
    int at = 0;
    for (int k = 0; k <= ex->field_count && at < ex->len; k++) {
        bool labelled = k < ex->field_count;
        int len = labelled ? ex->fields[k].len : ex->len - at;
        if (at + len > ex->len)
            len = ex->len - at;
        uint8_t box, label;
        api_field_colors(labelled ? k : -1, &box, &label);
        fputs("<span class=\"field\"><span class=\"b\" style=\"background:", out);
        css_color(out, box);
        fputs("\">", out);
        for (int i = at; i < at + len; i++)
            fprintf(out, "%s%02X", i > at ? " " : "", ex->bytes[i]);
        fputs("</span><span class=\"l\" style=\"color:", out);
        css_color(out, label);
        fputs("\">", out);
        if (labelled)
            html_text(out, k == 0 && !f->event ? "command" : ex->fields[k].label);
        fputs("</span></span>", out);
        at += len;
    }
    fputs("</div>\n<p class=\"note\">16-bit values: low byte first.</p>\n", out);
}

static bool function_entry(FILE *out, const char *dir, const ApiSection *section,
                           const ApiEntry *entry)
{
    const ApiFunc *f = entry->func;
    char png[512];
    const Slug slugged = slug(f->name);
    const char *id = slugged.text;
    snprintf(png, sizeof png, "%s/api/%s.png", dir, id);
    fprintf(out, "<article class=\"api-entry\" id=\"%s\">\n<h3><code>", id);
    html_text(out, f->name);
    fputs("</code>", out);
    if (f->draw_page == nullptr) {
        fputs(" <span class=\"op\">", out);
        if (!f->event)
            fprintf(out, "0x%02X ", f->opcode);
        html_text(out, f->command);
        fputs("</span>", out);
    }
    fputs("</h3>\n", out);

    // Pages drawn by hand (guides, the connector): the page itself.
    if (f->draw_page != nullptr) {
        explain(out, f);
        Framebuffer fb = { 0 };
        if (!fb_init(&fb, 640, 480))
            return false;
        api_draw_function_page(&fb, section->name, f);
        bool ok = save_png(&fb, png);
        fb_free(&fb);
        fprintf(out, "<img class=\"screen\" src=\"api/%s.png\" width=\"640\" height=\"480\" "
                     "alt=\"The demo's page: ", id);
        html_text(out, entry->summary);
        fputs("\" loading=\"lazy\">\n</article>\n", out);
        return ok;
    }

    fputs("<pre class=\"sig\"><code>", out);
    html_text(out, f->signature);
    fputs("</code></pre>\n", out);
    explain(out, f);
    params(out, f);

    Framebuffer fb = { 0 };
    if (f->picture && !fb_init(&fb, API_BOX_W + 1, API_BOX_H + 1))
        return false;
    ApiExample ex;
    api_run_example(&fb, f, &ex, 0, 0);
    fputs("<h4>Example</h4>\n<pre><code>", out);
    html_text(out, ex.call);
    fputs("</code></pre>\n", out);
    bool ok = true;
    if (f->picture) {
        ok = save_png(&fb, png);
        fprintf(out, "<img class=\"example\" src=\"api/%s.png\" width=\"%d\" height=\"%d\" "
                     "alt=\"What the example draws\" loading=\"lazy\">\n",
                id, fb.width, fb.height);
        fb_free(&fb);
    }
    if (ex.len < 0) {
        fprintf(stderr, "site-api: %s: example too large\n", f->name);
        return false;
    }
    bytes(out, f, &ex);
    fputs("</article>\n", out);
    return ok;
}

static bool reference(FILE *out, const char *dir)
{
    // Contents: the demo's main page and section pages in one list.
    fputs("<nav class=\"toc\" aria-label=\"API sections\">\n", out);
    for (int s = 0; s < api_section_count(); s++) {
        int n;
        const ApiSection *section = api_section(s, &n);
        fprintf(out, "<details><summary><a href=\"#%s\">", slug(section->name).text);
        html_text(out, section->name);
        fputs("</a> <span class=\"blurb\">", out);
        html_text(out, section->blurb[0]);
        fputc(' ', out);
        html_text(out, section->blurb[1]);
        fputs("</span></summary>\n<ul>\n", out);
        for (int e = 0; e < n; e++) {
            const ApiFunc *f = section->entries[e].func;
            fprintf(out, "<li><a href=\"#%s\"><code>", slug(f->name).text);
            html_text(out, f->name);
            fputs("</code></a> ", out);
            html_text(out, section->entries[e].summary);
            fputs("</li>\n", out);
        }
        fputs("</ul></details>\n", out);
    }
    fputs("</nav>\n", out);

    for (int s = 0; s < api_section_count(); s++) {
        int n;
        const ApiSection *section = api_section(s, &n);
        fprintf(out, "<section id=\"%s\">\n<h2>", slug(section->name).text);
        html_text(out, section->name);
        fputs("</h2>\n<p class=\"blurb\">", out);
        html_text(out, section->blurb[0]);
        fputc(' ', out);
        html_text(out, section->blurb[1]);
        fputs(".</p>\n", out);
        for (int e = 0; e < n; e++)
            if (!function_entry(out, dir, section, &section->entries[e]))
                return false;
        fputs("</section>\n", out);
    }
    return true;
}

static char *read_file(const char *path)
{
    FILE *in = fopen(path, "rb");
    if (in == nullptr) {
        perror(path);
        return nullptr;
    }
    fseek(in, 0, SEEK_END);
    long size = ftell(in);
    rewind(in);
    char *text = malloc((size_t)size + 1);
    if (text == nullptr || fread(text, 1, (size_t)size, in) != (size_t)size) {
        fprintf(stderr, "site-api: cannot read %s\n", path);
        free(text);
        fclose(in);
        return nullptr;
    }
    text[size] = '\0';
    fclose(in);
    return text;
}

// The demo's code expects a running card: fonts, slots and the rest.
static bool start_card(Framebuffer *screen)
{
    return fb_set_mode(screen, FB_RES_640X480, false) && output_start(screen) &&
           input_start(screen) && comm_init(screen);
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: site-api TEMPLATE OUTDIR\n");
        return 2;
    }
    const char *dir = argv[2];
    char path[512];
    snprintf(path, sizeof path, "%s/api", dir);
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        perror(dir);
        return 1;
    }
    if (mkdir(path, 0755) != 0 && errno != EEXIST) {
        perror(path);
        return 1;
    }
    char *template = read_file(argv[1]);
    if (template == nullptr)
        return 1;
    char *marker = strstr(template, MARKER);
    if (marker == nullptr) {
        fprintf(stderr, "site-api: %s has no %s line\n", argv[1], MARKER);
        return 1;
    }
    static Framebuffer screen;
    if (!start_card(&screen)) {
        fprintf(stderr, "site-api: cannot start the card\n");
        return 1;
    }
    snprintf(path, sizeof path, "%s/api.html", dir);
    FILE *out = fopen(path, "w");
    if (out == nullptr) {
        perror(path);
        return 1;
    }
    fwrite(template, 1, (size_t)(marker - template), out);
    bool ok = reference(out, dir);
    fputs(marker + strlen(MARKER), out);
    if (fclose(out) != 0 || !ok) {
        fprintf(stderr, "site-api: failed writing %s\n", path);
        return 1;
    }
    free(template);
    return 0;
}
