// CyberApe -- the gorilla. Included into squachy.cpp just above drawBody(),
// which hands every frame straight to drawApe().
//
// Drawn from primitives every frame (no bitmaps): tapered limbs with a
// two-bone elbow, cel-shaded fur in a five-step charcoal->silver ramp chosen
// to land exactly on the 8-bit (RGB332) frame's levels, leathery skin on the
// face and chest, jagged fur tufts on the outlines, and a glass helmet.
//
// Coordinates are design units: x is 0 at his centre line, y is 0 at the top
// of his crest. One unit is `sc` pixels.

// An Ink is one colour or a 50/50 checkerboard of two: low half and high
// half of a uint32_t. The frame is 8-bit (RGB332), which has no neutral dark
// greys at all -- every one is tinted blue, olive or purple. Two tinted
// neighbours checkered together read as the neutral grey between them on a
// 2.8" panel, which is what gives him real charcoal fur and black leather.
typedef uint32_t Ink;
static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
static constexpr Ink solid(uint16_t c) { return (Ink)c | ((Ink)c << 16); }
static constexpr Ink dith(uint16_t a, uint16_t b) { return (Ink)a | ((Ink)b << 16); }

namespace ApeArt {
    constexpr uint16_t OUT   = 0x0000;
    // Fur: near-black -> charcoal -> grey -> silver. Each pair averages
    // to (nearly) neutral: the blue channel's mean matches red/green.
    constexpr Ink FUR_D = dith(rgb(0x24,0x24,0x00), rgb(0x24,0x24,0x55));   // ~#24242a
    constexpr Ink FUR_M = dith(rgb(0x49,0x49,0x55), rgb(0x24,0x24,0x00));   // ~#37372a
    constexpr Ink FUR_L = dith(rgb(0x49,0x49,0x55), rgb(0x6d,0x6d,0x55));   // ~#5b5b55
    constexpr Ink SILV  = dith(rgb(0x6d,0x6d,0x55), rgb(0x92,0x92,0xaa));   // ~#808080
    constexpr Ink SILV2 = dith(rgb(0x92,0x92,0xaa), rgb(0xb6,0xb6,0xaa));   // ~#a4a4aa
    // Skin: black leather, darker than the fur, with a cool sheen.
    constexpr Ink SKN_D = dith(rgb(0x00,0x00,0x00), rgb(0x24,0x24,0x55));   // ~#12122a
    constexpr Ink SKN_M = FUR_D;
    constexpr Ink SKN_L = dith(rgb(0x24,0x24,0x55), rgb(0x49,0x49,0x55));   // ~#373755
    // Face.
    constexpr uint16_t AMBER = rgb(0xff,0xb6,0x00);
    constexpr uint16_t REDE  = rgb(0xff,0x00,0x00);
    constexpr uint16_t TEETH = rgb(0xdb,0xdb,0xaa);
    constexpr Ink GUM   = solid(rgb(0x49,0x00,0x00));
    constexpr Ink TONG  = solid(rgb(0xb6,0x24,0x55));
    constexpr Ink TEETHI= solid(rgb(0xdb,0xdb,0xaa));
    constexpr Ink OUTI  = solid(0x0000);
    // Helmet.
    constexpr uint16_t STEEL = rgb(0xdb,0xdb,0xff);
    constexpr uint16_t STEELD= rgb(0x49,0x49,0x55);
    constexpr uint16_t SILVC = rgb(0x92,0x92,0xaa);
    constexpr uint16_t CYANL = 0x07FF;
}

struct ApeCtx {
    TFT_eSPI* t; float cx, oy, sc;
    int X(float v) const { return (int)lroundf(cx + v * sc); }
    int Y(float v) const { return (int)lroundf(oy + v * sc); }
    int R(float v) const { int r = (int)lroundf(v * sc); return r < 1 ? 1 : r; }
};

static void inkH(const ApeCtx& a, int x0, int x1, int y, Ink ink) {
    if (x1 < x0) return;
    const uint16_t c0 = (uint16_t)ink, c1 = (uint16_t)(ink >> 16);
    if (c0 == c1) { a.t->drawFastHLine(x0, y, x1 - x0 + 1, c0); return; }
    for (int x = x0; x <= x1; x++) a.t->drawPixel(x, y, ((x + y) & 1) ? c1 : c0);
}

