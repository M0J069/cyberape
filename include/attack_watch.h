// CyberApe — verifiable attack detectors.
//
// Policy: alert only on what the frames themselves prove. Each watcher here
// is header-only and free of Arduino, so test/attack_watch_test.cpp drives it
// with its own clock, the same way spam_watch.h is tested.
//
//   BleSpamWatch     -- pairing-popup spam (Flipper / ESP32 "BLE spam"): many
//                       brand-new addresses carrying popup payloads in seconds.
//   BeaconFloodWatch -- fake-network floods: a burst of new networks piled on
//                       one channel, or one radio cycling through names.
//   JamWatch         -- POSSIBLE JAMMING: WiFi frames AND Bluetooth adverts
//                       both collapse at the same moment from a steady baseline.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "ad_fields.h"

namespace AttackWatch {

static inline uint32_t mix32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static inline uint32_t hashMac(const uint8_t* m) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 6; i++) { h ^= m[i]; h *= 16777619u; }
    return mix32(h) | 1u;     // never 0: 0 marks an empty slot
}

// ---------------------------------------------------------------------------
// BLE pairing-popup spam
// ---------------------------------------------------------------------------
enum class PopupKind : uint8_t { NONE, APPLE, SAMSUNG, GOOGLE, MICROSOFT };

inline const char* popupKindName(PopupKind k) {
    switch (k) {
        case PopupKind::APPLE:     return "Apple popups";
        case PopupKind::SAMSUNG:   return "Samsung popups";
        case PopupKind::GOOGLE:    return "Fast Pair popups";
        case PopupKind::MICROSOFT: return "Swift Pair popups";
        default:                   return "Popups";
    }
}

// Reads a raw advertising payload (length/type/value fields) and says whether
// it carries one of the payloads that make a phone or PC throw up a pairing
// dialog -- the ones every BLE-spam tool sends.
inline PopupKind classifyPopup(const uint8_t* p, size_t n) {
    const uint8_t* d;
    const uint8_t nMfg = AdFields::count(p, n, 0xFF);
    for (uint8_t i = 0; i < nMfg; i++) {
        const size_t len = AdFields::find(p, n, 0xFF, i, &d);
        if (len < 3) continue;
        const uint16_t cid = (uint16_t)(d[0] | (d[1] << 8));
        if (cid == 0x004C && (d[2] == 0x07 || d[2] == 0x0F)) return PopupKind::APPLE;      // Proximity Pairing / Nearby Action
        if (cid == 0x0006 && d[2] == 0x03) return PopupKind::MICROSOFT;                    // Swift Pair beacon
        if (cid == 0x0075 && len >= 5) {
            if (d[2] == 0x42 && d[3] == 0x09 && d[4] == 0x81) return PopupKind::SAMSUNG;   // Buds easy-setup
            if (d[2] == 0x01 && d[3] == 0x00 && d[4] == 0x02) return PopupKind::SAMSUNG;   // Watch easy-setup
        }
    }
    const uint8_t nSvc = AdFields::count(p, n, 0x16);
    for (uint8_t i = 0; i < nSvc; i++) {
        const size_t len = AdFields::find(p, n, 0x16, i, &d);
        if (len >= 2 && d[0] == 0x2C && d[1] == 0xFE) return PopupKind::GOOGLE;            // Fast Pair, 0xFE2C
    }
    return PopupKind::NONE;
}

struct BleSpamWatch {
    static const uint8_t  ADDRS      = 64;      // recent popup addresses remembered
    static const uint8_t  EVENTS     = 32;      // recent "new address" times
    static const uint32_t MEMORY_MS  = 60000;   // an address heard within this is not new
    static const uint32_t WINDOW_MS  = 10000;
    static const uint8_t  NEW_TRIP   = 20;      // brand-new popup addresses in WINDOW_MS
    static const uint32_t QUIET_MS   = 60000;   // a flood ends after this long without one

    uint32_t addr[ADDRS] = {0}, addrMs[ADDRS] = {0};
    uint32_t evMs[EVENTS] = {0};
    uint8_t  evHead = 0;
    uint32_t lastNewMs = 0;
    bool     active = false, announced = false;
    PopupKind kind = PopupKind::NONE;
    uint16_t floodAddrs = 0;

