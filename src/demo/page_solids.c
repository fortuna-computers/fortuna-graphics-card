// 3D 1: wireframe solids over a striped sunset and a grid floor, 640x480,
// double buffer. Drag to spin, wheel to zoom, right click (or N) for the
// next solid. Edges far away are drawn first and darker.
#include "gfx.h"
#include "pages.h"

#include <math.h>
#include <stdio.h>

enum {
    MAX_V = 128,
    MAX_E = 256,
    SKY_STARS = 70,
    HORIZON = 330,
    KEY_N = 0x11,
};

static const char *const shape_names[] = { "cube", "octahedron", "icosahedron", "torus" };
enum { SHAPES = sizeof shape_names / sizeof shape_names[0] };

static struct {
    float v[MAX_V][3];
    uint8_t edges[MAX_E][2];
    int n_v, n_e, shape;
    float rot_x, rot_y, spin_x, spin_y, zoom;
    int16_t stars[SKY_STARS][2];
} s;

static void add_vertex(float x, float y, float z)
{
    s.v[s.n_v][0] = x;
    s.v[s.n_v][1] = y;
    s.v[s.n_v][2] = z;
    s.n_v++;
}

static float dist2(int a, int b)
{
    float d = 0;
    for (int k = 0; k < 3; k++)
        d += (s.v[a][k] - s.v[b][k]) * (s.v[a][k] - s.v[b][k]);
    return d;
}

// Polyhedra: the edges join the closest pairs of vertices.
static void edges_by_distance(void)
{
    float best = 1e9f;
    for (int i = 0; i < s.n_v; i++)
        for (int j = i + 1; j < s.n_v; j++)
            best = fminf(best, dist2(i, j));
    for (int i = 0; i < s.n_v; i++)
        for (int j = i + 1; j < s.n_v; j++)
            if (dist2(i, j) < best * 1.01f && s.n_e < MAX_E) {
                s.edges[s.n_e][0] = (uint8_t)i;
                s.edges[s.n_e][1] = (uint8_t)j;
                s.n_e++;
            }
}

static void build_torus(void)
{
    const int nu = 16, nv = 8;
    for (int u = 0; u < nu; u++)
        for (int w = 0; w < nv; w++) {
            float a = (float)u / nu * 6.2831853f, b = (float)w / nv * 6.2831853f;
            float r = 1.0f + 0.45f * cosf(b);
            add_vertex(r * cosf(a), 0.45f * sinf(b), r * sinf(a));
            int cur = u * nv + w;
            s.edges[s.n_e][0] = (uint8_t)cur;
            s.edges[s.n_e++][1] = (uint8_t)(((u + 1) % nu) * nv + w);
            s.edges[s.n_e][0] = (uint8_t)cur;
            s.edges[s.n_e++][1] = (uint8_t)(u * nv + (w + 1) % nv);
        }
}

static void build(int shape)
{
    s.shape = shape;
    s.n_v = s.n_e = 0;
    const float phi = 1.618034f;
    switch (shape) {
    case 0:
        for (int i = 0; i < 8; i++)
            add_vertex(i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1);
        break;
    case 1:
        for (int a = 0; a < 3; a++)
            for (int sign = -1; sign <= 1; sign += 2)
                add_vertex(a == 0 ? (float)sign : 0, a == 1 ? (float)sign : 0,
                           a == 2 ? (float)sign : 0);
        break;
    case 2:
        for (int a = 0; a < 3; a++)
            for (int i = 0; i < 4; i++) {
                float p[3] = { 0 };
                p[(a + 1) % 3] = i & 1 ? 1 : -1;
                p[(a + 2) % 3] = i & 2 ? phi : -phi;
                add_vertex(p[0], p[1], p[2]);
            }
        break;
    default: build_torus(); break;
    }
    if (s.n_e == 0)
        edges_by_distance();
    // The same size for every solid.
    float rmax = 0;
    for (int i = 0; i < s.n_v; i++)
        rmax = fmaxf(rmax, sqrtf(s.v[i][0] * s.v[i][0] + s.v[i][1] * s.v[i][1]
                                 + s.v[i][2] * s.v[i][2]));
    for (int i = 0; i < s.n_v; i++)
        for (int k = 0; k < 3; k++)
            s.v[i][k] *= 1.3f / rmax;
}

static void reset(void)
{
    build(0);
    s.rot_x = 0.5f;
    s.rot_y = 0.3f;
    s.spin_x = 0.007f;
    s.spin_y = 0.013f;
    s.zoom = 105;
    for (int i = 0; i < SKY_STARS; i++) {
        s.stars[i][0] = (int16_t)gfx_random(0, 639);
        s.stars[i][1] = (int16_t)gfx_random(0, 300);
    }
}