// Tapered capsule from (x0,y0) radius r0 to (x1,y1) radius r1, in design
// units; grow is extra pixels all round (the outline pass).
static void apeCapsule(const ApeCtx& a, float x0, float y0, float x1, float y1,
                       float r0, float r1, Ink ink, float grow = 0.0f) {
    const float ax = a.cx + x0 * a.sc, ay = a.oy + y0 * a.sc;
    const float bx = a.cx + x1 * a.sc, by = a.oy + y1 * a.sc;
    const float ra = r0 * a.sc + grow, rb = r1 * a.sc + grow;
    const float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    const float rm = ra > rb ? ra : rb;
    const int yA = (int)floorf(fminf(ay, by) - rm), yB = (int)ceilf(fmaxf(ay, by) + rm);
    const int xA = (int)floorf(fminf(ax, bx) - rm), xB = (int)ceilf(fmaxf(ax, bx) + rm);
    for (int y = yA; y <= yB; y++) {
        int run = -1;
        for (int x = xA; x <= xB + 1; x++) {
            bool in = false;
            if (x <= xB) {
                float t = l2 > 0.0001f ? ((x - ax) * dx + (y - ay) * dy) / l2 : 0.0f;
                t = t < 0 ? 0 : (t > 1 ? 1 : t);
                const float px = ax + dx * t - x, py = ay + dy * t - y;
                const float r = ra + (rb - ra) * t;
                in = px * px + py * py <= r * r;
            }
            if (in && run < 0) run = x;
            else if (!in && run >= 0) { inkH(a, run, x - 1, y, ink); run = -1; }
        }
    }
}

static void apeEllipse(const ApeCtx& a, float x, float y, float rx, float ry, Ink ink, float grow = 0.0f) {
    const float cx = a.cx + x * a.sc, cy = a.oy + y * a.sc;
    const float w = rx * a.sc + grow, h = ry * a.sc + grow;
    if (w < 0.5f || h < 0.5f) return;
    const int y0 = (int)ceilf(cy - h), y1 = (int)floorf(cy + h);
    for (int yy = y0; yy <= y1; yy++) {
        const float f = (yy - cy) / h;
        const float hw = w * sqrtf(fmaxf(0.0f, 1.0f - f * f));
        inkH(a, (int)lroundf(cx - hw), (int)lroundf(cx + hw), yy, ink);
    }
}

// A fur tuft: a small spike pointing along (nx,ny) from a point on an edge.
static void apeTuft(const ApeCtx& a, float x, float y, float nx, float ny, float size, Ink ink) {
    const uint16_t col = (uint16_t)ink;
    const float tx = -ny, ty = nx;
    const int x0 = a.X(x + tx * size * 0.6f), y0 = a.Y(y + ty * size * 0.6f);
    const int x1 = a.X(x - tx * size * 0.6f), y1 = a.Y(y - ty * size * 0.6f);
    const int x2 = a.X(x + nx * size + tx * size * 0.3f), y2 = a.Y(y + ny * size + ty * size * 0.3f);
    a.t->fillTriangle(x0 - 1, y0, x1 - 1, y1, x2 - 1, y2, ApeArt::OUT);
    a.t->fillTriangle(x0 + 1, y0, x1 + 1, y1, x2 + 1, y2, ApeArt::OUT);
    a.t->fillTriangle(x0, y0 - 1, x1, y1 - 1, x2, y2 - 1, ApeArt::OUT);
    a.t->fillTriangle(x0, y0, x1, y1, x2, y2, col);
}

// Two-bone arm: shoulder (sx,sy) to fist (fx,fy), elbow bent outward (side).
static void apeArmSolve(float sx, float sy, float fx, float fy, float side,
                        float& ex, float& ey, bool down = false) {
    const float LU = 15.0f, LF = 15.0f;
    float dx = fx - sx, dy = fy - sy;
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 0.01f) d = 0.01f;
    if (d > LU + LF - 0.1f) { const float k = (LU + LF - 0.1f) / d; dx *= k; dy *= k; d = LU + LF - 0.1f; }
    const float aa = (LU * LU - LF * LF + d * d) / (2.0f * d);
    const float h = sqrtf(fmaxf(LU * LU - aa * aa, 0.0f));
    const float ux = dx / d, uy = dy / d;
    // Perpendicular; pick the one that points away from the body (side).
    float px = -uy, py = ux;
    if (down ? (py < 0) : (px * side < 0)) { px = -px; py = -py; }
    ex = sx + ux * aa + px * h;
    ey = sy + uy * aa + py * h;
}

