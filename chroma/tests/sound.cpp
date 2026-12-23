// Chroma's own checks, compiled for the host and run by
// python sdk.py test --machine <folder>: every choice of effects stays bounded
// and sounds, the working level can fall safely, and memory fits.
#include "../fx.cpp"
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
const opxy::i32 kWordHalf = 1073741824;
const double kStartStep = 0.02;  // 0.0265 on vibe and 0.023 on cass when the fade stopped short
const double kHowlBurst = 1.0;  // 16 before the blend, 0.15 after
opxy::i32 enum_word(unsigned choice, unsigned count) {
    const unsigned bucket = 0x7fffffffu / count;
    return static_cast<opxy::i32>(choice * bucket + bucket / 2);
}
struct Result { double peak, rms; };
// A mono square in bursts, as notes on a send: some loud, some quiet.
Result run(std::vector<opxy::i32>& memory, const opxy::i32* words, unsigned blocks, double scale) {
    chroma::State state = chroma::State();
    chroma::initialize(state);
    const opxy::Transport transport = {1200, 0, true};
    opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
    double peak = 0, power = 0;
    for (unsigned b = 0; b < blocks; ++b) {
        const bool on = (b / 200) % 2 == 0;
        for (unsigned i = 0; i < opxy::block_frames; ++i) {
            const opxy::i32 in = on ? (((b * 64 + i) % 180 < 90) ? 1 : -1) * static_cast<opxy::i32>(kWordHalf * scale) : 0;
            left[i] = right[i] = in;
        }
        chroma::process(state, opxy::Buffer{memory.data(), static_cast<opxy::u32>(memory.size())}, transport, left, right, words);
        if (b < 40) continue;
        for (unsigned i = 0; i < opxy::block_frames; ++i) {
            const double a = left[i] / 2147483648.0, c = right[i] / 2147483648.0;
            if (std::fabs(a) > peak) peak = std::fabs(a);
            if (std::fabs(c) > peak) peak = std::fabs(c);
            power += (a * a + c * c) / 2;
        }
    }
    Result r = {peak, std::sqrt(power / (blocks * 64))};
    return r;
}
}

