// CyberApe — the verifiable attack detectors (include/attack_watch.h).
//
// For each one: the attack trips it, and the ordinary things that look a bit
// like the attack do not. A detector other people rely on is only worth
// having if it stays quiet on a busy street.
#include "test_util.h"
#include "attack_watch.h"
#include <string.h>

using namespace AttackWatch;

static void macN(uint8_t* m, uint32_t n, bool localAdmin = true) {
    m[0] = localAdmin ? 0x02 : 0x00; m[1] = 0x11;
    m[2] = (uint8_t)(n >> 24); m[3] = (uint8_t)(n >> 16); m[4] = (uint8_t)(n >> 8); m[5] = (uint8_t)n;
}
// Build an advert: one AD structure of the given type.
static size_t ad(uint8_t* out, uint8_t type, const uint8_t* v, uint8_t n) {
    out[0] = (uint8_t)(n + 1); out[1] = type; memcpy(out + 2, v, n);
    return (size_t)n + 2;
}

int main() {
    suite("Popup payloads are recognised; ordinary adverts are not");
    {
        uint8_t p[40]; size_t n;
        const uint8_t appleProx[] = { 0x4C, 0x00, 0x07, 0x19, 0x01, 0x0E, 0x20 };
        n = ad(p, 0xFF, appleProx, sizeof appleProx);
        ck("Apple Proximity Pairing", classifyPopup(p, n) == PopupKind::APPLE);
        const uint8_t appleNearbyInfo[] = { 0x4C, 0x00, 0x10, 0x05, 0x01 };
        n = ad(p, 0xFF, appleNearbyInfo, sizeof appleNearbyInfo);
        ck("an iPhone's everyday Nearby Info is not a popup", classifyPopup(p, n) == PopupKind::NONE);
        const uint8_t airtag[] = { 0x4C, 0x00, 0x12, 0x19, 0x10 };
        n = ad(p, 0xFF, airtag, sizeof airtag);
        ck("an AirTag's Find My frame is not a popup", classifyPopup(p, n) == PopupKind::NONE);
        const uint8_t swift[] = { 0x06, 0x00, 0x03, 0x00, 0x80 };
        n = ad(p, 0xFF, swift, sizeof swift);
        ck("Microsoft Swift Pair", classifyPopup(p, n) == PopupKind::MICROSOFT);
        const uint8_t msCdp[] = { 0x06, 0x00, 0x01, 0x09, 0x20 };
        n = ad(p, 0xFF, msCdp, sizeof msCdp);
        ck("a Windows PC's ordinary CDP beacon is not", classifyPopup(p, n) == PopupKind::NONE);
        const uint8_t buds[] = { 0x75, 0x00, 0x42, 0x09, 0x81, 0x02, 0x14 };
        n = ad(p, 0xFF, buds, sizeof buds);
        ck("Samsung Buds easy-setup", classifyPopup(p, n) == PopupKind::SAMSUNG);
        const uint8_t galaxy[] = { 0x75, 0x00, 0x42, 0x04, 0x01, 0x01 };
        n = ad(p, 0xFF, galaxy, sizeof galaxy);
        ck("a Galaxy phone's everyday frame is not", classifyPopup(p, n) == PopupKind::NONE);
        const uint8_t fast[] = { 0x2C, 0xFE, 0x00, 0x01, 0x02 };
        n = ad(p, 0x16, fast, sizeof fast);
        ck("Google Fast Pair", classifyPopup(p, n) == PopupKind::GOOGLE);
        ck("empty advert", classifyPopup(p, 0) == PopupKind::NONE);
    }

    suite("BLE spam: a fresh address every 300 ms trips it");
    {
        BleSpamWatch w; uint8_t m[6];
        uint32_t now = 100000; bool tripped = false; int at = -1;
        for (int i = 0; i < 40 && !tripped; i++) {
            macN(m, 1000 + i); now += 300;
            if (w.note(m, PopupKind::APPLE, now)) { tripped = true; at = i; }
        }
        ck("trips", tripped);
        ck("on the twentieth new address", at == 19);
        ck("one announcement", w.takeAnnounce() && !w.takeAnnounce());
        macN(m, 5000); now += 300;
        ck("further spam does not re-trip", !w.note(m, PopupKind::APPLE, now));
        ck("still active", w.isActive(now));
        ck("ends after a quiet minute", !w.isActive(now + 61000));
    }

    suite("BLE spam: real devices never trip it");
    {
        BleSpamWatch w; uint8_t m[6]; uint32_t now = 100000; bool tripped = false;
        // Ten pairs of AirPods with their cases open, each on one address,
        // advertising every 200 ms for ten minutes.
        for (int t = 0; t < 3000; t++) {
            now += 200;
            macN(m, (uint32_t)(t % 10));
            tripped |= w.note(m, PopupKind::APPLE, now);
        }
        ck("ten steady devices for ten minutes", !tripped);
        // A busy station: a new popup device every 2 s for ten minutes.
        BleSpamWatch w2; tripped = false; now = 100000;
        for (int i = 0; i < 300; i++) { now += 2000; macN(m, 7000 + i); tripped |= w2.note(m, PopupKind::SAMSUNG, now); }
        ck("one new device every 2 s", !tripped);
    }

    suite("Beacon flood: dozens of new networks on one channel trip it");
    {
        BeaconFloodWatch w; uint8_t m[6]; uint32_t now = 100000; bool tripped = false; int at = -1;
        for (int i = 0; i < 60 && !tripped; i++) {
            macN(m, 20000 + i); now += 150;
            if (w.note(m, 0x1000u + i, 6, now)) { tripped = true; at = i; }
        }
        ck("trips", tripped && at == 24);
        ck("on channel 6", w.channel >= 5 && w.channel <= 7);
        ck("as a burst, not by names", !w.byNames);
    }

    suite("Beacon flood: driving through a city does not trip it");
    {
        BeaconFloodWatch w; uint8_t m[6]; uint32_t now = 100000; bool tripped = false;
        static const uint8_t CH[3] = { 1, 6, 11 };
        // Forty new real networks every 10 s, spread over 1/6/11.
        for (int i = 0; i < 400; i++) {
            macN(m, 30000 + i, false); now += 250;
            tripped |= w.note(m, 0x2000u + i, CH[i % 3], now);
        }
        ck("forty new networks per 10 s across three channels", !tripped);
    }

    suite("Beacon flood: one radio cycling names trips it");
    {
        BeaconFloodWatch w; uint8_t m[6]; macN(m, 42); uint32_t now = 100000; bool tripped = false;
        for (int i = 0; i < 10 && !tripped; i++) { now += 1000; tripped = w.note(m, 0x3000u + i, 11, now); }
        ck("trips on names", tripped && w.byNames);
        BeaconFloodWatch w2; tripped = false; now = 100000;
        for (int i = 0; i < 600; i++) { now += 100; tripped |= w2.note(m, 0x4444u, 11, now); }
        ck("one router, one name, beaconing a minute: quiet", !tripped);
    }

    suite("Jamming: needs five minutes of baseline");
    {
        JamWatch j; uint32_t wifi = 0, ble = 0, now = 0; bool any = false;
        j.tick(now, wifi, ble, true);
        for (int s = 0; s < 200; s++) { now += 1000; wifi += 60; ble += 20; any |= j.tick(now, wifi, ble, true) != JamWatch::Event::NONE; }
        for (int s = 0; s < 20; s++) { now += 1000; any |= j.tick(now, wifi, ble, true) != JamWatch::Event::NONE; }
        ck("a collapse before it has learned anything says nothing", !any && !j.jammed);
    }

    auto warm = [](JamWatch& j, uint32_t& now, uint32_t& wifi, uint32_t& ble) {
        j.tick(now, wifi, ble, true);
        for (int s = 0; s < 400; s++) { now += 1000; wifi += 60; ble += 20; j.tick(now, wifi, ble, true); }
    };

    suite("Jamming: both radios collapsing at once trips it");
    {
        JamWatch j; uint32_t wifi = 0, ble = 0, now = 0;
        warm(j, now, wifi, ble);
        ck("armed after warm-up", j.armed());
        int startAt = -1;
        for (int s = 0; s < 10; s++) {
            now += 1000; wifi += 1; ble += 0;
            if (j.tick(now, wifi, ble, true) == JamWatch::Event::JAM_START) startAt = s;
        }
        ck("trips after five seconds down", startAt == 4 && j.jammed);
        ck("remembers the normal rates", j.preWifi >= 55 && j.preBle >= 18);
        int endAt = -1;
        for (int s = 0; s < 20; s++) {
            now += 1000; wifi += 60; ble += 20;
            if (j.tick(now, wifi, ble, true) == JamWatch::Event::JAM_END) endAt = s;
        }
        ck("clears ten seconds after traffic returns", endAt == 9 && !j.jammed);
    }

    suite("Jamming: only one radio dropping is not jamming");
    {
        JamWatch j; uint32_t wifi = 0, ble = 0, now = 0; bool any = false;
        warm(j, now, wifi, ble);
        for (int s = 0; s < 60; s++) { now += 1000; wifi += 0; ble += 20; any |= j.tick(now, wifi, ble, true) == JamWatch::Event::JAM_START; }
        ck("WiFi gone, Bluetooth fine", !any);
        JamWatch k; wifi = ble = now = 0; any = false;
        warm(k, now, wifi, ble);
        for (int s = 0; s < 60; s++) { now += 1000; wifi += 60; ble += 0; any |= k.tick(now, wifi, ble, true) == JamWatch::Event::JAM_START; }
        ck("Bluetooth gone, WiFi fine", !any);
    }

    suite("Jamming: a slow fade (walking away) is not jamming");
    {
        JamWatch j; uint32_t wifi = 0, ble = 0, now = 0; bool any = false;
        warm(j, now, wifi, ble);
        // Rates fall away over a minute and a half, then stay low.
        for (int s = 0; s < 120; s++) {
            const int k = s < 90 ? 90 - s : 0;
            now += 1000; wifi += (uint32_t)(60 * k / 90); ble += (uint32_t)(20 * k / 90);
            any |= j.tick(now, wifi, ble, true) == JamWatch::Event::JAM_START;
        }
        ck("never trips", !any);
    }

    suite("Jamming: radios paused by the device itself are never jamming");
    {
        JamWatch j; uint32_t wifi = 0, ble = 0, now = 0; bool any = false;
        warm(j, now, wifi, ble);
        for (int s = 0; s < 60; s++) { now += 1000; any |= j.tick(now, wifi, ble, false) == JamWatch::Event::JAM_START; }
        // And coming back, it settles before judging -- even if it comes back quiet.
        for (int s = 0; s < 20; s++) { now += 1000; any |= j.tick(now, wifi, ble, true) == JamWatch::Event::JAM_START; }
        ck("paused, then resumed quiet", !any);
    }

    suite("Jamming: a quiet place never arms it");
    {
        JamWatch j; uint32_t wifi = 0, ble = 0, now = 0; bool any = false;
        j.tick(now, wifi, ble, true);
        for (int s = 0; s < 600; s++) { now += 1000; wifi += 4; ble += 1; j.tick(now, wifi, ble, true); }
        for (int s = 0; s < 30; s++) { now += 1000; any |= j.tick(now, wifi, ble, true) == JamWatch::Event::JAM_START; }
        ck("too little traffic to judge a drop by", !j.armed() && !any);
    }

    return report();
}