static void apeArm(const ApeCtx& a, float side, float sx, float sy, float fx, float fy, bool down = false) {
    using namespace ApeArt;
    float ex, ey;
    apeArmSolve(sx, sy, fx, fy, side, ex, ey, down);
    // Outline pass, then fill, then a lit edge.
    apeCapsule(a, sx, sy, ex, ey, 7.0f, 5.2f, OUTI, 1.5f);
    apeCapsule(a, ex, ey, fx, fy, 5.6f, 6.6f, OUTI, 1.5f);
    apeEllipse(a, fx, fy, 6.6f, 6.0f, solid(OUT), 1.5f);
    apeCapsule(a, sx, sy, ex, ey, 7.0f, 5.2f, FUR_M);
    apeCapsule(a, ex, ey, fx, fy, 5.6f, 6.6f, FUR_M);
    // Lit side: the upper-left of each segment.
    apeCapsule(a, sx - 1.6f, sy - 1.6f, ex - 1.4f, ey - 1.2f, 3.6f, 2.4f, FUR_L);
    apeCapsule(a, ex - 1.2f, ey - 1.2f, fx - 1.6f, fy - 1.6f, 2.4f, 3.0f, FUR_L);
    apeCapsule(a, sx - 2.2f, sy - 2.4f, ex - 2.0f, ey - 1.8f, 1.6f, 1.0f, SILV);
    // Forearm shadow side.
    apeCapsule(a, ex + 1.6f, ey + 1.6f, fx + 1.8f, fy + 1.6f, 2.2f, 2.8f, FUR_D);
    // Fur tufts on the outside of the forearm.
    const float mx = (ex + fx) * 0.5f, my = (ey + fy) * 0.5f;
    apeTuft(a, mx + side * 5.0f, my, side, 0.15f, 2.6f, FUR_M);
    apeTuft(a, ex + side * 4.8f, ey + 0.5f, side, 0.3f, 2.4f, FUR_M);
    // Fist: leathery knuckles.
    apeEllipse(a, fx, fy, 6.6f, 6.0f, FUR_M);
    apeEllipse(a, fx, fy + 1.6f, 5.0f, 3.6f, SKN_D);
    for (int k = -1; k <= 1; k++) {
        apeEllipse(a, fx + k * 2.8f, fy + 0.6f, 1.4f, 1.1f, SKN_M);
        a.t->drawPixel(a.X(fx + k * 2.8f - 0.5f), a.Y(fy + 0.1f), (uint16_t)SKN_L);
    }
    a.t->drawFastHLine(a.X(fx - 4.2f), a.Y(fy + 2.8f), a.R(8.4f), OUT);
}

enum class ApeFace : uint8_t { STERN, WIDE, ROAR, SQUINT, DISGUST, SLEEP };

