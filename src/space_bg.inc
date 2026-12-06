// CyberApe -- the space scene behind the ape. Included into theme.cpp and
// called from drawStarfield(), which it replaces.
//
// Stateless: every star and every ship's position is a function of `now`, so
// there is nothing to initialise, nothing to leak between screens, and two
// calls at the same time draw the same frame.
//
//   * three parallax layers of stars drifting left, the near ones twinkling
//   * a ringed planet top-left and a small moon bottom-right, kept to the
//     corners so they never sit behind his helmet
//   * on a 24 s loop: a rocket climbing across, a flying saucer gliding the
//     other way, a little fighter zipping past, and the odd shooting star

namespace SpaceBg {

static inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static constexpr uint16_t c565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// A point in a ship's own frame, rotated by (ca, sa) and placed at (ox, oy).
struct Xf {
    float ox, oy, ca, sa, k;
    int x(float u, float v) const { return (int)lroundf(ox + (u * ca - v * sa) * k); }
    int y(float u, float v) const { return (int)lroundf(oy + (u * sa + v * ca) * k); }
};
static void tri(TFT_eSPI& t, const Xf& f, float u0, float v0, float u1, float v1, float u2, float v2, uint16_t c) {
    t.fillTriangle(f.x(u0, v0), f.y(u0, v0), f.x(u1, v1), f.y(u1, v1), f.x(u2, v2), f.y(u2, v2), c);
}
static void quad(TFT_eSPI& t, const Xf& f, float u0, float v0, float u1, float v1,
                 float u2, float v2, float u3, float v3, uint16_t c) {
    tri(t, f, u0, v0, u1, v1, u2, v2, c);
    tri(t, f, u0, v0, u2, v2, u3, v3, c);
}

static void stars(TFT_eSPI& t, uint32_t now, int W, int y0, int H) {
    struct Layer { uint8_t n; float speed; uint16_t col; uint8_t size; };
    static const Layer L[3] = {
        { 42, 0.0040f, c565(0x49, 0x49, 0x55), 1 },
        { 24, 0.0110f, c565(0x92, 0x92, 0xaa), 1 },
        { 10, 0.0260f, 0xFFFF,                 2 },
    };
    for (uint8_t l = 0; l < 3; l++) {
        for (uint8_t i = 0; i < L[l].n; i++) {
            const uint32_t h = hash32(i * 2654435761U + l * 97U + 11U);
            const float bx = (float)(h % (uint32_t)W);
            const int y = y0 + (int)((h >> 12) % (uint32_t)H);
            int x = (int)(bx - (float)now * L[l].speed) % W;
            if (x < 0) x += W;
            uint16_t c = L[l].col;
            if (l == 2) {
                // Twinkle: a slow per-star pulse, and a cross on the bright beat.
                const uint32_t ph = (now / 90 + (h >> 20)) % 40;
                if (ph < 3) { t.drawFastHLine(x - 2, y, 5, c); t.drawFastVLine(x, y - 2, 5, c); continue; }
                if (ph > 30) c = L[1].col;
            }
            if (L[l].size > 1) t.fillRect(x, y, 2, 2, c);
            else t.drawPixel(x, y, c);
        }
    }
}

static void planet(TFT_eSPI& t, int cx, int cy, int r, uint32_t now) {
    const uint16_t BODY = c565(0xdb, 0x6d, 0x00), LIT = c565(0xff, 0xb6, 0x55),
                   DARK = c565(0x92, 0x24, 0x00), RING = c565(0xdb, 0xb6, 0xaa);
    // Back half of the ring, then the planet, then the front half over it.
    t.drawEllipse(cx, cy, r * 2, r / 3, c565(0x6d, 0x49, 0x55));
    t.fillCircle(cx, cy, r, BODY);
    t.fillCircle(cx + r / 3, cy + r / 3, (r * 3) / 4, DARK);
    t.fillCircle(cx - r / 5, cy - r / 5, (r * 3) / 4, BODY);
    t.fillCircle(cx - r / 3, cy - r / 3, r / 3, LIT);
    // Bands that drift as it turns.
    const int band = (int)((now / 700) % (uint32_t)(r));
    t.drawFastHLine(cx - r + 3, cy - r / 3 + band / 4, 2 * r - 6, DARK);
    for (int dx = -r * 2; dx <= r * 2; dx++) {
        const float f = (float)dx / (float)(r * 2);
        const int dy = (int)lroundf(sqrtf(fmaxf(0.0f, 1.0f - f * f)) * (r / 3));
        t.drawPixel(cx + dx, cy + dy, RING);
        if (abs(dx) > r) t.drawPixel(cx + dx, cy - dy, RING);
    }
}

static void moon(TFT_eSPI& t, int cx, int cy, int r) {
    t.fillCircle(cx, cy, r, c565(0x92, 0x92, 0xaa));
    t.fillCircle(cx + r / 3, cy - r / 4, r, 0x0000);      // crescent shadow
    t.fillCircle(cx - r / 2, cy + r / 4, 1, c565(0x6d, 0x6d, 0x55));
}

static void rocket(TFT_eSPI& t, float x, float y, float ang, float k, uint32_t now) {
    const Xf f{ x, y, cosf(ang), sinf(ang), k };
    const uint16_t HULL = 0xFFFF, SHADE = c565(0xb6, 0xb6, 0xaa), NOSE = c565(0xff, 0x24, 0x00),
                   WIN = c565(0x00, 0xdb, 0xff), FIN = c565(0xdb, 0x24, 0x00);
    // Flame first, flickering, out of the tail (-u direction).
    const float fl = 7.0f + (float)((now / 60) % 3) * 2.0f;
    tri(t, f, -8, -3, -8, 3, -8 - fl, 0, c565(0xff, 0x92, 0x00));
    tri(t, f, -8, -1.6f, -8, 1.6f, -8 - fl * 0.6f, 0, c565(0xff, 0xff, 0x55));
    // Fins.
    tri(t, f, -8, -3, -3, -3, -9, -7, FIN);
    tri(t, f, -8, 3, -3, 3, -9, 7, FIN);
    // Hull, nose, window.
    quad(t, f, -8, -3, 6, -3, 6, 3, -8, 3, HULL);
    quad(t, f, -8, 1, 6, 1, 6, 3, -8, 3, SHADE);
    tri(t, f, 6, -3, 6, 3, 12, 0, NOSE);
    t.fillCircle(f.x(1, 0), f.y(1, 0), (int)fmaxf(1.0f, 1.6f * k), WIN);
}

static void saucer(TFT_eSPI& t, int x, int y, float k, uint32_t now) {
    const int w = (int)(15 * k), h = (int)(4 * k);
    t.fillEllipse(x, y - h, (int)(6 * k), (int)(5 * k), c565(0x00, 0xb6, 0xaa));       // dome
    t.fillEllipse(x - (int)(2 * k), y - h - (int)(2 * k), (int)(2 * k), (int)(1.5f * k), 0xFFFF);
    t.fillEllipse(x, y, w, h, c565(0xb6, 0xb6, 0xaa));                                 // hull
    t.fillEllipse(x, y + h / 2, w - 2, h / 2, c565(0x6d, 0x6d, 0x55));
    for (int i = -2; i <= 2; i++) {                                                     // running lights
        const bool on = ((now / 150 + i + 5) % 5) == 0;
        t.fillRect(x + i * (int)(5 * k) - 1, y, 2, 2, on ? c565(0xff, 0xff, 0x00) : c565(0xff, 0x24, 0x00));
    }
}

static void fighter(TFT_eSPI& t, float x, float y, float k, uint32_t now) {
    const Xf f{ x, y, 1.0f, 0.0f, k };
    const uint16_t HULL = c565(0x92, 0x92, 0xaa), EDGE = c565(0x00, 0xff, 0xaa);
    tri(t, f, -6, 0, -12 - (float)((now / 50) % 3) * 2, -1.5f, -12 - (float)((now / 50) % 3) * 2, 1.5f,
        c565(0x00, 0xdb, 0xff));                                                        // engine glow
    tri(t, f, 10, 0, -6, -6, -6, 6, HULL);
    tri(t, f, 10, 0, -2, -1.5f, -2, 1.5f, EDGE);
    tri(t, f, -6, -6, -2, -2, -8, -8, EDGE);
    tri(t, f, -6, 6, -2, 2, -8, 8, EDGE);
}

void draw(TFT_eSPI& t, uint32_t now, int yStart, int yEnd) {
    const int W = t.width(), H = yEnd - yStart;
    if (H <= 4) return;
    t.fillRect(0, yStart, W, H, 0x0000);
    stars(t, now, W, yStart, H);

    // Corners only: he stands in the middle third.
    planet(t, W / 8, yStart + H / 4, H / 9 > 8 ? H / 9 : 8, now);
    moon(t, W - W / 9, yEnd - H / 4, H / 16 > 4 ? H / 16 : 4);

    const float k = (float)H / 150.0f;     // ship size follows the band
    const uint32_t cyc = now % 24000;

    // 0-6 s: rocket climbs from bottom-left to top-right.
    if (cyc < 6000) {
        const float p = (float)cyc / 6000.0f;
        const float x = -20.0f + p * (W + 40.0f);
        const float y = yEnd - 10.0f - p * (H * 0.75f);
        rocket(t, x, y, -0.55f, 1.3f * k, now);
    }
    // 8-15 s: saucer glides right to left, bobbing.
    if (cyc >= 8000 && cyc < 15000) {
        const float p = (float)(cyc - 8000) / 7000.0f;
        const int x = (int)(W + 25.0f - p * (W + 50.0f));
        const int y = yStart + (int)(H * 0.22f + sinf(p * 12.0f) * 5.0f * k);
        saucer(t, x, y, 1.1f * k, now);
    }
    // 17-19 s: fighter zips low, left to right.
    if (cyc >= 17000 && cyc < 19000) {
        const float p = (float)(cyc - 17000) / 2000.0f;
        fighter(t, -20.0f + p * (W + 40.0f), yStart + H * 0.62f, 1.2f * k, now);
    }
    // A shooting star now and then, at a hashed spot.
    {
        const uint32_t slot = now / 5000, ph = now % 5000;
        if ((hash32(slot) & 3u) == 0 && ph < 500) {
            const uint32_t h = hash32(slot * 7 + 3);
            const int sx = (int)(h % (uint32_t)W), sy = yStart + (int)((h >> 10) % (uint32_t)(H / 2));
            const int d = (int)(ph / 6);
            for (int i = 0; i < 12; i++)
                t.drawPixel(sx + d - i * 2, sy + (d - i * 2) / 2, i < 3 ? 0xFFFF : c565(0x92, 0x92, 0xaa));
        }
    }
}

}  // namespace SpaceBg
