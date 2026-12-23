#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "harness.hpp"
// The SDK's own enum editor: what one encoder detent does to a stored control word.
#include <opxy/parameters/EnumStepper.hpp>

enum { R2T, R4, R4T, R8, R8T, R16, R16T, R32, R32T };
static const u32 kRateSteps[arp::kRates] = {320, 240, 160, 120, 80, 60, 40, 30, 20};
static const u32 kStart = arp::kDefaultChordWindow;  // a key alone waits about 15 ms (no tempo: 7 steps)
static const u32 kTogether = 0;                       // keys arriving together start at once
typedef std::vector<u32> Notes;

static std::vector<int> bjorklund(u32 hits, u32 steps) {
    typedef std::vector<int> Group;
    std::vector<Group> a(hits, Group(1, 1)), b(steps - hits, Group(1, 0));
    if (a.empty()) a.swap(b);
    while (b.size() > 1) {
        const size_t m = a.size() < b.size() ? a.size() : b.size();
        std::vector<Group> merged, rest;
        for (size_t i = 0; i < m; ++i) {
            Group g = a[i];
            g.insert(g.end(), b[i].begin(), b[i].end());
            merged.push_back(g);
        }
        rest.assign(a.size() > m ? a.begin() + m : b.begin() + m, a.size() > m ? a.end() : b.end());
        a.swap(merged);
        b.swap(rest);
    }
    Group out;
    for (const Group& g : a) out.insert(out.end(), g.begin(), g.end());
    for (const Group& g : b) out.insert(out.end(), g.begin(), g.end());
    return out;
}

static bool same_necklace(const std::vector<int>& a, const std::vector<int>& b) {
    if (a.size() != b.size()) return false;
    for (size_t r = 0; r < a.size(); ++r) {
        bool same = true;
        for (size_t i = 0; i < a.size() && same; ++i) same = a[i] == b[(i + r) % b.size()];
        if (same) return true;
    }
    return false;
}

static void euclid() {
    for (u32 n = 1; n <= 16; ++n)
        for (u32 k = 0; k <= n; ++k) {
            std::vector<int> ours;
            u32 count = 0;
            for (u32 i = 0; i < n; ++i) {
                ours.push_back(arp::is_hit(i, n, k, 0));
                count += arp::is_hit(i, n, k, 0);
            }
            require(count == k);
            require(same_necklace(ours, bjorklund(k, n)));
            if (k) require(ours[0]);
            for (u32 r = 0; r < n; ++r)
                for (u32 i = 0; i < n; ++i)
                    require(arp::is_hit((i + r) % n, n, k, r) == (ours[i] != 0));
        }
}

static void parameters_clamp() {
    Host h;
    h.configure(R16, arp::Up, 1, 50, 4, 16, 15, 100);
    const arp::Params p = arp::read_params(h.controls);
    require(p.steps == 4 && p.hits == 4 && p.rotate == 3 && p.rate == 60 && p.gate == 50 && p.chance == 100 && !p.keep_first);
    h.configure(R32, arp::Chord, 4, 100, 16, 0, 0, 0, true);
    const arp::Params q = arp::read_params(h.controls);
    require(q.rate == 30 && q.style == arp::Chord && q.octaves == 4 && q.gate == 100 && q.hits == 0 && q.chance == 0 && q.keep_first);
}

static Notes first_notes(u32 style, const Notes& keys, u32 count) {
    Host h;
    h.configure(R32, style, 1, 50, 1, 1, 0, 100);
    for (u32 key : keys) h.press(key);
    h.step(30 * count);
    return h.pitches();
}