// A striped sun sitting on the horizon, and a floor grid moving towards the
// viewer.
static void draw_scenery(Framebuffer *fb, uint32_t frame)
{
    for (int i = 0; i < SKY_STARS; i++)
        fb_set_pixel(fb, s.stars[i][0], s.stars[i][1], i & 3 ? C_NAVY : C_SKY);

    const int sun_r = 110;
    for (int dy = 1; dy <= sun_r; dy++) {
        int gap = dy < 64 ? 6 - dy / 11 : 0;
        if (gap > 0 && (dy + (int)frame / 3) % 12 < gap)
            continue;
        uint8_t c = dy > 80 ? C_YELLOW : dy > 55 ? C_ORANGE : dy > 30 ? C_DARK_ORANGE
                  : dy > 12 ? C_RED : C_MAGENTA;
        int hw = (int)sqrtf((float)(sun_r * sun_r - dy * dy));
        fb_hline(fb, (int16_t)(320 - hw), (int16_t)(HORIZON - dy), (int16_t)(2 * hw + 1), c);
    }

    float phase = (float)(frame % 30) / 30.0f;
    for (int k = 1; k < 24; k++) {
        float z = (float)k - phase;
        if (z < 1.0f)
            continue;
        int y = HORIZON + (int)(150.0f / z);
        fb_hline(fb, 0, (int16_t)y, 640, z < 4 ? C_MAGENTA : z < 10 ? C_VIOLET : C_NAVY);
    }
    fb_hline(fb, 0, HORIZON, 640, C_PINK);
    for (int k = -16; k <= 16; k++)
        fb_line(fb, (int16_t)(320 + k * 4), HORIZON + 2, (int16_t)(320 + k * 120), 479, C_MAGENTA);
}

static void draw_solid(Framebuffer *fb)
{
    s.rot_x += s.spin_x;
    s.rot_y += s.spin_y;
    s.spin_x += (0.007f - s.spin_x) * 0.02f;   // back to the idle spin after a drag
    s.spin_y += (0.013f - s.spin_y) * 0.02f;
    float sx = sinf(s.rot_x), cx = cosf(s.rot_x), sy = sinf(s.rot_y), cy = cosf(s.rot_y);
    static int16_t px[MAX_V], py[MAX_V];
    static float pz[MAX_V];
    for (int i = 0; i < s.n_v; i++) {
        float x = s.v[i][0], y = s.v[i][1], z = s.v[i][2];
        float x1 = x * cy + z * sy, z1 = -x * sy + z * cy;
        float y2 = y * cx - z1 * sx, z2 = y * sx + z1 * cx;
        float persp = 4.0f / (4.0f + z2);
        px[i] = (int16_t)(320 + x1 * s.zoom * persp);
        py[i] = (int16_t)(200 + y2 * s.zoom * persp);
        pz[i] = z2;
    }
    static const uint8_t depth_colors[] = { C_BLUE, C_SKY, C_CYAN, C_WHITE };
    for (int pass = 0; pass < 4; pass++)
        for (int e = 0; e < s.n_e; e++) {
            int a = s.edges[e][0], b = s.edges[e][1];
            float z = (pz[a] + pz[b]) * 0.5f;
            int bucket = z > 0.5f ? 0 : z > 0.0f ? 1 : z > -0.6f ? 2 : 3;
            if (bucket != pass)
                continue;
            fb_line(fb, px[a], py[a], px[b], py[b], depth_colors[pass]);
            if (pass >= 2)
                fb_line(fb, (int16_t)(px[a] + 1), py[a], (int16_t)(px[b] + 1), py[b],
                        depth_colors[pass]);
        }
    if (s.n_v <= 12)
        for (int i = 0; i < s.n_v; i++)
            if (pz[i] < 0)
                fb_fill_rect(fb, (int16_t)(px[i] - 2), (int16_t)(py[i] - 2), 5, 5, C_YELLOW);
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)full;
    if (frame == 0)
        reset();
    fb_clear(fb, C_BLACK);
    draw_scenery(fb, frame);
    draw_solid(fb);
    char title[64];
    snprintf(title, sizeof title, " 3D WIREFRAME │ %s │ %d edges ", shape_names[s.shape],
             s.n_e);
    gfx_text_bg(fb, 6, 6, gfx_ibm(), C_YELLOW, C_BLACK, title);
    gfx_text_bg(fb, 6, 24, gfx_fortuna(), C_WHITE, C_BLACK,
                " drag: spin   wheel: zoom   right click / N: next solid ");
}

static void input(const InputEvent *ev)
{
    if (ev->type == INPUT_KEY) {
        if (ev->pressed && ev->hid == KEY_N)
            build((s.shape + 1) % SHAPES);
    } else if (ev->type == INPUT_MOUSE_MOTION) {
        if (ev->buttons & (1 << INPUT_BUTTON_LEFT)) {
            s.spin_y += (float)ev->dx * 0.003f;
            s.spin_x -= (float)ev->dy * 0.003f;
        }
    } else if (ev->pressed) {
        if (ev->button == INPUT_BUTTON_RIGHT)
            build((s.shape + 1) % SHAPES);
        else if (ev->button == INPUT_BUTTON_WHEEL_UP)
            s.zoom = fminf(s.zoom + 12, 280);
        else if (ev->button == INPUT_BUTTON_WHEEL_DOWN)
            s.zoom = fmaxf(s.zoom - 12, 60);
    }
}

const DemoPage page_solids = { "Solids", FB_RES_640X480, true, draw, input };