static void apeFace(const ApeCtx& a, ApeFace f, uint32_t now, float lookX, float lookY, bool blink) {
    using namespace ApeArt;
    TFT_eSPI& t = *a.t;
    // Face mask (bare skin), muzzle and cheeks.
    apeEllipse(a, 0, 15.5f, 9.6f, 8.6f, SKN_D);
    apeEllipse(a, 0, 21.0f, 8.0f, 4.8f, SKN_D);
    apeEllipse(a, -1.5f, 19.5f, 5.0f, 2.0f, SKN_M);   // lit muzzle top
    // Brow ridge: a heavy shelf. Angry faces drop it into a V.
    const bool angry = (f == ApeFace::ROAR || f == ApeFace::STERN || f == ApeFace::DISGUST);
    const float drop = (f == ApeFace::ROAR) ? 2.4f : angry ? 1.3f : (f == ApeFace::WIDE ? -1.2f : 0.0f);
    apeCapsule(a, -9.5f, 9.0f, -1.2f, 9.5f + drop, 2.6f, 2.2f, SKN_D);
    apeCapsule(a,  9.5f, 9.0f,  1.2f, 9.5f + drop, 2.6f, 2.2f, SKN_D);
    apeCapsule(a, -9.0f, 8.0f, -2.0f, 8.4f + drop, 1.0f, 0.8f, SKN_L);  // shine on the brow
    apeCapsule(a,  9.0f, 8.0f,  2.0f, 8.4f + drop, 0.8f, 0.6f, SKN_M);
    // Eyes, deep under the brow.
    const float ey = 12.2f + drop * 0.35f;
    for (int s = -1; s <= 1; s += 2) {
        const float ex = s * 4.3f;
        if (blink || f == ApeFace::SLEEP) {
            t.drawFastHLine(a.X(ex - 2.0f), a.Y(ey), a.R(4.0f), OUT);
            continue;
        }
        if (f == ApeFace::WIDE) {
            apeEllipse(a, ex, ey, 2.4f, 2.4f, solid(TEETH));
            apeEllipse(a, ex + lookX, ey + lookY, 1.2f, 1.2f, solid(OUT));
        } else if (f == ApeFace::SQUINT && s < 0) {
            t.drawFastHLine(a.X(ex - 2.2f), a.Y(ey), a.R(4.4f), OUT);
            t.drawPixel(a.X(ex), a.Y(ey), AMBER);
        } else {
            apeEllipse(a, ex, ey, 2.3f, 1.4f, solid(OUT));
            const uint16_t ic = (f == ApeFace::ROAR) ? REDE : AMBER;
            apeEllipse(a, ex + lookX * 0.6f, ey, 1.1f, 1.0f, solid(ic));
            t.drawPixel(a.X(ex + lookX * 0.6f - 0.4f), a.Y(ey - 0.4f), TEETH);   // catchlight
        }
    }
    // Nose: broad, flat, flared.
    apeEllipse(a, 0, 16.6f, 4.4f, 2.6f, SKN_M);
    apeEllipse(a, 0, 15.6f, 2.2f, 1.0f, SKN_L);
    apeEllipse(a, -1.8f, 17.4f, 1.3f, 0.9f, solid(OUT));
    apeEllipse(a,  1.8f, 17.4f, 1.3f, 0.9f, solid(OUT));
    // Mouth.
    switch (f) {
        case ApeFace::ROAR: {
            const float open = 3.6f + (((now / 170) & 1u) ? 0.8f : 0.0f);
            apeEllipse(a, 0, 21.6f, 6.0f, open, solid(OUT));
            apeEllipse(a, 0, 21.6f + open * 0.45f, 4.0f, open * 0.45f, GUM);
            apeEllipse(a, 0, 22.0f + open * 0.55f, 2.8f, 1.0f, TONG);
            // Fangs, top and bottom.
            for (int s = -1; s <= 1; s += 2) {
                t.fillTriangle(a.X(s * 4.6f), a.Y(21.6f - open + 0.6f), a.X(s * 2.6f), a.Y(21.6f - open + 0.6f),
                               a.X(s * 3.6f), a.Y(21.6f - open + 3.4f), TEETH);
                t.fillTriangle(a.X(s * 4.0f), a.Y(21.6f + open - 0.4f), a.X(s * 2.2f), a.Y(21.6f + open - 0.4f),
                               a.X(s * 3.1f), a.Y(21.6f + open - 2.6f), TEETH);
            }
            t.drawFastHLine(a.X(-2.0f), a.Y(21.6f - open + 0.8f), a.R(4.0f), TEETH);
            break;
        }
        case ApeFace::WIDE:
            apeEllipse(a, 0, 22.0f, 3.0f, 2.6f, solid(OUT));
            apeEllipse(a, 0, 23.0f, 1.8f, 1.0f, GUM);
            break;
        case ApeFace::SQUINT:
            t.drawLine(a.X(-4.0f), a.Y(22.0f), a.X(4.0f), a.Y(21.0f), OUT);
            t.drawLine(a.X(-4.0f), a.Y(22.0f) + 1, a.X(4.0f), a.Y(21.0f) + 1, OUT);
            break;
        case ApeFace::DISGUST:
            t.drawLine(a.X(-4.5f), a.Y(22.6f), a.X(0), a.Y(21.4f), OUT);
            t.drawLine(a.X(0), a.Y(21.4f), a.X(4.5f), a.Y(22.6f), OUT);
            break;
        case ApeFace::SLEEP:
            apeEllipse(a, 0, 22.0f, 1.6f, 1.2f, solid(OUT));
            break;
        case ApeFace::STERN:
        default: {
            // A flat, heavy mouth, corners pulled down; the lower fangs just
            // showing at the corners.
            const int y = a.Y(21.8f);
            t.fillRect(a.X(-4.6f), y, a.R(9.2f), a.R(0.9f) + 1, OUT);
            t.drawLine(a.X(-4.6f), y, a.X(-5.8f), y + a.R(1.4f), OUT);
            t.drawLine(a.X(4.6f), y, a.X(5.8f), y + a.R(1.4f), OUT);
            t.fillTriangle(a.X(-3.6f), y, a.X(-2.4f), y, a.X(-3.0f), y - a.R(1.4f), TEETH);
            t.fillTriangle(a.X(3.6f), y, a.X(2.4f), y, a.X(3.0f), y - a.R(1.4f), TEETH);
            break;
        }
    }
}