    // One advert carrying a popup payload. True the moment a flood trips.
    bool note(const uint8_t* mac, PopupKind k, uint32_t now) {
        if (k == PopupKind::NONE) return false;
        expire(now);
        const uint32_t h = hashMac(mac);
        for (uint8_t i = 0; i < ADDRS; i++)
            if (addr[i] == h && now - addrMs[i] < MEMORY_MS) { addrMs[i] = now; return false; }
        uint8_t oldest = 0;
        for (uint8_t i = 0; i < ADDRS; i++) {
            if (addr[i] == 0 || now - addrMs[i] >= MEMORY_MS) { oldest = i; break; }
            if ((int32_t)(addrMs[i] - addrMs[oldest]) < 0) oldest = i;
        }
        addr[oldest] = h; addrMs[oldest] = now;
        evMs[evHead] = now | 1u; evHead = (uint8_t)((evHead + 1) % EVENTS);
        lastNewMs = now;
        if (active) { if (floodAddrs < 0xFFFF) floodAddrs++; return false; }
        uint8_t inWin = 0;
        for (uint8_t i = 0; i < EVENTS; i++) if (evMs[i] && (int32_t)(now - evMs[i]) < (int32_t)WINDOW_MS) inWin++;
        if (inWin >= NEW_TRIP) {
            active = true; announced = false; kind = k; floodAddrs = inWin;
            return true;
        }
        return false;
    }
    void expire(uint32_t now) {
        if (active && now - lastNewMs > QUIET_MS) { active = false; announced = false; floodAddrs = 0; }
    }
    bool isActive(uint32_t now) { expire(now); return active; }
    bool takeAnnounce() { if (!active || announced) return false; announced = true; return true; }
};

// ---------------------------------------------------------------------------
// Beacon floods
// ---------------------------------------------------------------------------
struct BeaconFloodWatch {
    static const uint8_t  APS        = 96;
    static const uint8_t  EVENTS     = 48;
    static const uint32_t MEMORY_MS  = 300000;  // a network heard within 5 min is not new
    static const uint32_t WINDOW_MS  = 10000;
    static const uint8_t  NEW_TRIP   = 25;      // new networks in WINDOW_MS...
    static const uint8_t  ONE_CH_PCT = 80;      // ...this share of them on one channel (+-1)
    static const uint32_t NAMES_MS   = 30000;
    static const uint8_t  NAMES_TRIP = 5;       // or one radio cycling this many names
    static const uint32_t QUIET_MS   = 60000;

    struct Ap { uint32_t h = 0, ms = 0, ssid = 0, namesFrom = 0; uint8_t names = 0; };
    Ap ap[APS];
    uint32_t evMs[EVENTS] = {0};
    uint8_t  evCh[EVENTS] = {0};
    uint8_t  evHead = 0;
    uint32_t lastEvidenceMs = 0;
    bool     active = false, announced = false, byNames = false;
    uint16_t count = 0;        // networks counted in the flood
    uint8_t  channel = 0;

    // One beacon. ssidHash: any stable hash of the SSID (0 for hidden).
    bool note(const uint8_t* bssid, uint32_t ssidHash, uint8_t ch, uint32_t now) {
        expire(now);
        const uint32_t h = hashMac(bssid);
        uint8_t slot = 0; bool found = false;
        for (uint8_t i = 0; i < APS; i++)
            if (ap[i].h == h && now - ap[i].ms < MEMORY_MS) { slot = i; found = true; break; }
        if (!found) {
            for (uint8_t i = 0; i < APS; i++) {
                if (ap[i].h == 0 || now - ap[i].ms >= MEMORY_MS) { slot = i; break; }
                if ((int32_t)(ap[i].ms - ap[slot].ms) < 0) slot = i;
            }
        }
        Ap& a = ap[slot];
        if (found) {
            a.ms = now;
            if (ssidHash && a.ssid && ssidHash != a.ssid) {
                if (now - a.namesFrom > NAMES_MS) { a.namesFrom = now; a.names = 1; }
                if (a.names < 255) a.names++;
                a.ssid = ssidHash;
                if (a.names >= NAMES_TRIP) return trip(now, a.names, ch, true);
            }
            return false;
        }
        a = Ap(); a.h = h; a.ms = now; a.ssid = ssidHash; a.namesFrom = now; a.names = 1;
        evMs[evHead] = now | 1u; evCh[evHead] = ch; evHead = (uint8_t)((evHead + 1) % EVENTS);
        uint8_t inWin = 0, perCh[16] = {0};
        for (uint8_t i = 0; i < EVENTS; i++) {
            if (!evMs[i] || (int32_t)(now - evMs[i]) >= (int32_t)WINDOW_MS) continue;
            inWin++;
            if (evCh[i] < 16) perCh[evCh[i]]++;
        }
        if (active) { lastEvidenceMs = now; if (count < 0xFFFF) count++; return false; }
        if (inWin < NEW_TRIP) return false;
        uint8_t best = 0, bestCh = 0;
        for (uint8_t c = 1; c <= 14; c++) {
            const uint8_t s = (uint8_t)(perCh[c] + perCh[c - 1] + (c < 15 ? perCh[c + 1] : 0));
            if (s > best) { best = s; bestCh = c; }
        }
        if ((uint16_t)best * 100 >= (uint16_t)inWin * ONE_CH_PCT) return trip(now, inWin, bestCh, false);
        return false;
    }
    bool trip(uint32_t now, uint16_t n, uint8_t ch, bool names) {
        lastEvidenceMs = now;
        if (active) return false;
        active = true; announced = false; byNames = names; count = n; channel = ch;
        return true;
    }
    void expire(uint32_t now) {
        if (active && now - lastEvidenceMs > QUIET_MS) { active = false; announced = false; count = 0; }
    }
    bool isActive(uint32_t now) { expire(now); return active; }
};