static void chord_sets_the_first_note() {
    // Whatever order a chord's keys arrive in, the style decides the first note.
    const Notes orders[6] = {{60, 64, 67}, {60, 67, 64}, {64, 60, 67}, {64, 67, 60}, {67, 60, 64}, {67, 64, 60}};
    for (const Notes& keys : orders) {
        require(first_notes(arp::Up, keys, 4) == Notes({60, 64, 67, 60}));
        require(first_notes(arp::UpDown, keys, 6) == Notes({60, 64, 67, 64, 60, 64}));
        require(first_notes(arp::DownUp, keys, 6) == Notes({67, 64, 60, 64, 67, 64}));
        require(first_notes(arp::Down, keys, 4) == Notes({67, 64, 60, 67}));
    }
    require(first_notes(arp::Order, {67, 60, 64}, 4) == Notes({67, 60, 64, 67}));

    // A key arriving alone waits about 15 ms: keys landing meanwhile all count, so a
    // chord played by hand starts on its lowest note, and nothing is struck twice.
    Host spread;
    spread.configure(R16, arp::Up, 1, 50, 1, 1, 0, 100);
    spread.press(67);
    spread.step(3);
    spread.press(64);
    spread.step(2);
    spread.press(60);
    spread.step(3);
    require(spread.pitches() == Notes({60}) && spread.ons()[0].time == kStart && spread.sounding() == 1);
    spread.press(55);  // after the first note: it joins from the next step on, by position
    spread.step(120);
    require(spread.pitches() == Notes({60, 60, 64}));  // positions 1 and 2 of 55 60 64 67

    // A lone key waits, then plays; CHORD starts with every key that arrived.
    Host alone;
    alone.configure(R16, arp::Up, 1, 50, 1, 1, 0, 100);
    alone.press(60);
    alone.step(kStart);
    require(alone.events.empty());
    alone.step();
    require(alone.pitches() == Notes({60}) && alone.ons()[0].time == kStart);
    Host joined;
    joined.configure(R16, arp::Chord, 1, 50, 1, 1, 0, 100);
    joined.press(60);
    joined.step(2);
    joined.press(64);
    joined.step(10);
    require(joined.pitches() == Notes({64, 60}) && joined.ons()[0].time == kStart && joined.sounding() == 2);  // lowest last

    // A key after the window never changes the note that is playing.
    Host late;
    late.configure(R16, arp::Up, 1, 50, 1, 1, 0, 100);
    late.press(67);
    late.step(kStart + 1);
    late.press(60);
    late.step(10);
    require(late.pitches() == Notes({67}));

    // A first hit CHANCE skips stays silent.
    Host skipped;
    skipped.configure(R16, arp::Up, 1, 50, 1, 1, 0, 0);
    skipped.press(67);
    skipped.step(2);
    skipped.press(60);
    skipped.step(10);
    require(skipped.events.empty());

    // About 15 ms at any tempo: 7 steps at 120 BPM, 3 at 60, and under half a step.
    require(arp::chord_window(1200, 240) == 7 && arp::chord_window(600, 240) == 3);
    require(arp::chord_window(3000, 30) == 15 && arp::chord_window(200, 240) == 1 && arp::chord_window(0, 240) == 7);
}

static void step_sequenced_chord() {
    // A chord on one sequencer step: every note arrives before the next player step.
    const Notes orders[6] = {{60, 64, 67}, {60, 67, 64}, {64, 60, 67}, {64, 67, 60}, {67, 60, 64}, {67, 64, 60}};
    for (const Notes& keys : orders) {
        Host h;
        h.configure(R16, arp::Up, 1, 50, 16, 16, 0, 100);
        for (u32 loop = 0; loop < 4; ++loop) {
            const size_t before = h.ons().size();
            for (u32 key : keys) h.press(key);
            h.step(240);
            require(h.ons().size() == before + 4);
            require(h.ons()[before].pitch == 60 && h.ons()[before].time == h.now - 240 + kTogether);
            require(h.ons()[before + 1].pitch == 64 && h.ons()[before + 2].pitch == 67);
            // The note ends and the same chord returns on the same sequencer tick.
            for (u32 key : keys) h.release(key);
            require(h.sounding() == 0);
        }
        require(h.stale_updates == 0);
    }

    // Lowest note first also holds with octaves, and when the first step is a rest.
    Host octaves;
    octaves.configure(R16, arp::Up, 2, 50, 8, 8, 0, 100);
    octaves.press(67); octaves.press(64); octaves.press(60);
    octaves.step(200);
    require(octaves.pitches() == Notes({60, 64, 67, 72}));
    Host rotated;
    rotated.configure(R16, arp::Up, 1, 50, 8, 1, 1, 100);
    rotated.press(67); rotated.press(64); rotated.press(60);
    rotated.step(61);
    require(rotated.pitches() == Notes({60}) && rotated.ons()[0].time == 60);
}

static void first_note_is_prompt() {
    Host h;
    h.configure(R16, arp::Up, 1, 50, 8, 3, 0, 100);
    h.press(60, 90);
    h.step(kStart);
    require(h.events.empty());
    h.step();
    require(h.ons().size() == 1 && h.ons()[0].time == kStart && h.ons()[0].pitch == 60 && h.ons()[0].velocity == 90);

    Host rest;
    rest.configure(R16, arp::Up, 1, 50, 8, 1, 1, 100);  // the only hit is on step 1
    rest.press(60);
    rest.step(60);
    require(rest.ons().empty());
    rest.step();
    require(rest.ons().size() == 1 && rest.ons()[0].time == 60);
}