static void apeHelmet(const ApeCtx& a, uint32_t now) {
    using namespace ApeArt;
    TFT_eSPI& t = *a.t;
    const int cx = a.X(0), cy = a.Y(13.0f), r = a.R(17.5f);
    // Glare arc, upper left, drifting slowly.
    const float d  = sinf((float)(now % 16000) / 16000.0f * 6.2831853f) * 0.15f;
    const float a0 = 3.14159265f * (1.08f + d), a1 = 3.14159265f * (1.42f + d);
    const float ar = (float)r - a.sc * 2.6f;
    int px = cx + (int)(cosf(a0) * ar), py = cy + (int)(sinf(a0) * ar);
    for (uint8_t i = 1; i <= 8; i++) {
        const float an = a0 + (a1 - a0) * (float)i / 8.0f;
        const int nx = cx + (int)(cosf(an) * ar), ny = cy + (int)(sinf(an) * ar);
        t.drawLine(px, py, nx, ny, Theme::WHITE); t.drawLine(px + 1, py, nx + 1, ny, Theme::WHITE);
        px = nx; py = ny;
    }
    t.fillCircle(cx + (r * 50) / 100, cy + (r * 52) / 100, a.R(0.7f), Theme::WHITE);
    // Rim: thick steel ring with a dark inner line.
    for (int k = 0; k < 3; k++) t.drawCircle(cx, cy, r - k, STEEL);
    t.drawCircle(cx, cy, r - 3, STEELD);
    t.drawCircle(cx, cy, r + 1, OUT);
    // Neck collar on the traps.
    const int cw = a.R(24.0f), ch = a.R(3.6f);
    const int colY = a.Y(28.2f);
    t.fillRoundRect(cx - cw / 2 - 1, colY - 1, cw + 2, ch + 2, ch / 2 + 1, OUT);
    t.fillRoundRect(cx - cw / 2, colY, cw, ch, ch / 2, SILVC);
    t.drawFastHLine(cx - cw / 2 + ch / 2, colY, cw - ch, STEEL);
    const bool tick = ((now / 600) & 1u) != 0;
    t.fillRect(cx - a.R(6.0f), colY + ch / 3, a.R(1.4f), a.R(1.4f), tick ? CYANL : (uint16_t)0x0410);
    t.fillRect(cx + a.R(4.6f), colY + ch / 3, a.R(1.4f), a.R(1.4f), tick ? (uint16_t)0x0410 : CYANL);
}