// ---------------------------------------------------------------------------
// POSSIBLE JAMMING: both 2.4 GHz radios go quiet at once
// ---------------------------------------------------------------------------
struct JamWatch {
    static const uint32_t LEARN_S      = 300;   // seconds of steady listening before it arms
    static const uint32_t SETTLE_S     = 30;    // after any pause, this long before judging
    static const uint16_t MIN_WIFI_PS  = 15;    // baseline must be at least this busy...
    static const uint16_t MIN_BLE_PS   = 5;
    static const uint8_t  DROP_PCT     = 10;    // "collapsed": under this share of normal
    static const uint8_t  PRIOR_PCT    = 50;    // the 10 s before must have been normal-ish
    static const uint8_t  HOLD_S       = 5;     // collapsed this many seconds in a row
    static const uint8_t  RECOVER_PCT  = 40;
    static const uint8_t  RECOVER_S    = 10;

    enum class Event : uint8_t { NONE, JAM_START, JAM_END };

    uint32_t lastSec = 0, lastWifi = 0, lastBle = 0;
    bool     primed = false;
    float    baseWifi = 0, baseBle = 0;
    uint32_t learnedS = 0, settleS = 0;
    uint16_t histWifi[10] = {0}, histBle[10] = {0};
    uint8_t  histN = 0, histHead = 0;
    uint8_t  dropRun = 0, recoverRun = 0;
    uint16_t preWifi = 0, preBle = 0;       // the normal rates just before it fell
    bool     jammed = false;

    bool armed() const { return learnedS >= LEARN_S && baseWifi >= MIN_WIFI_PS && baseBle >= MIN_BLE_PS; }

    // Call often. wifiTotal/bleTotal are running counts of every frame and
    // advert the radios handed over; live is false whenever either radio is
    // not actually listening (paused, muted, a raw scan owns it, asleep).
    Event tick(uint32_t nowMs, uint32_t wifiTotal, uint32_t bleTotal, bool live) {
        const uint32_t sec = nowMs / 1000;
        if (!primed) { primed = true; lastSec = sec; lastWifi = wifiTotal; lastBle = bleTotal; return Event::NONE; }
        if (sec == lastSec) return Event::NONE;
        const uint32_t dt = sec - lastSec;
        const uint32_t dw = wifiTotal - lastWifi, db = bleTotal - lastBle;
        lastSec = sec; lastWifi = wifiTotal; lastBle = bleTotal;
        if (!live || dt > 3) {                // a pause, or a stalled loop: start judging afresh
            settleS = 0; dropRun = 0; histN = 0;
            if (jammed && !live) { jammed = false; recoverRun = 0; return Event::JAM_END; }
            return Event::NONE;
        }
        const uint16_t w = (uint16_t)((dw / dt) > 0xFFFF ? 0xFFFF : dw / dt);
        const uint16_t b = (uint16_t)((db / dt) > 0xFFFF ? 0xFFFF : db / dt);
        if (settleS < SETTLE_S) { settleS++; return Event::NONE; }

        if (jammed) {
            const bool back = w * 100u >= baseWifi * RECOVER_PCT || b * 100u >= baseBle * RECOVER_PCT;
            recoverRun = back ? (uint8_t)(recoverRun + 1) : 0;
            if (recoverRun >= RECOVER_S) { jammed = false; recoverRun = 0; histN = 0; return Event::JAM_END; }
            return Event::NONE;
        }

        const bool collapsed = armed() &&
            w * 100u < baseWifi * DROP_PCT && b * 100u < baseBle * DROP_PCT;
        if (collapsed) {
            if (dropRun == 0) {
                // Abrupt, or it is not jamming: walking out of range fades.
                uint32_t sw = 0, sb = 0;
                for (uint8_t i = 0; i < histN; i++) { sw += histWifi[i]; sb += histBle[i]; }
                const bool priorOk = histN >= 8 &&
                    sw * 100u >= baseWifi * PRIOR_PCT * histN && sb * 100u >= baseBle * PRIOR_PCT * histN;
                if (!priorOk) { learn(w, b); return Event::NONE; }
                preWifi = (uint16_t)(sw / histN); preBle = (uint16_t)(sb / histN);
            }
            if (++dropRun >= HOLD_S) { jammed = true; dropRun = 0; recoverRun = 0; return Event::JAM_START; }
            return Event::NONE;     // a collapse in progress is not learned from
        }
        dropRun = 0;
        learn(w, b);
        return Event::NONE;
    }
    void learn(uint16_t w, uint16_t b) {
        histWifi[histHead] = w; histBle[histHead] = b;
        histHead = (uint8_t)((histHead + 1) % 10);
        if (histN < 10) histN++;
        if (learnedS == 0) { baseWifi = w; baseBle = b; }
        else { const float a = 1.0f / 120.0f; baseWifi += (w - baseWifi) * a; baseBle += (b - baseBle) * a; }
        if (learnedS < 0xFFFFFFFFu) learnedS++;
    }
};

}  // namespace AttackWatch