static void rates_and_event_drains() {
    for (u32 rate = 0; rate < arp::kRates; ++rate) {
        Host h;
        h.configure(rate, arp::Up, 1, 50, 1, 1, 0, 100);
        h.press(60);
        h.step(kRateSteps[rate] * 4 + 1);
        require(h.ons().size() == 5);
        for (u32 i = 0; i < 5; ++i) require(h.ons()[i].time == (i ? i * kRateSteps[rate] : kStart));
    }
    // Three triplet notes fill the time of two straight ones, without drift.
    Host triplet;
    triplet.configure(R8T, arp::Up, 1, 50, 1, 1, 0, 100);
    triplet.press(60);
    triplet.step(240 * 8 + 1);
    require(triplet.ons().size() == 25 && triplet.ons()[24].time == 240 * 8);

    // Projects saved with the four original rates keep them.
    const u32 saved[4] = {240, 120, 60, 30};
    for (u32 i = 0; i < 4; ++i) {
        Host old;
        old.set(0, i, 4);
        require(arp::read_params(old.controls).rate == saved[i]);
    }

    // Every rate's caption, and a short gate at the fastest rate.
    const char* const names[arp::kRates] = {"1/2t", "1/4", "1/4t", "1/8", "1/8t", "1/16", "1/16t", "1/32", "1/32t"};
    for (u32 i = 0; i < arp::kRates; ++i) {
        Host shown;
        shown.configure(i, arp::Up, 1, 50, 1, 1, 0, 100);
        player::Display d = {};
        render_page(shown.state, shown.controls, d);
        require(std::strcmp(d.values[0], names[i]) == 0);
    }
    Host shortest;
    shortest.configure(R32T, arp::Up, 1, 10, 1, 1, 0, 100);
    shortest.press(60);
    shortest.step(kStart + 3);
    require(shortest.events.size() == 2 && !shortest.events[1].on && shortest.events[1].time == kStart + 2);

    // Key events between steps do not move the clock.
    Host h;
    h.configure(R16, arp::Up, 1, 50, 1, 1, 0, 100);
    h.press(60);
    h.step(10);
    for (u32 i = 0; i < 20; ++i) { h.press(72); h.release(72); }
    h.step(51);
    require(h.ons().size() == 2 && h.ons()[1].time == 60);
}

static void gates() {
    Host tenth;
    tenth.configure(R32, arp::Up, 1, 10, 1, 1, 0, 100);
    tenth.press(60);
    tenth.step(20);
    require(tenth.events.size() == 2 && !tenth.events[1].on && tenth.events[1].time == kStart + 3);

    Host half;
    half.configure(R16, arp::Up, 1, 50, 2, 1, 0, 100);
    half.press(60);
    half.step(200);
    require(half.events[1].time == kStart + 30 && !half.events[1].on);
    require(half.ons()[1].time == 120);

    // 100%: the note ends exactly as the next begins, and never overlaps it.
    Host full;
    full.configure(R16, arp::Up, 1, 100, 1, 1, 0, 100);
    full.press(60);
    full.press(64);
    for (u32 i = 0; i < 200; ++i) { full.step(); require(full.sounding() <= 1); }
    require(full.events[1].time == 60 && !full.events[1].on && full.events[1].pitch == 60);
    require(full.events[2].time == 60 && full.events[2].on && full.events[2].pitch == 64);

    // A faster RATE brings the next hit before the old gate ends: the old note still stops.
    Host faster;
    faster.configure(R4, arp::Up, 1, 100, 1, 1, 0, 100);
    faster.press(60);
    faster.press(64);
    faster.step(10);
    faster.configure(R32, arp::Up, 1, 100, 1, 1, 0, 100);
    faster.step(21);
    require(faster.ons().size() == 2 && faster.ons()[1].pitch == 64 && faster.sounding() == 1);
}