int main() {
    std::vector<opxy::i32> memory(chroma::kBufferWords, 0x5a5a5a5a);  // stock never clears it
    bool ok = true;
    // Check both ends of every upper-15-bit bucket against the v1 selector.
    for (unsigned bucket = 0; bucket < 32768; ++bucket) {
        for (unsigned tail = 0; tail <= 65535; tail += 65535) {
            opxy::i32 words[12] = {};
            for (unsigned j = 8; j < 12; ++j) words[j] = static_cast<opxy::i32>((bucket << 16) | tail);
            const chroma::params::Values controls{words};
            const unsigned actual[] = {
                chroma::effect_number(controls.characterFx()), chroma::effect_number(controls.movementFx()),
                chroma::effect_number(controls.diffuseFx()), chroma::effect_number(controls.textureFx())
            };
            for (unsigned j = 0; j < 4; ++j) {
                const unsigned count = j == 3 ? 8 : 6;
                const unsigned choice = (bucket * count) >> 15;
                if (actual[j] != (choice + 1 == count ? 0 : choice + 1)) {
                    std::printf("FAIL effect selection changed for module %u in bucket %u.\n", j, bucket);
                    return 1;
                }
            }
        }
    }
    // Nothing clears a line, so nothing left in the buffer may reach the output:
    // over zeros, 0x5a5a5a5a and noise, the same notes come out the same, through
    // a crescendo that drops the working level again and again, with every
    // effect that has a line started, switched away and started again.
    {
        const unsigned lined[9][2] = {{1, 0}, {1, 1}, {1, 4}, {2, 0}, {2, 1}, {2, 2}, {2, 3}, {2, 4}, {3, 4}};
        for (unsigned n = 0; n < 10; ++n) {
            std::vector<opxy::i32> outputs[3];
            for (unsigned fill = 0; fill < 3; ++fill) {
                std::vector<opxy::i32> buffer(chroma::kBufferWords, fill == 1 ? 0x5a5a5a5a : 0);
                opxy::u32 noise = 12345;
                if (fill == 2)
                    for (opxy::i32& word : buffer) word = static_cast<opxy::i32>(noise = noise * 1664525u + 1013904223u);
                chroma::State state = chroma::State();
                chroma::initialize(state);
                const opxy::Transport transport = {1200, 0, true};
                opxy::i32 words[12] = {kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf / 2, 0, 0, 0, 0};
                const unsigned module = n < 9 ? lined[n][0] : 3, effect = n < 9 ? lined[n][1] : 5;  // the last: worn
                words[8 + module] = enum_word(effect, chroma::kChoices[module]);
                double level = 1e-6;
                for (unsigned b = 0; b < 700; ++b) {
                    if (b % 3 == 0 && level < 0.4) level *= 2;
                    if (b == 60) words[8 + module] = enum_word(chroma::kChoices[module] - 1, chroma::kChoices[module]);
                    if (b == 64) words[8 + module] = enum_word(effect, chroma::kChoices[module]);
                    if (b >= 100 && b < 140) words[6] = static_cast<opxy::i32>(kWordHalf / 40 * (b - 100) + kWordHalf);  // Time turned up
                    opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
                    for (unsigned i = 0; i < opxy::block_frames; ++i)
                        left[i] = right[i] = static_cast<opxy::i32>(((b * 64 + i) % 90 < 45 ? level : -level) * 2147483647.0);
                    chroma::process(state, opxy::Buffer{buffer.data(), static_cast<opxy::u32>(buffer.size())}, transport, left, right, words);
                    outputs[fill].insert(outputs[fill].end(), left, left + opxy::block_frames);
                    outputs[fill].insert(outputs[fill].end(), right, right + opxy::block_frames);
                }
            }
            if (outputs[1] != outputs[0] || outputs[2] != outputs[0]) { std::printf("FAIL effect %u of module %u: what the buffer held before reaches the output\n", n < 9 ? lined[n][1] : 5, n < 9 ? lined[n][0] : 3); ok = false; }
        }
    }
    std::printf("Memory %u words; bufferBytes %u; State %u bytes\n", chroma::kMemoryWords, chroma::kBufferWords * 4, static_cast<unsigned>(sizeof(chroma::State)));
    const opxy::i32 settings[3] = {0, kWordHalf, 0x7fffffff};
    // Every effect alone at each setting, loud and very quiet: bounded, and sounding.
    for (unsigned module = 0; module < 4; ++module)
        for (unsigned effect = 1; effect < chroma::kChoices[module]; ++effect)
            for (opxy::i32 setting : settings)
                for (double scale : {0.9, 0.0005}) {
                    opxy::i32 words[12] = {setting, setting, setting, setting, setting, setting, setting, setting, 0, 0, 0, 0};
                    words[8 + module] = enum_word(effect, chroma::kChoices[module]);
                    const Result r = run(memory, words, 400, scale);
                    if (r.peak > 0.51 || r.rms != r.rms || r.rms < scale * 0.002) {
                        std::printf("FAIL module %u effect %u setting %d scale %f: peak %f rms %f\n", module, effect, setting, scale, r.peak, r.rms);
                        ok = false;
                    }
                }
    // Every combination at the heaviest and at the middle: bounded and sounding.
    for (unsigned a = 0; a < 6; ++a)
        for (unsigned b = 0; b < 6; ++b)
            for (unsigned c = 0; c < 6; ++c)
                for (unsigned d = 0; d < 8; ++d) {
                    if ((a + b * 3 + c * 5 + d * 7) % 11) continue;  // an even sample of the 1,728
                    const opxy::i32 words[12] = {kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf,
                                                 enum_word(a, 6), enum_word(b, 6), enum_word(c, 6), enum_word(d, 8)};
                    const Result r = run(memory, words, 300, 0.5);
                    if (r.peak > 0.51 || r.rms != r.rms || r.rms < 0.001) {
                        std::printf("FAIL effects %u %u %u %u: peak %f rms %f\n", a, b, c, d, r.peak, r.rms);
                        ok = false;
                    }
                }
    // A quiet send, then a far louder one: the working level falls and nothing jumps out of bounds.
    {
        chroma::State state = chroma::State();
        chroma::initialize(state);
        const opxy::Transport transport = {1200, 0, true};
        const opxy::i32 words[12] = {kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, 0, 0, enum_word(1, 6), 0};
        opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
        double peak = 0;
        for (unsigned b = 0; b < 1200; ++b) {
            const double scale = b < 400 ? 0.001 : b < 800 ? 0.05 : 0.9;
            for (unsigned i = 0; i < opxy::block_frames; ++i) left[i] = right[i] = (((b * 64 + i) % 180 < 90) ? 1 : -1) * static_cast<opxy::i32>(kWordHalf * scale);
            chroma::process(state, opxy::Buffer{memory.data(), static_cast<opxy::u32>(memory.size())}, transport, left, right, words);
            for (unsigned i = 0; i < opxy::block_frames; ++i) {
                const double a = std::fabs(left[i] / 2147483648.0);
                if (a > peak) peak = a;
            }
        }
        if (peak > 0.51) { std::printf("FAIL the level's fall: peak %f\n", peak); ok = false; }
    }
    // A clipped send reaching exactly -1.0, from the first block and after a quiet one: the
    // working level falls all the way, and it sounds like a send just under full scale.
    for (unsigned quiet = 0; quiet < 2; ++quiet) {
        double rms[2] = {0, 0}, peak = 0;
        opxy::u32 lift[2] = {0, 0};
        for (unsigned full = 0; full < 2; ++full) {
            chroma::State state = chroma::State();
            chroma::initialize(state);
            const opxy::Transport transport = {1200, 0, true};
            const opxy::i32 words[12] = {kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, 0, 0, enum_word(1, 6), 0};
            opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
            double power = 0;
            for (unsigned b = 0; b < 600; ++b) {
                for (unsigned i = 0; i < opxy::block_frames; ++i) {
                    // Clipped only below, and in every block: +0.6 against -1.0, or against -0.95.
                    const bool up = (b * 64 + i) % 40 < 20;
                    opxy::i32 in = up ? 1288490189 : full ? static_cast<opxy::i32>(0x80000000u) : -2040109465;
                    if (quiet && b < 200) in = up ? 2147483 : -2147483;  // -60 dB first
                    left[i] = right[i] = in;
                }
                chroma::process(state, opxy::Buffer{memory.data(), static_cast<opxy::u32>(memory.size())}, transport, left, right, words);
                if (b < 300) continue;
                for (unsigned i = 0; i < opxy::block_frames; ++i) {
                    const double a = left[i] / 2147483648.0, c = right[i] / 2147483648.0;
                    if (std::fabs(a) > peak) peak = std::fabs(a);
                    if (std::fabs(c) > peak) peak = std::fabs(c);
                    power += (a * a + c * c) / 2;
                }
            }
            rms[full] = std::sqrt(power / (300 * 64));
            lift[full] = state.lift;
        }
        if (lift[1] != 0 || peak > 0.51 || rms[1] != rms[1] || rms[1] < rms[0] * 0.5 || rms[1] > rms[0] * 2) {
            std::printf("FAIL a full-scale send%s: working shift %u, peak %f, rms %f against %f just under\n", quiet ? " after a quiet one" : "", lift[1], peak, rms[1], rms[0]);
            ok = false;
        }
    }
    // A wet signal swinging against a hot input: a blend reaches it, with no dry left over.
    if (std::abs(chroma::blend(1717986918, -1073741824, 0x7fffffff) + 1073741824) > 4) { std::puts("FAIL a full blend leaves dry signal"); ok = false; }
    // A hot sweep through Howl, high in its range: it must not burst into high frequencies.
    {
        chroma::State state = chroma::State();
        chroma::initialize(state);
        const opxy::Transport transport = {1200, 0, true};
        const opxy::i32 tilt = 1610612736;  // 75%
        const opxy::i32 words[12] = {0x7fffffff, 0, 0, kWordHalf, tilt, kWordHalf, kWordHalf, 0, enum_word(3, 6), enum_word(5, 6), enum_word(5, 6), enum_word(7, 8)};
        opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
        double phase = 0, last = 0, last1 = 0, last2 = 0, power = 0, edges = 0, worst = 0;
        for (unsigned b = 0; b < 4000; ++b) {
            for (unsigned i = 0; i < opxy::block_frames; ++i) {
                phase += 2 * 3.14159265358979 * (100 + 4000.0 * b / 4000) / 44100;
                left[i] = right[i] = static_cast<opxy::i32>(std::sin(phase) * 0.8 * 2147483647.0);
            }
            chroma::process(state, opxy::Buffer{memory.data(), static_cast<opxy::u32>(memory.size())}, transport, left, right, words);
            for (unsigned i = 0; i < opxy::block_frames; ++i) {
                const double a = left[i] / 2147483648.0;
                const double third = a - 3 * last + 3 * last1 - last2;  // what's left is mostly the top octaves
                last2 = last1;
                last1 = last;
                last = a;
                power += a * a;
                edges += third * third;
            }
            if (b % 16 == 15) {
                if (b > 64 && power > 1e-3 && edges / power > worst) worst = edges / power;
                power = edges = 0;
            }
        }
        std::printf("Howl's worst high-frequency share on a hot sweep: %.3f\n", worst);
        if (worst > kHowlBurst) { std::puts("FAIL Howl bursts into high frequencies on a hot send"); ok = false; }
    }
    // Notes, then silence with Amount turned: Howl's filter must die away, at every Tilt and Amount.
    // Its tuning once overflowed on the device, not here, unless built with -fwrapv.
    for (double amount : {0.3, 0.6, 1.0})
        for (double tilt : {0.25, 0.5, 0.75, 1.0}) {
            chroma::State state = chroma::State();
            chroma::initialize(state);
            const opxy::Transport transport = {1200, 0, true};
            opxy::i32 words[12] = {static_cast<opxy::i32>(amount * 2147483647.0), 0, 0, kWordHalf, static_cast<opxy::i32>(tilt * 2147483647.0), kWordHalf, kWordHalf, 0, enum_word(3, 6), enum_word(5, 6), enum_word(5, 6), enum_word(7, 8)};
            opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
            double phase = 0, peak = 0;
            for (unsigned b = 0; b < 8000; ++b) {
                for (unsigned i = 0; i < opxy::block_frames; ++i) {
                    phase += 2 * 3.14159265358979 * 440 / 44100;
                    left[i] = right[i] = b < 400 ? static_cast<opxy::i32>(std::sin(phase) * 0.5 * 2147483647.0) : 0;
                }
                if (b > 2000 && b < 3000) words[0] = static_cast<opxy::i32>(amount * (0.75 + 0.25 * std::sin(b * 0.01)) * 2147483647.0);
                chroma::process(state, opxy::Buffer{memory.data(), static_cast<opxy::u32>(memory.size())}, transport, left, right, words);
                if (b < 1000) continue;
                for (unsigned i = 0; i < opxy::block_frames; ++i) {
                    if (std::fabs(left[i] / 2147483648.0) > peak) peak = std::fabs(left[i] / 2147483648.0);
                    if (std::fabs(right[i] / 2147483648.0) > peak) peak = std::fabs(right[i] / 2147483648.0);
                }
            }
            if (peak > 0.0001) { std::printf("FAIL Howl sounds in silence at Amount %.2f, Tilt %.2f: peak %f\n", amount, tilt, peak); ok = false; }
        }
    // Settings it was filmed screaming at on the device, about 5.4 kHz: Tilt +100, trem 97 at full rate, cloud 0,
    // press 0, Drift 54, and Amount turned up and down with no notes. It needed the turning to start.
    {
        chroma::State state = chroma::State();
        chroma::initialize(state);
        const opxy::Transport transport = {1200, 0, true};
        opxy::i32 words[12] = {kWordHalf, static_cast<opxy::i32>(0.97 * 2147483647.0), 0, 0, 0x7fffffff, 0x7fffffff, static_cast<opxy::i32>(0.43 * 2147483647.0), static_cast<opxy::i32>(0.54 * 2147483647.0), enum_word(3, 6), enum_word(3, 6), enum_word(0, 6), enum_word(3, 8)};
        opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
        double phase = 0, peak = 0;
        for (unsigned b = 0; b < 14000; ++b) {
            for (unsigned i = 0; i < opxy::block_frames; ++i) {
                phase += 2 * 3.14159265358979 * 220 / 44100;
                left[i] = right[i] = b < 300 ? static_cast<opxy::i32>(std::sin(phase) * 0.3 * 2147483647.0) : 0;
            }
            words[0] = static_cast<opxy::i32>((0.62 + 0.26 * std::sin(b * 2 * 3.14159265358979 / 500)) * 2147483647.0);
            chroma::process(state, opxy::Buffer{memory.data(), static_cast<opxy::u32>(memory.size())}, transport, left, right, words);
            if (b < 1000) continue;
            for (unsigned i = 0; i < opxy::block_frames; ++i) {
                if (std::fabs(left[i] / 2147483648.0) > peak) peak = std::fabs(left[i] / 2147483648.0);
                if (std::fabs(right[i] / 2147483648.0) > peak) peak = std::fabs(right[i] / 2147483648.0);
            }
        }
        if (peak > 0.0001) { std::printf("FAIL Howl screams at the filmed settings: peak %f\n", peak); ok = false; }
    }
    // Swell on a held saw chord: once it's open it stays open. And a new note still fades in.
    {
        chroma::State state = chroma::State();
        chroma::initialize(state);
        const opxy::Transport transport = {1200, 0, true};
        const opxy::i32 words[12] = {0x7fffffff, 0, 0, kWordHalf, kWordHalf, kWordHalf, kWordHalf, 0, enum_word(4, 6), enum_word(5, 6), enum_word(5, 6), enum_word(7, 8)};
        opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
        const double freq[4] = {110, 110.7, 165, 220.5};
        double phase[4] = {0, 0, 0, 0}, quietest = 1, first_block = 0, first_in = 0;
        for (unsigned b = 0; b < 8000; ++b) {
            double in_power = 0;
            for (unsigned i = 0; i < opxy::block_frames; ++i) {
                double v = 0;
                for (int k = 0; k < 4 && b >= 100; ++k) {
                    phase[k] += freq[k] / 44100;
                    if (phase[k] >= 1) phase[k] -= 1;
                    v += (2 * phase[k] - 1) * 0.15;
                }
                in_power += v * v;
                left[i] = right[i] = static_cast<opxy::i32>(v * 2147483647.0);
            }
            chroma::process(state, opxy::Buffer{memory.data(), static_cast<opxy::u32>(memory.size())}, transport, left, right, words);
            double out_power = 0;
            for (unsigned i = 0; i < opxy::block_frames; ++i) out_power += std::pow(left[i] / 2147483648.0, 2);
            if (b == 103) { first_block = out_power; first_in = in_power; }  // the effect has started by now
            if (b > 1500 && in_power > 1e-3 && out_power / in_power < quietest) quietest = out_power / in_power;
        }
        if (quietest < 0.01) { std::printf("FAIL Swell cuts out on a held chord: %f of the input's power\n", quietest); ok = false; }
        if (first_block > first_in * 0.01) { std::puts("FAIL Swell no longer fades a note in"); ok = false; }
    }
    // An effect starting under a soft tone, as after an engine reset: its fade must not step.
    for (unsigned module = 1; module < 4; ++module)
        for (unsigned effect = 0; effect + 1 < chroma::kChoices[module]; ++effect) {
            // Not diffuse, whose repeats build slowly; twin, longer than the fade; pitch's grains; radio's noise, which jumps by design.
            if (module == 2 || (module == 1 && (effect == 1 || effect == 4)) || (module == 3 && effect == 6)) continue;
            chroma::State state = chroma::State();
            chroma::initialize(state);
            const opxy::Transport transport = {1200, 0, true};
            opxy::i32 words[12] = {kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, kWordHalf, 0, enum_word(5, 6), enum_word(5, 6), enum_word(5, 6), enum_word(7, 8)};
            words[module] = 0x7fffffff;
            words[8 + module] = enum_word(effect, chroma::kChoices[module]);
            opxy::i32 left[opxy::block_frames], right[opxy::block_frames];
            double phase = 0, last = 0, jump = 0;
            int at = 0;
            for (unsigned b = 0; b < 40; ++b) {
                for (unsigned i = 0; i < opxy::block_frames; ++i) {
                    phase += 2 * 3.14159265358979 * 220 / 44100;
                    left[i] = right[i] = static_cast<opxy::i32>(std::sin(phase) * std::fmin(1.0, (b * 64.0 + i) / 200) * 0.2 * 2147483647.0);
                }
                chroma::process(state, opxy::Buffer{memory.data(), static_cast<opxy::u32>(memory.size())}, transport, left, right, words);
                for (unsigned i = 0; i < opxy::block_frames; ++i) {
                    const double a = left[i] / 2147483648.0;
                    if (std::fabs(a - last) > jump) { jump = std::fabs(a - last); at = static_cast<int>(b * 64 + i); }
                    last = a;
                }
            }
            if (jump > kStartStep) { std::printf("FAIL module %u effect %u steps %.4f as it starts, at sample %d\n", module, effect, jump, at); ok = false; }
        }
    // An effect fails silently if its buffer is short: keep definition.json in step (bufferBytes).
    if (chroma::kBufferWords * 4 != 328588) { std::printf("FAIL bufferBytes is now %u\n", chroma::kBufferWords * 4); ok = false; }
    if (ok) std::puts("PASS every effect bounded and sounding at every level");
    return ok ? 0 : 1;
}