// The whole ape. (cx, hy) is where the old body put the top of its head.
static void drawApe(TFT_eSPI& t, int cx, int hy, uint32_t now, Mood m, float scale) {
    using namespace ApeArt;
    ApeCtx a{ &t, (float)cx, (float)hy - 6.0f * scale * 0.92f, scale * 0.92f };

    // ---- what he is doing ----
    const bool shocked = (m == Mood::SHOCKED);
    const ReactPose pose = shocked ? curReactPose() : ReactPose::STARTLED;
    const float breath = sinf((float)(now % 3200) / 3200.0f * 6.2831853f) * 0.6f;
    const float shake  = shocked ? sinf((float)(now % 140) / 140.0f * 6.2831853f) * 0.9f : 0.0f;
    const bool  beatL  = ((now / 170) & 1u) == 0;

    // Fists (left = -x, right = +x) and which arms cross in front of the face.
    float lfx = -31.0f, lfy = 58.0f + breath, rfx = 31.0f, rfy = 58.0f + breath;
    bool lFront = false, rFront = false;
    ApeFace face = ApeFace::STERN;
    float lookX = 0, lookY = 0;
    float bodyDy = breath * 0.4f;

    if (shocked) {
        face = ApeFace::WIDE;
        switch (pose) {
            case ReactPose::HANDS_UP:
                lfx = -30 + shake; lfy = -2; rfx = 30 + shake; rfy = -2; break;
            case ReactPose::COVER_FACE:
                lfx = 6; lfy = 12; rfx = -6; rfy = 13; lFront = rFront = true; break;
            case ReactPose::POINT_SHADES:      // META: knuckles to his temple, "I see you"
                rfx = 18; rfy = 9; rFront = true; face = ApeFace::SQUINT; break;
            case ReactPose::DISGUST:           // fist under his nose, mouth only
                rfx = 2; rfy = 27; rFront = true; face = ApeFace::DISGUST; break;
            case ReactPose::LOOK_UP:           // hand flat over his brow, scanning the sky
                rfx = 7; rfy = -2; rFront = true; lookY = -1.0f; break;
            case ReactPose::LOOK_AROUND:
                lfx = -21; lfy = 47; rfx = 21; rfy = 47;
                lookX = sinf((float)(now % 900) / 900.0f * 6.2831853f) * 1.1f; break;
            case ReactPose::POCKET_PAT: {
                const float pp = sinf((float)(now % 360) / 360.0f * 6.2831853f) * 2.5f;
                lfx = -21; lfy = 48 + pp; rfx = 21; rfy = 48 - pp;
                lookX = sinf((float)(now % 900) / 900.0f * 6.2831853f) * 1.1f; break;
            }
            case ReactPose::CHEST_BEAT:
                face = ApeFace::ROAR;
                if (beatL) { lfx = -8; lfy = 36; rfx = 42; rfy = 24; }
                else       { lfx = -42; lfy = 24; rfx = 8; rfy = 36; }
                bodyDy = beatL ? 0.6f : -0.2f;
                break;
            case ReactPose::POINT_OUT:
                rfx = 47; rfy = 26 + shake * 0.5f; lfx = -21; lfy = 47; face = ApeFace::SQUINT; break;
            case ReactPose::STARTLED:
            default:
                lfx = -42 + shake; lfy = 24; rfx = 42 + shake; rfy = 24; break;
        }
    } else {
        switch (m) {
            case Mood::WAVE: case Mood::HIGHFIVE:
                rfx = 34 + sinf((float)(now % 400) / 400.0f * 6.2831853f) * 5.0f; rfy = -1; break;
            case Mood::DANCE: case Mood::BOUNCE: case Mood::PUMP: case Mood::JUGGLE: {
                const bool up = ((now / 300) & 1u) != 0;
                if (up) { rfx = 30; rfy = -2; } else { lfx = -30; lfy = -2; }
                face = ApeFace::ROAR; break;
            }
            case Mood::SLEEPY: face = ApeFace::SLEEP; bodyDy += 1.0f; break;
            case Mood::WALK: {
                const float sw = sinf((float)(now % 900) / 900.0f * 6.2831853f);
                lfy += sw * 2.0f; rfy -= sw * 2.0f; lfx -= sw * 1.5f; rfx -= sw * 1.5f; break;
            }
            default: break;
        }
    }
    // Blink: a couple of times every few seconds, never on a metronome.
    const uint32_t bc = now % 5300;
    const bool blink = !shocked && (bc < 110 || (bc > 300 && bc < 380 && (now / 5300) % 3 == 0));

    a.oy += bodyDy * a.sc;

    // ---- legs: short, thick, bowed ----
    float wl = 0, wr = 0;
    if (m == Mood::WALK) {
        const float sw = sinf((float)(now % 900) / 900.0f * 6.2831853f);
        wl = sw > 0 ? sw * 2.2f : 0; wr = sw < 0 ? -sw * 2.2f : 0;
    }
    for (int s = -1; s <= 1; s += 2) {
        const float lift = s < 0 ? wl : wr;
        const float kx = s * 14.0f, ky = 56.5f - lift, fx = s * 14.5f, fy = 62.5f - lift;
        apeCapsule(a, s * 9.0f, 50.0f, kx, ky, 7.0f, 5.6f, OUTI, 1.5f);
        apeCapsule(a, kx, ky, fx, fy, 5.6f, 4.6f, OUTI, 1.5f);
        apeEllipse(a, fx + s * 1.5f, fy + 1.6f, 7.4f, 3.0f, solid(OUT), 1.5f);
        apeCapsule(a, s * 9.0f, 50.0f, kx, ky, 7.0f, 5.6f, FUR_M);
        apeCapsule(a, kx, ky, fx, fy, 5.6f, 4.6f, FUR_M);
        apeCapsule(a, s * 9.0f + s * 3.0f, 49.0f, kx + s * 2.5f, ky - 0.5f, 2.4f, 1.8f, s < 0 ? SILV : FUR_L);
        apeEllipse(a, fx + s * 1.5f, fy + 1.6f, 7.4f, 3.0f, SKN_D);
        apeEllipse(a, fx + s * 1.5f, fy + 0.8f, 5.0f, 1.2f, SKN_M);
        if (s < 0) { s_footLx = a.X(fx - 7); s_footLy = a.Y(fy); } else { s_footRx = a.X(fx - 5); s_footRy = a.Y(fy); }
    }

    // ---- torso: traps, chest, belly ----
    apeEllipse(a, 0, 27.0f, 29.0f, 9.0f, solid(OUT), 1.5f);
    apeEllipse(a, 0, 38.0f, 24.0f, 15.0f, solid(OUT), 1.5f);
    apeEllipse(a, 0, 46.0f, 17.0f, 8.0f, solid(OUT), 1.5f);
    apeEllipse(a, 0, 27.0f, 29.0f, 9.0f, FUR_M);
    apeEllipse(a, 0, 38.0f, 24.0f, 15.0f, FUR_M);
    apeEllipse(a, 0, 46.0f, 17.0f, 8.0f, FUR_D);
    // Silverback shine across the top of the traps (lit from the left).
    apeEllipse(a, -13.0f, 23.5f, 12.0f, 3.2f, SILV);
    apeEllipse(a, 13.0f, 23.5f, 11.0f, 2.6f, FUR_L);
    apeEllipse(a, -15.0f, 22.8f, 6.0f, 1.4f, SILV2);
    // Pecs: bare leathery plates.
    for (int s = -1; s <= 1; s += 2) {
        apeEllipse(a, s * 8.6f, 35.5f, 9.0f, 6.4f, solid(OUT), 1.0f);
        apeEllipse(a, s * 8.6f, 35.5f, 9.0f, 6.4f, SKN_D);
        apeEllipse(a, s * 8.6f - 1.5f, 33.6f, 5.6f, 2.2f, s < 0 ? SKN_M : SKN_D);
        apeEllipse(a, s * 8.6f - 3.0f, 32.8f, 2.0f, 0.8f, SKN_L);
    }
    t.drawFastVLine(a.X(0), a.Y(30.5f), a.R(10.5f), OUT);
    // Abs.
    apeEllipse(a, 0, 46.0f, 8.4f, 5.6f, SKN_D);
    t.drawFastVLine(a.X(0), a.Y(41.5f), a.R(9.0f), OUT);
    t.drawFastHLine(a.X(-6.0f), a.Y(44.5f), a.R(12.0f), OUT);
    t.drawFastHLine(a.X(-5.0f), a.Y(48.0f), a.R(10.0f), OUT);
    // Fur tufts on the flanks.
    apeTuft(a, -23.0f, 40.0f, -1.0f, 0.3f, 2.6f, FUR_M);
    apeTuft(a, 23.0f, 40.0f, 1.0f, 0.3f, 2.6f, FUR_M);
    apeTuft(a, -19.0f, 47.0f, -1.0f, 0.5f, 2.2f, FUR_D);
    apeTuft(a, 19.0f, 47.0f, 1.0f, 0.5f, 2.2f, FUR_D);

    // ---- deltoids ----
    for (int s = -1; s <= 1; s += 2) {
        apeEllipse(a, s * 24.0f, 30.0f, 8.6f, 8.0f, solid(OUT), 1.5f);
        apeEllipse(a, s * 24.0f, 30.0f, 8.6f, 8.0f, FUR_M);
        apeEllipse(a, s * 24.0f - 2.0f, 27.6f, 5.0f, 3.6f, s < 0 ? SILV : FUR_L);
        apeEllipse(a, s * 24.0f - 3.0f, 26.6f, 2.0f, 1.2f, s < 0 ? SILV2 : SILV);
        apeTuft(a, s * 31.0f, 27.0f, s * 0.9f, -0.5f, 2.6f, FUR_M);
        apeTuft(a, s * 29.0f, 23.5f, s * 0.6f, -0.9f, 2.4f, FUR_L);
    }

    // ---- arms behind the head (hanging / out) ----
    if (!lFront) apeArm(a, -1, -24.0f, 30.0f, lfx, lfy);
    if (!rFront) apeArm(a, 1, 24.0f, 30.0f, rfx, rfy);

    // ---- head ---- (drawn a touch larger than the body, around its centre)
    const ApeCtx body = a;
    { const float k = 1.12f; a.sc = body.sc * k; a.oy = body.oy + 14.0f * body.sc - 14.0f * a.sc; }
    // Sagittal crest (the peak) and a big skull sunk between the shoulders.
    t.fillTriangle(a.X(-8), a.Y(6), a.X(8), a.Y(6), a.X(0), a.Y(-1.5f), OUT);
    apeEllipse(a, 0, 7.5f, 10.5f, 8.0f, solid(OUT), 1.5f);
    apeEllipse(a, 0, 15.0f, 13.5f, 11.0f, solid(OUT), 1.5f);
    t.fillTriangle(a.X(-7), a.Y(6), a.X(7), a.Y(6), a.X(0), a.Y(0.0f), (uint16_t)FUR_M);
    apeEllipse(a, 0, 7.5f, 10.5f, 8.0f, FUR_M);
    apeEllipse(a, 0, 15.0f, 13.5f, 11.0f, FUR_M);
    apeEllipse(a, -3.5f, 4.5f, 5.5f, 2.6f, FUR_L);          // light on the crest
    apeEllipse(a, -4.5f, 3.6f, 2.4f, 1.0f, SILV);
    // Ears.
    apeEllipse(a, -13.2f, 14.0f, 2.0f, 2.6f, SKN_D);
    apeEllipse(a, 13.2f, 14.0f, 2.0f, 2.6f, SKN_D);
    // Cheek fur.
    apeTuft(a, -13.0f, 19.0f, -0.8f, 0.6f, 2.4f, FUR_M);
    apeTuft(a, 13.0f, 19.0f, 0.8f, 0.6f, 2.4f, FUR_M);
    apeFace(a, face, now, lookX, lookY, blink);

    apeHelmet(a, now);
    const float crownY = a.Y(-4.5f);
    a = body;

    // ---- arms in front of the face (over the glass, as if on it) ----
    // Elbows drop for these, so the forearm comes up from below rather
    // than sweeping across his eyes. COVER_FACE crosses on purpose.
    const bool dn = !(shocked && pose == ReactPose::COVER_FACE);
    if (lFront) apeArm(a, -1, -24.0f, 30.0f, lfx, lfy, dn);
    if (rFront) apeArm(a, 1, 24.0f, 30.0f, rfx, rfy, dn);

    // What the rest of the screen reads about where he is.
    if (!s_cameo) s_lastCrownY = (int)crownY;
    s_armL0x = a.X(-24); s_armL0y = a.Y(30); s_armL1x = a.X(lfx); s_armL1y = a.Y(lfy);
    s_armR0x = a.X(24);  s_armR0y = a.Y(30); s_armR1x = a.X(rfx); s_armR1y = a.Y(rfy);
}