static void styles() {
    Host up;
    up.configure(R32, arp::Up, 2, 50, 1, 1, 0, 100);
    up.press(64); up.press(60);
    up.step(30 * 5);
    require(up.pitches() == Notes({60, 64, 72, 76, 60}));

    Host down;
    down.configure(R32, arp::Down, 1, 50, 1, 1, 0, 100);
    down.press(60); down.press(64); down.press(67);
    down.step(30 * 5);
    require(down.pitches() == Notes({67, 64, 60, 67, 64}));

    Host updown;
    updown.configure(R32, arp::UpDown, 1, 50, 1, 1, 0, 100);
    updown.press(60); updown.press(64); updown.press(67);
    updown.step(30 * 8);
    require(updown.pitches() == Notes({60, 64, 67, 64, 60, 64, 67, 64}));

    // A key joining carries on by position in the new note list (as in Chain Arp
    // and Seed Arp): DN/UP over 60 64 67 72 continues from its third position.
    Host joining;
    joining.configure(R32, arp::DownUp, 1, 50, 1, 1, 0, 100);
    joining.press(60); joining.press(64); joining.press(67);
    joining.step(31);
    joining.press(72);
    joining.step(120);
    require(joining.pitches() == Notes({67, 64, 64, 60, 64, 67}));

    // Two notes alternate, and one note repeats.
    require(first_notes(arp::DownUp, {60, 67}, 4) == Notes({67, 60, 67, 60}));
    require(first_notes(arp::DownUp, {60}, 3) == Notes({60, 60, 60}));

    // STYLE's knob runs from PINKY to CHD/1, with UP second (see kStyleOrder).
    Host order_check;
    order_check.set(1, 0, arp::kStyles);
    require(arp::read_params(order_check.controls).style == arp::Pinky);
    order_check.set(1, 1, arp::kStyles);
    require(arp::read_params(order_check.controls).style == arp::Up);
    order_check.set(1, arp::kStyles - 1, arp::kStyles);
    require(arp::read_params(order_check.controls).style == arp::ChordThenUp);

    Host order;
    order.configure(R32, arp::Order, 2, 50, 1, 1, 0, 100);
    order.press(67); order.press(60);
    order.step(30 * 5);
    require(order.pitches() == Notes({67, 60, 79, 72, 67}));

    Host random;
    random.configure(R32, arp::Random, 1, 50, 1, 1, 0, 100);
    random.press(60); random.press(64); random.press(67);
    random.step(30 * 300);
    u32 seen[3] = {0, 0, 0};
    for (u32 pitch : random.pitches()) {
        require(pitch == 60 || pitch == 64 || pitch == 67);
        ++seen[pitch == 60 ? 0 : pitch == 64 ? 1 : 2];
    }
    require(seen[1] > 50 && seen[2] > 50);

    // Keys an octave apart overlap across octaves: each pitch appears once.
    Host unique;
    unique.configure(R32, arp::Up, 2, 50, 1, 1, 0, 100);
    unique.press(60); unique.press(72);
    unique.step(30 * 4);
    require(unique.pitches() == Notes({60, 72, 84, 60}));

    // Nothing above MIDI 127.
    Host top;
    top.configure(R32, arp::Up, 4, 50, 1, 1, 0, 100);
    top.press(120);
    top.step(30 * 4);
    require(top.pitches() == Notes({120, 120, 120, 120}));
}

// Every shared pattern, as Chain Arp and Seed Arp play it, on C E G with every step a hit.
static void shared_patterns() {
    struct Case { u32 style; Notes notes; };
    const Case cases[] = {
        {arp::Up, {60, 64, 67, 60}}, {arp::Down, {67, 64, 60, 67}},
        {arp::UpDown, {60, 64, 67, 64, 60}}, {arp::DownUp, {67, 64, 60, 64, 67}},
        {arp::UpDownBoth, {60, 64, 67, 67, 64, 60, 60}}, {arp::DownUpBoth, {67, 64, 60, 60, 64, 67, 67}},
        {arp::Converge, {60, 67, 64, 60}}, {arp::Diverge, {64, 67, 60, 64}},
        {arp::Pinky, {60, 67, 64, 67, 60}}, {arp::Thumb, {60, 64, 60, 67, 60}},
        {arp::Stair, {60, 64, 67, 60}}, {arp::StairUpFalling, {67, 64, 60, 67}},
        {arp::StairDownFalling, {67, 64, 60, 67}}, {arp::StairDownRising, {60, 64, 67, 60}},
    };
    for (const Case& c : cases) require(first_notes(c.style, {64, 67, 60}, c.notes.size()) == c.notes);
    require(first_notes(arp::Order, {64, 67, 60}, 4) == Notes({64, 67, 60, 64}));
    // CHD/1: one chord (highest first), then up.
    require(first_notes(arp::ChordThenUp, {60, 64, 67}, 4) == Notes({67, 64, 60, 60, 64, 67}));
    // The random patterns stay within the held notes; SHUF plays each once per cycle.
    for (u32 style : {u32(arp::Shuffle), u32(arp::Random), u32(arp::Drunk)})
        for (u32 pitch : first_notes(style, {60, 64, 67}, 60)) require(pitch == 60 || pitch == 64 || pitch == 67);
    const Notes shuffled = first_notes(arp::Shuffle, {60, 64, 67}, 30);
    for (size_t at = 0; at + 3 <= shuffled.size(); at += 3) {
        Notes cycle(shuffled.begin() + at, shuffled.begin() + at + 3);
        std::sort(cycle.begin(), cycle.end());
        require(cycle == Notes({60, 64, 67}));
    }
}

static void chord_of_eight() {
    Host h;
    h.configure(R16, arp::Chord, 2, 100, 1, 1, 0, 100);
    for (u32 i = 0; i < 8; ++i) h.press(60 + i);
    h.step(61);
    // The first hit plays all eight keys; the next plays them an octave up. Each
    // chord comes from one record, highest note first and lowest last, so a
    // monophonic instrument keeps the lowest note.
    require(h.ons().size() == 16 && h.sounding() == 8);
    for (u32 i = 0; i < 8; ++i) {
        require(h.ons()[i].time == kTogether && h.ons()[i].pitch == 67 - i);
        require(h.ons()[8 + i].time == 60 && h.ons()[8 + i].pitch == 79 - i);
    }
    require(h.largest_drain <= 8);
    h.step(60);
    require(h.ons().size() == 24 && h.ons()[23].time == 120 && h.ons()[23].pitch == 60);
    require(h.stale_updates == 0);
}

static void chance() {
    // The encoder runs 0..100%, then on through 95*..0*; the centre is the old default.
    Host h;
    const u32 amounts[5][3] = {{0, 0, 0}, {20, 100, 0}, {21, 95, 1}, {36, 20, 1}, {40, 0, 1}};
    for (const auto& a : amounts) {
        h.set(7, a[0], 41);
        const arp::Params p = arp::read_params(h.controls);
        require(p.chance == a[1] && p.keep_first == (a[2] != 0));
    }

    Host all;
    all.configure(R32, arp::Up, 1, 50, 4, 2, 0, 100);
    all.press(60, 100);
    all.step(240);
    require(all.ons().size() == 4);
    for (const Event& on : all.ons()) require(on.velocity == 100);

    Host none;
    none.configure(R32, arp::Up, 1, 50, 4, 2, 0, 0);
    none.press(60);
    none.step(1000);
    require(none.events.empty());

    // 0*: only each loop's first hit plays, and skipped hits still move the arpeggio on.
    Host first;
    first.configure(R32, arp::Up, 1, 50, 4, 2, 0, 0, true);
    first.press(60); first.press(64); first.press(67);
    first.step(250);
    require(first.pitches() == Notes({60, 67, 64}));
    require(first.ons()[0].time == kTogether && first.ons()[1].time == 120 && first.ons()[2].time == 240);

    // A key joining after a skipped hit continues from the skipped note.
    Host joined;
    joined.configure(R32, arp::Up, 1, 50, 4, 2, 0, 0, true);
    joined.press(60); joined.press(64); joined.press(67);
    joined.step(61);  // 60 played, 64 skipped
    joined.press(72);
    joined.step(189);
    require(joined.pitches() == Notes({60, 67, 60}));

    // A skipped chord moves on an octave too, so the first hit stays at the bottom here.
    Host chord;
    chord.configure(R32, arp::Chord, 2, 50, 2, 2, 0, 0, true);
    chord.press(60); chord.press(64);
    chord.step(300);
    require(chord.ons().size() == 10);
    for (u32 pitch : chord.pitches()) require(pitch == 60 || pitch == 64);

    Host fifth;
    fifth.configure(R32, arp::Up, 1, 50, 1, 1, 0, 20);
    fifth.press(60);
    fifth.step(30 * 5000);
    require(fifth.ons().size() > 800 && fifth.ons().size() < 1200);
    require(fifth.sounding() <= 1);

    Host half;
    half.configure(R32, arp::Up, 1, 50, 2, 2, 0, 50, true);
    half.press(60);
    half.step(60 * 2000);
    u32 firsts = 0, others = 0;
    for (const Event& on : half.ons()) {
        if (on.time == kStart || on.time % 60 == 0) ++firsts;
        else ++others;
    }
    require(firsts == 2000 && others > 800 && others < 1200);
}

static void cleanup() {
    Host h;
    h.configure(R16, arp::Up, 2, 100, 1, 1, 0, 100);
    h.press(60); h.press(64);
    h.step(10);
    require(h.sounding() == 1);
    h.release(60);  // its own note stops; the other key carries on
    require(h.sounding() == 0);
    h.step(60);
    require(h.sounding() == 1);
    h.release(64);
    require(h.sounding() == 0 && h.state.active == 0);
    h.step(500);
    require(h.sounding() == 0 && h.stale_updates == 0);

    // A new first press restarts the pattern at step 0.
    h.configure(R16, arp::Up, 1, 50, 8, 8, 0, 100);
    const size_t before = h.ons().size();
    h.press(62);
    require(h.state.step == 0);
    h.step(kStart + 1);
    require(h.ons().size() == before + 1 && h.ons().back().pitch == 62);
    h.all_notes_off();
    require(h.sounding() == 0 && h.state.active == 0);
    h.step(200);
    require(h.sounding() == 0 && h.stale_updates == 0);

    Host full;
    full.configure(R16, arp::Up, 1, 50, 1, 1, 0, 100);
    for (u32 i = 0; i < 9; ++i) full.press(60 + i);
    require(full.passed_through == 0 && full.held == 8 && !full.find(68));
    full.release(68);  // the untracked key changes nothing
    require(full.state.active == 0xff);
    for (u32 i = 0; i < 8; ++i) full.release(60 + i);
    full.step(200);
    require(full.sounding() == 0 && full.stale_updates == 0);

    // The same key again keeps one record and one slot.
    Host again;
    again.configure(R16, arp::Up, 1, 50, 1, 1, 0, 100);
    again.press(60); again.step(5); again.press(60);
    require(again.sounding() == 0 && again.state.active == 1);
    again.step(120);
    again.release(60);
    require(again.sounding() == 0 && again.state.active == 0);
}

static void parked_tones_never_sound() {
    Host h;
    h.configure(R32, arp::Up, 1, 50, 16, 0, 0, 100);
    h.press(60); h.press(64);
    h.step(200000);
    require(h.events.empty() && h.stale_updates == 0 && h.state.active == 3);
    // After that long silence the keys still play.
    h.configure(R32, arp::Up, 1, 50, 1, 1, 0, 100);
    h.step(31);
    require(h.ons().size() >= 1);

    // Queued tones of keys that join a playing pattern stay dark too.
    Host joined;
    joined.configure(R4, arp::Up, 1, 10, 16, 1, 0, 100);
    joined.press(60);
    joined.step(100);
    joined.press(64);
    joined.step(70000);
    for (const Event& on : joined.ons()) require(on.velocity != 1);  // parked tones have velocity 1
    require(joined.ons().size() > 2 && joined.stale_updates == 0);
}

static void live_edits() {
    Host h;
    h.configure(R32, arp::Up, 1, 50, 16, 16, 0, 100);
    h.press(60);
    h.step(30 * 10);
    require(h.state.step == 9);
    h.configure(R32, arp::Up, 1, 50, 4, 4, 0, 100);  // the playhead wraps instead of running off
    h.step(30);
    require(h.state.step == 0);
}

static bool terminated(const char* text, u32 size) { return std::memchr(text, 0, size) != nullptr; }

static void screen() {
    Host h;
    h.configure(R16, arp::UpDown, 3, 55, 8, 3, 0, 25, true);
    player::Display d = {};
    render_page(h.state, h.controls, d);
    const char* const expected[8] = {"1/16", "up/dn", "3", "55%", "8", "3", "0", "25%*"};
    for (u32 i = 0; i < 8; ++i) {
        require(terminated(d.values[i], sizeof d.values[i]));
        require(std::strcmp(d.values[i], expected[i]) == 0);
    }
    require(std::strcmp(d.text, "3/8") == 0);
    require(d.lit == ((1u << 0) | (1u << 3) | (1u << 6)));  // no playhead without keys

    h.configure(R16, arp::UpDown, 3, 55, 8, 3, 0, 100);  // every hit plays, so the note is known
    h.press(61);
    for (u32 i = 0; i < 60 * 3 + 1; ++i) h.step();
    player::Display on = {};
    render_page(h.state, h.controls, on);
    require(h.state.step == 3 && std::strcmp(on.text, "C#5") == 0);  // 61, then 73 going up
    require((on.lit & 0xffffu) == d.lit);
    require(((on.lit >> 16) & 0xfu) == (1u << 3));         // tick 3 within its quadrant
    require(((on.lit >> 20) & 0xfu) == (0xfu & ~1u));      // only quadrant 0 stays uncovered

    // Every playhead position leaves exactly one tick uncovered.
    for (u32 step = 0; step < 16; ++step) {
        h.state.step = step;
        player::Display shown = {};
        render_page(h.state, h.controls, shown);
        u32 visible = 0, slot = 0;
        for (u32 r = 0; r < 4; ++r)
            for (u32 q = 0; q < 4; ++q)
                if ((shown.lit >> (16 + r) & 1) && !(shown.lit >> (20 + q) & 1)) { ++visible; slot = 4 * q + r; }
        require(visible == 1 && slot == step);
    }

    Host extremes;
    extremes.configure(R4, arp::Chord, 4, 100, 16, 16, 15, 95, true);
    player::Display wide = {};
    render_page(extremes.state, extremes.controls, wide);
    require(std::strcmp(wide.values[7], "95%*") == 0 && std::strcmp(wide.values[3], "100%") == 0);
    require(std::strcmp(wide.text, "16/16") == 0 && (wide.lit & 0xffffu) == 0xffffu);
    extremes.configure(R4, arp::Up, 1, 10, 1, 0, 0, 0);
    player::Display low = {};
    render_page(extremes.state, extremes.controls, low);
    require(std::strcmp(low.values[7], "0%") == 0 && low.lit == 0 && std::strcmp(low.text, "0/1") == 0);
    arp::State low_note = {};
    low_note.active = 1; low_note.has_note = 1; low_note.shown_pitch = 0;
    player::Display bottom = {};
    render_page(low_note, extremes.controls, bottom);
    require(std::strcmp(bottom.text, "C-1") == 0);
    low_note.shown_pitch = 60;
    render_page(low_note, extremes.controls, bottom);
    require(std::strcmp(bottom.text, "C4") == 0);
    low_note.shown_pitch = 127;
    render_page(low_note, extremes.controls, bottom);
    require(std::strcmp(bottom.text, "G9") == 0);

    extremes.configure(R4, arp::Chord, 4, 10, 2, 16, 15, 0);
    player::Display clamped = {};
    render_page(extremes.state, extremes.controls, clamped);
    require(std::strcmp(clamped.values[5], "2") == 0 && std::strcmp(clamped.values[6], "1") == 0);
}

// ---- STYLE in saved projects ----

static std::string style_caption(i32 word) {
    Host h;
    h.controls.value[1] = word;
    player::Display d = {};
    render_page(h.state, h.controls, d);
    return d.values[1];
}

// A definition label as the header shows it: lower case, and '-' between
// two parts as '/' (definition labels cannot hold '/'); a final '-' stays.
static std::string shown(std::string label) {
    std::transform(label.begin(), label.end(), label.begin(), ::tolower);
    for (size_t i = 0; i + 1 < label.size(); ++i)
        if (label[i] == '-') label[i] = '/';
    return label;
}

static i32 turn(i32 word, i32 detents) {
    return opxy::parameters::EnumStepper::turn(word, arp::kStyles, detents);
}

static i32 centre(u32 choice, u32 choices) {
    const u32 width = 0x7fffffffu / choices;
    return static_cast<i32>(choice * width + width / 2);
}

// STYLE's labels in definition.json, in knob order.
static std::vector<std::string> definition_styles() {
    std::string path = __FILE__;
    path = path.substr(0, path.find_last_of("/\\")) + "/../definition.json";
    std::ifstream file(path);
    require(file.good());
    std::stringstream text;
    text << file.rdbuf();
    const std::string s = text.str();
    const size_t style = s.find("\"id\": \"style\"");
    const size_t open = s.find('[', style), close = s.find(']', open);
    std::vector<std::string> out;
    require(style != std::string::npos && open != std::string::npos && close != std::string::npos);
    for (size_t q = s.find("\"label\"", open); q < close; q = s.find("\"label\"", q + 1)) {
        const size_t start = s.find('"', s.find(':', q) + 1), end = s.find('"', start + 1);
        require(start < end && end < close);
        out.push_back(s.substr(start + 1, end - start - 1));
    }
    return out;
}

// A project saved with 1.0 (seven styles) loads, shows and edits its STYLE
// the same way through the SDK's enum editor: from the first detent either
// way the knob moves to the neighbouring choice it shows, and the word it
// stores reloads as that choice.
static void saved_styles() {
    // The definition, the header and the code agree on the knob order.
    const std::vector<std::string> labels = definition_styles();
    require(labels.size() == arp::kStyles);
    for (u32 slot = 0; slot < arp::kStyles; ++slot) require(style_caption(centre(slot, arp::kStyles)) == shown(labels[slot]));
    const u32 legacy[7] = {arp::Up, arp::Down, arp::UpDown, arp::DownUp, arp::Order, arp::Random, arp::Chord};
    std::vector<i32> words;
    for (u32 i = 0; i < 7; ++i) words.push_back(centre(i, 7));  // turned in 1.0
    words.push_back(static_cast<i32>(0.071429 * 2147483647.0));        // 1.0's untouched default
    words.push_back(static_cast<i32>(0.071429 * 2147483647.0 + 0.5));
    for (u32 w = 0; w < words.size(); ++w) {
        const u32 pattern = w < 7 ? legacy[w] : arp::Up;
        const u32 slot = arp::style_slot(pattern);
        Host old;
        old.controls.value[1] = words[w];
        // Loading: it plays and shows its 1.0 pattern.
        require(arp::read_params(old.controls).style == pattern);
        require(style_caption(words[w]) == shown(labels[slot]));
        // The SDK's editor places the old word in the same slot the player reads.
        require(player::choice(words[w], arp::kStyles) == slot);
        // The first detent each way, then saving and reloading that word.
        for (i32 detents : {1, -1, 3, -3}) {
            const i32 edited = turn(words[w], detents);
            const i32 want = std::max(0, std::min(static_cast<i32>(arp::kStyles) - 1, static_cast<i32>(slot) + detents));
            require(edited == centre(static_cast<u32>(want), arp::kStyles));
            Host reloaded;
            reloaded.controls.value[1] = edited;
            require(arp::read_params(reloaded.controls).style == arp::kStyleOrder[want]);
            require(style_caption(edited) == shown(labels[want]));  // the neighbour the knob showed
        }
    }
    // From a 1.0 DOWN, one detent clockwise is STD- and one counterclockwise STU-:
    // the choices shown next to it.
    require(style_caption(turn(centre(1, 7), 1)) == "std-" && style_caption(turn(centre(1, 7), -1)) == "stu-");
    // Every 1.1 choice steps to its neighbours, and its default is UP.
    for (u32 slot = 0; slot < arp::kStyles; ++slot) {
        const i32 word = centre(slot, arp::kStyles);
        if (slot + 1 < arp::kStyles) require(turn(word, 1) == centre(slot + 1, arp::kStyles));
        if (slot) require(turn(word, -1) == centre(slot - 1, arp::kStyles));
    }
    Host fresh;
    fresh.controls.value[1] = static_cast<i32>(0.075 * 2147483647.0 + 0.5);
    require(arp::read_params(fresh.controls).style == arp::Up);
}

// The v1 player used the upper 15 bits of a positive word for each choice.
static void control_boundaries() {
    const u32 counts[] = {9, 20, 4, 19, 16, 17, 16, 41};
    for (u32 slot = 0; slot < 8; ++slot) {
        const u32 count = counts[slot];
        require(arp::params::kTable[slot].count == count);
        for (u32 i = 1; i < count; ++i) {
            const i32 edge = static_cast<i32>(((i * 32768 + count - 1) / count) << 16);
            for (i32 word : {edge - 1, edge}) {
                Host h;
                h.controls.value[slot] = word;
                const arp::params::Values v{h.controls.value};
                const u32 choices[] = {static_cast<u32>(v.rate()), static_cast<u32>(v.style()),
                                       static_cast<u32>(v.octave()), static_cast<u32>(v.gate()),
                                       static_cast<u32>(v.steps()), static_cast<u32>(v.hits()),
                                       static_cast<u32>(v.rotate()), static_cast<u32>(v.chance())};
                const u32 expected = word == edge ? i : i - 1;
                require(choices[slot] == expected);
                const i32 turn = word == edge ? -1 : 1;
                require(opxy::parameters::EnumStepper::turn(word, count, turn) ==
                        centre(word == edge ? i - 1 : i, count));
            }
        }
    }
}

int main() {
    static_assert(sizeof(arp::State) <= player::state_bytes, "State fits the SDK's area");
    euclid();
    parameters_clamp();
    control_boundaries();
    first_note_is_prompt();
    chord_sets_the_first_note();
    step_sequenced_chord();
    rates_and_event_drains();
    gates();
    styles();
    saved_styles();
    shared_patterns();
    chord_of_eight();
    chance();
    cleanup();
    parked_tones_never_sound();
    live_edits();
    screen();
    std::puts("euclid_arp: all checks passed");
    return 0;
}
