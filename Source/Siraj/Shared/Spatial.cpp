#include "Spatial.h"
#include "RoundGame.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace siraj {
namespace ringside {

// World voices run through a camera-relative ear model and first reflections.
// Interface cues stay centered. The score has a separate room and volume
// path so either bus can be muted without spilling into the other one.

constexpr int rate = 48000;
constexpr float period = 1.f / rate;
constexpr float samplesPerMeter = rate / 343.f;

struct Stereo {
    float l = 0, r = 0;
    Stereo operator+(Stereo v) const { return {l + v.l, r + v.r}; }
    Stereo operator*(float k) const { return {l * k, r * k}; }
    void operator+=(Stereo v) { l += v.l; r += v.r; }
};

// Long quiet passages must not leave denormal filter histories on hosts
// that preserve subnormal floating-point numbers.
inline float clean(float value) {
    return std::abs(value) < 1.e-23f ? 0.f : value;
}

inline float follow(float& value, float target, float k) {
    value = clean(value + (target - value) * k);
    return value;
}

inline float noise(Rand& stream) {
    return stream.real(-1.f, 1.f);
}

// Time to the first crest in seconds, then a steep attack or a softer shoulder.
// The inverse fourth power keeps a short residual tail on leather and wood.
inline float strikeEnv(float t, float rise, float decay) {
    if (t < 0.f) return 0.f;
    const float u = 1.f + t * (.25f / decay);
    return std::min(t / rise, 1.f) / sq(sq(u));
}

inline float swell(float t, float start, float crest, float end) {
    return smooth((t - start) / (crest - start)) * smooth((end - t) / (end - crest));
}

inline float cycleSin(float& phase, float hz) {
    phase += hz * period;
    if (phase >= 1.f) phase -= 1.f;
    return std::sin(phase * tau);
}

struct Pole {
    float value = 0;
    float tick(float x, float k) { return follow(value, x, k); }
};

// A modal resonator for struck bodies and free strings. Rotate a complex
// amplitude so the decay time is independent of the fundamental.
struct Mode {
    float x = 0, y = 0, cs = 1, sn = 0;
    void tune(float hz, float level, float decay, float phase = 0.f) {
        const float k = std::exp(-period / decay);
        cs = k * std::cos(tau * period * hz);
        sn = k * std::sin(tau * period * hz);
        x = level * std::cos(phase);
        y = level * std::sin(phase);
    }
    float tick() {
        const float next = cs * x - sn * y;
        y = sn * x + cs * y;
        x = next;
        return y;
    }
};

// Retire inaudible modes at a control rate. This bounds CPU cost as the
// harmonics die out, without rendering a denormal exponential tail.
inline float ringModes(Mode* modes, int& count, int frame) {
    if ((frame & 255) == 0) {
        for (int i = 0; i < count;) {
            if (sq(modes[i].x) + sq(modes[i].y) < 1.e-18f) {
                count -= 1;
                modes[i] = modes[count];
            } else ++i;
        }
    }
    float signal = 0;
    for (int i = 0; i < count; ++i) signal += modes[i].tick();
    return signal;
}

// Peak-normalized bandpass with adjustable bandwidth for voice formants.
struct Band {
    float b = 0, a1 = 0, a2 = 0, d1 = 0, d2 = 0;
    void tune(float hz, float bandwidth) {
        const float w = tau * period * hz;
        const float k = std::sin(w) * bandwidth / (2.f * hz);
        const float inv = 1.f / (1.f + k);
        b = k * inv;
        a1 = 2.f * std::cos(w) * inv;
        a2 = (k - 1.f) * inv;
    }
    float tick(float x) {
        const float y = b * x + d1;
        d1 = a1 * y + d2;
        d2 = a2 * y - b * x;
        return y;
    }
};

struct Room {
    float width, depth, ceiling; // half spans, then height above the ground
    float walls, roof, floor, feedback, highCut, wet;
};

Room acoustics(Venue venue) {
    switch (venue) {
        case Venue::Gym:     return {8, 9, 9.6f, .49f, .28f, .40f, .67f, .31f, .23f};
        case Venue::Garage:  return {13, 10, 5.7f, .63f, .46f, .47f, .73f, .39f, .28f};
        case Venue::Rooftop: return {10, 10, 0, .07f, 0, .32f, .28f, .22f, .09f};
        case Venue::Arena:   return {17, 17, 14, .39f, .43f, .38f, .81f, .24f, .33f};
    }
    return acoustics(Venue::Gym);
}

struct Listener {
    V eye{}, forward{0,1,0}, side{1,0,0}, vertical{0,0,1};
    Room room = acoustics(Venue::Gym);
    bool headphones = true, outside = false;
    // Borrow the camera colliders for sync only. A street includes hundreds
    // of objects, so a fixed-size prefix would miss entire blocks.
    const std::vector<Solid>* solids = nullptr;

    bool obscured(V point) const {
        if (!solids) return false;
        const V ray = point - eye;
        for (const Solid& box : *solids) {
            const V a = eye - box.center;
            if (std::abs(a.x) > box.half.x + std::abs(ray.x) ||
                std::abs(a.y) > box.half.y + std::abs(ray.y)) continue;
            // The waist-high collision boundary along the quay is an open rail.
            if (outside && box.half.z < .8f && std::max(box.half.x,box.half.y) > 45.f) continue;
            float enter = 0, leave = 1;
            auto slab = [&](float start, float along, float half) {
                if (std::abs(along) < .00001f) return std::abs(start) < half;
                const float n = (-half - start) / along;
                const float f = (half - start) / along;
                enter = std::max(enter,std::min(n,f));
                leave = std::min(leave,std::max(n,f));
                return enter < leave;
            };
            if (!slab(a.x,ray.x,box.half.x) || !slab(a.y,ray.y,box.half.y)
                || !slab(a.z,ray.z,box.half.z)) continue;
            // A foot touching the canvas, or a rattle inside the entrance,
            // must not be muffled by the surface that produced it.
            if (enter > .008f && leave < .992f && leave - enter > .006f) return true;
        }
        return false;
    }

    void aim(const View& view) {
        eye = std::isfinite(len2(view.eye)) ? view.eye : V{};
        const V aimVector = view.target - eye;
        forward = std::isfinite(len2(aimVector)) ? unit(aimVector) : V{0,1,0};
        side = unit(cross(forward, up), {1,0,0});
        vertical = cross(side, forward);
    }
};

struct Ear {
    struct Response {
        float delay = 2, gain = 1, shade = 1, pinna = 0, notch = 3, shoulder = 0;
    };
    Response now{}, goal{};
    Pole head;
    void set(float lateral, float elevation, float rear, float distanceGain,
             bool headphones, bool fresh) {
        Response p;
        if (headphones) {
            // Sound wraps around an 8.75 cm radius head. Below the shadow
            // frequency the two ears still share most of the low end.
            const float shadow = std::max(-lateral, 0.f);
            p.delay += .0875f * samplesPerMeter * (shadow + std::asin(shadow));
            p.gain = distanceGain * std::sqrt(1.f + .47f * lateral);
            p.shade = 1.f - .84f * std::sqrt(shadow) - .21f * rear;
            p.pinna = .18f + .13f * rear - .05f * shadow;
            p.notch = 2.98f - .91f * elevation + .47f * rear;
            p.shoulder = .098f + .051f * rear;
        } else {
            p.gain = distanceGain * std::sqrt(1.f + .74f * lateral);
        }
        goal = p;
        if (fresh) now = goal;
    }

    template<class History>
    float hear(const History& history) {
        const float d = follow(now.delay, goal.delay, .0023f);
        const float x = history(d);
        const float bass = head.tick(x, .155f);
        const float direct = bass + (x - bass) * follow(now.shade, goal.shade, .0023f);
        const float notch = follow(now.notch, goal.notch, .0023f);
        const float pinna = follow(now.pinna, goal.pinna, .0023f);
        const float shoulder = follow(now.shoulder, goal.shoulder, .0023f);
        // Elevation moves the first pinna notch. The later return travels
        // around the shoulder and is more prominent behind the listener.
        const float ear = direct + now.shade * (pinna * (history(d + notch) - x)
                        + shoulder * (history(d + 22.f + 5.f * notch) - x));
        return ear * follow(now.gain, goal.gain, .0023f);
    }
};

struct Image {
    float lag = 0, targetLag = 0;
    Stereo gain{}, target{};
    void place(const Listener& head, V mirrored, float path, float reflectivity, bool fresh) {
        const V ray = mirrored - head.eye;
        const float length = len(ray);
        targetLag = clamp((length - path) * samplesPerMeter, 9.f, 8050.f);
        const float g = reflectivity * smooth((length - path) * 4.f) / (1.f + .19f * length);
        const float pan = clamp(dot(unit(ray), head.side), -1.f, 1.f);
        target = {g * (1.f - .78f * pan), g * (1.f + .78f * pan)};
        if (fresh) {
            lag = targetLag;
            gain = target;
        }
    }
    template<class History>
    Stereo reflect(const History& history) {
        lag += clamp((targetLag - lag) * .00053f, -.017f, .017f);
        follow(gain.l, target.l, .001f);
        follow(gain.r, target.r, .001f);
        return gain * history(lag);
    }
};

// First-order image sources follow each emitter. A shared history carries the
// ear delays as well as the longer wall returns, including after a hit ends.
struct Path {
    static constexpr int size = 8192;
    float memory[size]{};
    int cursor = 0;
    V position{};
    bool positional = false, openAir = false;
    float reach = 1;
    Ear left, right;
    Stereo balance{1,1};
    Image images[6]{};
    Pole air, dullLeft, dullRight;
    float cutoff = 1, targetCutoff = 1;

    void orient(const Listener& head, bool fresh) {
        if (!positional) return;
        const Room& h = head.room;
        const V v = position - head.eye;
        const V ray = unit(v,head.forward);
        const float distance = len(v);
        const float lateral = clamp(dot(ray, head.side), -1.f, 1.f);
        const float height = clamp(dot(ray, head.vertical), -1.f, 1.f);
        const float behind = std::max(0.f, -dot(ray, head.forward));
        const float falloff = std::max(0.f, distance - 1.25f) / reach;
        const bool blocked = head.obscured(position);
        const float level = (blocked ? .59f : 1.f) / (1.f + falloff * (.14f + .006f * falloff));
        targetCutoff = clamp(.955f / (1.f + .071f * falloff) - .19f * behind, .14f, 1.f);
        if (blocked) targetCutoff *= .31f;
        if (fresh) cutoff = targetCutoff;
        left.set(-lateral, height, behind, level, head.headphones, fresh);
        right.set(lateral, height, behind, level, head.headphones, fresh);

        // Outdoor sounds have no rectangular gym or ring floor to mirror in.
        openAir = head.outside;
        if (openAir) return;
        const V p = position;
        const float floorZ = std::abs(p.x) < ringHalf && std::abs(p.y) < ringHalf ? matZ : 0.f;
        images[0].place(head, {-2.f * h.width - p.x,p.y,p.z}, distance, h.walls, fresh);
        images[1].place(head, { 2.f * h.width - p.x,p.y,p.z}, distance, h.walls, fresh);
        images[2].place(head, {p.x,-2.f * h.depth - p.y,p.z}, distance, h.walls, fresh);
        images[3].place(head, {p.x, 2.f * h.depth - p.y,p.z}, distance, h.walls, fresh);
        images[4].place(head, {p.x,p.y,2.f * h.ceiling - p.z}, distance, h.roof, fresh);
        images[5].place(head, {p.x,p.y,2.f * floorZ - p.z}, distance,
                        h.floor * smooth((p.z - floorZ) * 3.f), fresh);
    }

    void start(const Listener& head, V p, bool inWorld, float pan, float scale = 1.f) {
        cursor = 0;
        position = p;
        reach = scale;
        positional = inWorld;
        balance = {std::sqrt(1.f - pan), std::sqrt(1.f + pan)};
        left = Ear{};
        right = Ear{};
        air = dullLeft = dullRight = Pole{};
        orient(head, true);
    }

    Stereo render(float x) {
        if (!positional) return balance * x;
        memory[cursor & (size - 1)] = air.tick(x, follow(cutoff, targetCutoff, .002f));
        // Reads before this voice began are silence, even on reused slots.
        auto history = [this](float delay) {
            const int offset = static_cast<int>(delay);
            const int i = cursor - offset;
            if (i < 0) return 0.f;
            const float a = memory[i & (size - 1)];
            const float b = i > 0 ? memory[(i - 1) & (size - 1)] : 0.f;
            return a + (b - a) * (delay - float(offset));
        };
        Stereo out{left.hear(history), right.hear(history)};
        if (!openAir) {
            Stereo reflected{};
            for (Image& image : images) reflected += image.reflect(history);
            out.l += dullLeft.tick(reflected.l, .35f);
            out.r += dullRight.tick(reflected.r, .35f);
        }
        if (++cursor == 2 * size) cursor = size;
        return out;
    }
};

template<int frames>
struct Diffuser {
    float line[frames]{};
    int cursor = 0;
    float tick(float x) {
        const float old = line[cursor];
        const float y = old - x * .59f;
        line[cursor] = clean(x + y * .59f);
        if (++cursor == frames) cursor = 0;
        return y;
    }
};

// A damped eight-line feedback network. The Householder reflection preserves
// energy before the venue-specific losses. Music has its own isolated tail.
struct Tail {
    struct Loop {
        float line[2850]{};
        int cursor = 0;
        Pole tone;
    };
    Loop bank[8]{};
    Diffuser<191> a;
    Diffuser<293> b;
    Diffuser<431> c;
    Diffuser<557> d;
    float feedback = .65f, tone = .32f;
    void clear() {
        for (auto& slot : bank) {
            std::fill_n(slot.line,2850,0.f);
            slot.tone = Pole{};
        }
        a = {};
        b = {};
        c = {};
        d = {};
    }
    Stereo process(Stereo x, float decay, float damp) {
        constexpr int length[] = {1201, 1423, 1607, 1861, 2053, 2267, 2551, 2833};
        follow(feedback, decay, .0004f);
        follow(tone, damp, .0004f);
        const float l = c.tick(a.tick(x.l)), r = d.tick(b.tick(x.r));
        const float in[] = {l, r, -r, l, -l, r, -r, -l};
        float y[8]{};
        float mean = 0;
        for (int j = 0; j < 8; ++j) {
            Loop& slot = bank[j];
            y[j] = slot.tone.tick(slot.line[slot.cursor], tone);
            mean += y[j] * .25f;
        }
        for (int j = 0; j < 8; ++j) {
            Loop& slot = bank[j];
            slot.line[slot.cursor] = .5f * in[j] + feedback * (mean - y[j]);
            if (++slot.cursor == length[j]) slot.cursor = 0;
        }
        return {(y[0] + y[2] - y[4] + y[6]) * .52f,
                (y[1] - y[3] + y[5] + y[7]) * .52f};
    }
};

enum class Detail { Usual, Ferry, Rain, Classmates, Street, Wrap, Mitt };
enum class Footing { Wood, Rubber, Canvas, Asphalt, Paving };

Footing streetSurface(V p) {
    // Flush sidewalks, open lanes and the broad quay in Builder::street.
    const float x = std::abs(p.x);
    const bool plaza = p.y >= 42.f || (p.x >= 37.f && p.y >= 29.3f);
    const bool avenue = x < 3.45f || (x > 37.f && x < 43.f)
                     || (p.y > 0 && p.x > -21.2f && p.x < -14.8f);
    const bool cross = std::abs(p.y) < 3.9f || (p.y > 23.7f && p.y < 29.3f)
                    || (p.y > -29.5f && p.y < -23.8f);
    return !plaza && (avenue || cross) ? Footing::Asphalt : Footing::Paving;
}

Footing surfaceAt(V p) {
    if (std::abs(p.x) < 4.14f && std::abs(p.y) < 4.14f && p.z > .3f)
        return Footing::Canvas;
    const bool lane = std::abs(p.x) > 4.45f && p.y < 6.24f
                    && p.y > (p.x < 0 ? -5.9f : -1.78f);
    return lane ? Footing::Rubber : Footing::Wood;
}

struct Contact {
    float pitch, body, slap, palm, flex, tail;
};

Contact contactFor(Sound kind) {
    // Lowest mode (Hz), body, glove surface, air displacement, material, decay.
    switch (kind) {
        case Sound::Glove:   return {112, .36f, .65f, .83f, .24f, .027f};
        case Sound::Kick:    return { 71, .54f, .64f, 1.21f, .37f, .048f};
        case Sound::Blow:    return { 89, .46f, .73f, 1.13f, .33f, .039f};
        case Sound::Counter: return { 63, .62f, .83f, 1.37f, .46f, .055f};
        case Sound::Guard:   return {154, .19f, .42f, .62f, .22f, .021f};
        case Sound::Stomp:   return { 53, .55f, .26f, 1.02f, .68f, .081f};
        default: return {};
    }
}

// All Foley is made from original excitations. Each voice has an independent
// seed so adding a crowd or muting the score cannot change an attack mid-note.
struct Source {
    Rand random{};
    Sound kind = Sound::Step;
    Detail detail = Detail::Usual;
    Footing footing = Footing::Wood;
    int frame = 0, frames = 0, modes = 0;
    float speed = 1, phase = 0, vibrato = 0, tone = 0, gap = 0;
    float flutter = 0, palm = 0, chatter = 0, raspiness = 0;
    float pitches[5]{}, pulses[5]{};
    float fingers = 0;
    int fingerDelay = -1;
    bool quietPage = false;
    int nextClap[5]{};
    int hands = 5;
    Contact hit{};
    Mode body[18]{};
    Band grain[3]{};
    Pole bass, low, mid, high, grit, wind;

    void mode(float frequency, float level, float duration, float start = 0.f) {
        body[modes++].tune(frequency * speed, level, duration / speed, start);
    }

    void vowel(float f1, float f2, float f3, float width) {
        grain[0].tune(f1 * speed, width);
        grain[1].tune(f2 * speed, 1.7f * width);
        grain[2].tune(f3 * speed, 2.4f * width);
    }

    void begin(Sound sound, V point, float pitch, uint32_t seed, Detail what) {
        *this = Source{};
        random.s = seed;
        kind = sound;
        detail = what;
        const bool fixed = kind == Sound::OpeningBell || kind == Sound::EndBell || kind == Sound::Count;
        speed = clamp(pitch, .53f, 1.85f) * (fixed ? random.real(.998f,1.002f) : random.real(.969f,1.031f));
        const float color = random.real(.89f, 1.11f);
        float length = .28f;
        if (what == Detail::Ferry) {
            // A pair of distant, slightly mismatched air horns across the bay.
            length = 3.9f;
            mode(110, .24f, 6);
            mode(111.35f, .065f, 4);
            mode(164.4f, .18f, 6);
            mode(220, .17f, 4);
            mode(329, .086f, 3);
            mode(441, .043f, 2);
        } else if (what == Detail::Wrap) {
            length = .422f;
            gap = random.real(.319f,.331f);
            grain[0].tune(652 * color, 453);
            grain[1].tune(1770 * color, 1097);
            grain[2].tune(3760 * color, 1663);
        } else if (what == Detail::Rain) {
            length = .074f;
            mode(2240.f * color, .17f, .0031f);
            mode(4410.f * color, .09f, .0019f);
        } else switch (kind) {
            case Sound::Step:
                length = .32f;
                footing = what == Detail::Street ? streetSurface(point) : surfaceAt(point);
                gap = random.real(.043f, .081f);
                raspiness = random.real(.14f,.97f);
                tone = random.real(705, 1140);
                if (footing == Footing::Paving) {
                    mode(133 * color, .18f, .025f);
                    mode(282 * color, .104f, .014f);
                    mode(1236 * color, .071f, .008f);
                    mode(2569 * color, .039f, .003f);
                } else if (footing == Footing::Asphalt) {
                    mode(102 * color, .15f, .019f);
                    mode(223 * color, .073f, .012f);
                } else if (footing == Footing::Wood) {
                    mode(114 * color, .21f, .036f);
                    mode(189 * color, .13f, .023f);
                    mode(395 * color, .10f, .014f);
                    mode(862 * color, .047f, .009f, .19f);
                } else if (footing == Footing::Canvas) {
                    mode(72 * color, .234f, .042f);
                    mode(131 * color, .12f, .021f);
                    mode(308 * color, .073f, .017f);
                } else {
                    mode(154 * color, .16f, .021f);
                    mode(297 * color, .073f, .011f);
                }
                grain[0].tune(tone, random.real(64, 138));
                grain[1].tune(random.real(317,514), 226);
                grain[2].tune(random.real(1530,2574), 782);
                break;
            case Sound::Glove:
            case Sound::Blow:
            case Sound::Kick:
            case Sound::Counter:
            case Sound::Guard:
            case Sound::Stomp: {
                // The light coach's mitt has a short, dry slap and little body weight.
                hit = what == Detail::Mitt ? Contact{157,.119f,.74f,.39f,.166f,.016f} : contactFor(kind);
                hit.pitch *= color;
                gap = random.real(.0035f, .0091f);
                if (kind == Sound::Guard) gap *= 1.79f;
                if (kind == Sound::Stomp) gap *= 2.34f;
                raspiness = random.real(.64f,1.23f);
                length = .19f + 5.f * hit.tail;
                const float f = hit.pitch;
                mode(f * 1.58f, hit.flex * .58f, hit.tail * .67f, -.38f);
                mode(f * 2.69f, hit.flex * .34f, hit.tail * .51f, 1.4f);
                mode(f * 4.14f, hit.flex * .26f, hit.tail * .37f);
                mode(f * 6.81f, hit.flex * .18f, hit.tail * .19f, .78f);
                grain[0].tune(random.real(357, 567), 417);
                grain[1].tune(random.real(824, 1362), 676);
                grain[2].tune(random.real(1651, 2603), 1099);
                break;
            }
            case Sound::Cloth:
            case Sound::PageTurn:
            case Sound::Air:
            case Sound::Ink:
                length = kind == Sound::PageTurn ? .46f : .34f;
                gap = random.real(.012f, .046f);
                grain[0].tune(474 * color, 321);
                grain[1].tune(1720 * color, 1214);
                grain[2].tune(3484 * color, 1608);
                tone = random.real(.87f,1.13f);
                break;
            case Sound::Grunt:
                length = .37f;
                tone = random.real(92, 148);
                vowel(494 * color, 1123 * color, 2374, 148);
                raspiness = random.real(.65f,1.26f);
                break;
            case Sound::Breath:
                length = 1.31f;
                tone = random.real(88, 114);
                vowel(478 * color, 1320 * color, 2690, 344);
                break;
            case Sound::Whoop:
                length = 1.04f;
                tone = random.real(202, 265);
                vowel(517 * color, 917, 2040, 294);
                for (int j = 0; j < 5; ++j) {
                    pitches[j] = tone * random.real(.7f,1.26f);
                    pulses[j] = random.real();
                }
                break;
            case Sound::OpeningBell:
            case Sound::EndBell: {
                length = 3.73f;
                // Flexing bronze has split, inharmonic modes. Beating persists
                // after the brief striker noise and the higher modes die away.
                constexpr float partial[] = {
                    463,466.1f,861,865.8f,1233,1240,1719,1725,2077,2090,2657,2692,3415,3491,4380,4933,6087
                };
                constexpr float level[] = {
                    .106f,.068f,.146f,.091f,.089f,.054f,.083f,.041f,.081f,.059f,.073f,.041f,.064f,.044f,.037f,.032f,.023f
                };
                constexpr float decay[] = {
                    .67f,.79f,.68f,.55f,.48f,.27f,.39f,.30f,.36f,.24f,.21f,.17f,.14f,.11f,.094f,.084f,.062f
                };
                for (int i = 0; i < 17; ++i)
                    mode(partial[i], level[i], decay[i], random.real(-pi, pi));
                grain[0].tune(1058,262);
                grain[1].tune(2522,543);
                grain[2].tune(4885,1418);
                break;
            }
            case Sound::Select:
                length = .11f;
                mode(686 * color, .13f, .011f);
                mode(1480 * color, .073f, .006f);
                break;
            case Sound::Confirm:
                length = .31f;
                mode(440, .13f, .052f);
                mode(659.26f, .107f, .067f);
                mode(1324, .035f, .023f);
                break;
            case Sound::Back:
                length = .21f;
                mode(293.66f, .156f, .033f);
                mode(439, .063f, .028f);
                break;
            case Sound::Chime:
                length = .67f;
                mode(880, .156f, .125f);
                mode(1322, .089f, .087f);
                mode(1769, .041f, .071f);
                mode(2674, .023f, .037f);
                break;
            case Sound::Count:
                length = .19f;
                mode(772, .29f, .027f);
                mode(1192, .13f, .014f);
                mode(2047, .08f, .007f);
                break;
            case Sound::Buzz:
                length = .235f;
                mode(146.8f, .16f, .084f);
                mode(155.56f, .137f, .086f);
                mode(297, .05f, .073f);
                mode(459, .046f, .044f);
                break;
            case Sound::Coin:
                length = .59f;
                mode(1638, .116f, .094f);
                mode(2345, .069f, .089f);
                mode(3664, .056f, .057f);
                mode(4672, .037f, .074f);
                break;
            case Sound::Rattle:
                length = 1.14f;
                grain[0].tune(171 * color, 37);
                grain[1].tune(761 * color, 45);
                grain[2].tune(2774 * color, 134);
                break;
            case Sound::Applause:
                length = 2.74f;
                grain[0].tune(812 * color, 534);
                grain[1].tune(1522 * color, 832);
                grain[2].tune(2693 * color, 1282);
                hands = detail == Detail::Classmates ? 2 : 5;
                for (int i = 0; i < hands; ++i) {
                    pitches[i] = random.real(.213f,.414f);
                    nextClap[i] = random.integer(7700);
                }
                break;
        }
        frames = int(length * rate / speed);
    }

    float voiced(float t, float rough) {
        const float y = grit.tick(noise(random), .006f);
        const float hiss = wind.tick(rough, .37f);
        if (kind == Sound::Whoop) {
            // Five voices lift at slightly different times. Each bends through
            // a different vowel range, surrounded by the roar from the seats.
            float section = 0;
            for (int i = 0; i < 5; ++i) {
                const float offset = float(i) * .029f;
                const float call = swell(t,offset,.13f + 1.7f * offset,.59f + 2.9f * offset);
                const float pitch = pitches[i] * (.93f + (.27f + .064f * i) * call + .25f * y);
                const float v = cycleSin(pulses[i],speed * pitch);
                section += call * (.72f * v + .37f * (2.f * v * v - 1.f));
            }
            const float cloud = swell(t,0,.17f,1.f);
            const float x = .17f * section + cloud * (.67f * rough + 1.12f * hiss);
            return .43f * grain[0].tick(x) + .38f * grain[1].tick(x)
                 + .13f * grain[2].tick(x) + .029f * section;
        }

        const bool breathe = kind == Sound::Breath;
        const float open = breathe ? swell(t,.49f,.64f,1.22f) : swell(t,.009f,.054f,.219f);
        const float air = breathe ? .53f * swell(t,0,.179f,.441f) + .81f * open
                        : .97f * swell(t,0,.031f,.168f) + .39f * swell(t,.083f,.119f,.323f);
        const float contour = breathe ? .89f + .17f * open : .72f + .53f * open;
        const float hz = tone * speed * (contour + .056f * cycleSin(vibrato,12.7f) + 1.39f * y);
        phase += hz * period;
        if (phase >= 1.f) {
            phase -= 1.f;
            flutter = random.real(.53f,1.f);
        }
        // Positive opening pressure and the shorter, noisier glottal closure.
        const float pulse = phase < .39f ? .55f * std::sin(phase * pi / .39f)
                          : phase < .61f ? -.96f * std::sin((phase - .39f) * pi / .22f) : 0.f;
        const float throat = pulse * (breathe ? .073f : .91f * raspiness) * (flutter + .47f) * open;
        const float turbulent = (.49f * rough + .91f * hiss) * air * (.89f + 2.7f * y);
        const float x = throat + turbulent;
        const float tone1 = grain[0].tick(x), tone2 = grain[1].tick(x), tone3 = grain[2].tick(x);
        if (breathe) return .63f * tone1 + .41f * tone2 + .19f * tone3 + .059f * turbulent;
        return 1.34f * tone1 + .87f * tone2 + .32f * tone3 + .29f * throat + .061f * turbulent;
    }

    float sample() {
        if (frame >= frames) return 0.f;
        const float t = float(frame) * (period * speed);
        const float white = noise(random);
        const float thud = bass.tick(white, .032f);
        const float lo = low.tick(white, .129f);
        const float m = mid.tick(white, .36f);
        const float h = high.tick(white, .67f);
        const float hiss = h - m;
        const float rasp = m - lo;
        const float bodyNoise = lo - thud;
        const float resonance = ringModes(body,modes,frame);
        float out = 0;
        if (detail == Detail::Ferry) {
            out = (resonance + .098f * thud) * swell(t,0,.44f,3.87f);
        } else if (detail == Detail::Wrap) {
            // Cotton sliding through the fingers brightens as the strip draws
            // tight. Irregular friction, then a small damped catch at the wrist.
            const float drag = swell(t,0,.106f,gap);
            const float taut = swell(t,.128f,.253f,gap + .008f);
            const float weave = clamp(.72f + 6.f * grit.tick(noise(random),.005f),.29f,1.2f);
            const float rub = grain[0].tick(white), grainNoise = grain[1].tick(white);
            const float thread = grain[2].tick(white);
            out = weave * (drag * (.47f * rub + .31f * grainNoise + .25f * bodyNoise)
                         + taut * (.38f * grainNoise + .221f * thread + .082f * hiss))
                + strikeEnv(t - gap,.0023f,.014f) * (.67f * rub + .42f * bodyNoise + .23f * grainNoise);
        } else if (detail == Detail::Rain) {
            out = .39f * resonance + (.72f * hiss + .31f * rasp) * strikeEnv(t,.00015f,.0022f);
        } else switch (kind) {
            case Sound::Step: {
                const bool canvas = footing == Footing::Canvas;
                const bool soft = footing == Footing::Rubber;
                const float heel = strikeEnv(t,.0013f,.012f);
                const float toe = strikeEnv(t - gap,.0038f,.021f);
                const float slip = swell(t,gap*.29f,gap+.028f,gap+.106f);
                const float rubber = grain[0].tick(white);
                const float sole = grain[1].tick(white);
                const float gritNoise = grain[2].tick(white);
                const float scuff = (.82f + 4.f * grit.tick(noise(random),.012f)) * slip;
                const float grip = soft ? .69f : canvas ? .23f : .11f;
                out = resonance * clamp(t * 744.f) + (.82f * thud + .29f * sole) * (heel + .53f * toe)
                    + (heel * .53f + toe * .26f) * (bodyNoise + (canvas || soft ? .18f : .54f) * gritNoise)
                    + scuff * (.126f * sole + .15f * rasp + .13f * bodyNoise
                    + raspiness * grip * rubber + (soft ? .057f : .036f) * hiss);
                if (soft && raspiness > .61f)
                    out += .031f * slip * cycleSin(phase,tone * (.73f + .34f * slip));
                if (footing == Footing::Asphalt)
                    out += scuff * (.37f * gritNoise + .13f * hiss) * (.51f + raspiness);
                if (footing == Footing::Paving)
                    out += (.34f * heel + .63f * toe) * (.53f * hiss + .56f * gritNoise);
                break;
            }
            case Sound::Glove:
            case Sound::Kick:
            case Sound::Blow:
            case Sound::Counter:
            case Sound::Guard:
            case Sound::Stomp: {
                const float bang = strikeEnv(t,.00051f,.0044f);
                const float compression = strikeEnv(t - gap,.0017f,hit.tail * .63f);
                const float mass = strikeEnv(t,.0029f,hit.tail);
                const float flex = strikeEnv(t - gap * 2.07f,.0034f,hit.tail * .53f);
                const float f = hit.pitch * (1.f + 1.48f / sq(1.f + 94.f * t));
                const float slow = cycleSin(phase, f * speed);
                const float fold = grain[0].tick(white);
                const float shell = grain[1].tick(white);
                const float crack = grain[2].tick(white);
                const float bark = .91f * shell + .58f * crack + .42f * rasp;
                const float crunch = .81f * fold + .88f * bodyNoise + .33f * shell;
                out = (.74f * slow + 1.42f * thud) * hit.body * mass
                    + resonance * clamp(t * 705.f)
                    + hit.slap * bang * (1.26f * bark + .49f * hiss) * raspiness
                    + hit.palm * compression * (crunch + .79f * thud)
                    + hit.flex * flex * (.66f * bark + .27f * hiss + 1.16f * bodyNoise);
                if (kind == Sound::Glove)
                    out += strikeEnv(t - .0067f,.00041f,.0071f) * (.53f * crack + .32f * hiss);
                if (kind == Sound::Blow)
                    out += strikeEnv(t - gap * 1.74f,.0013f,.0082f) * (.51f * fold + .53f * bark);
                if (kind == Sound::Guard)
                    out += swell(t,.009f,.024f,.104f) * (.23f * rasp + .11f * hiss)
                         + strikeEnv(t - .024f,.0014f,.008f) * (1.04f * bark + .48f * lo);
                if (kind == Sound::Kick)
                    out += strikeEnv(t - .011f,.00037f,.007f) * (.93f * crack + .39f * hiss + .49f * shell)
                         + swell(t,.018f,.041f,.12f) * (.52f * fold + .38f * thud);
                if (kind == Sound::Counter)
                    out += strikeEnv(t - .019f,.00059f,.006f) * (.53f * rasp + .68f * shell)
                         + strikeEnv(t - .027f,.0067f,.062f) * (.172f * cycleSin(vibrato,49.f) + .81f * thud);
                if (kind == Sound::Stomp)
                    out += strikeEnv(t - .108f,.005f,.068f) * (1.58f * thud + .47f * bodyNoise)
                         + swell(t,.053f,.11f,.29f) * (.12f * rasp + .07f * hiss);
                break;
            }
            case Sound::Air: {
                const float pressure = swell(t,0,.081f * tone,.236f);
                const float pass = swell(t,.037f,.085f,.147f);
                const float whuff = wind.tick(white,.036f + .101f * pass);
                out = (.56f * thud + .46f * whuff + .13f * grain[0].tick(white)) * pressure
                    + (.19f * bodyNoise + .076f * rasp + .024f * hiss) * pass;
                break;
            }
            case Sound::Cloth:
            case Sound::PageTurn:
            case Sound::Ink: {
                const bool ink = kind == Sound::Ink;
                const bool paper = ink || kind == Sound::PageTurn;
                const float flick = swell(t,0,gap,gap + .064f);
                const float turnPage = swell(t,gap,.136f,paper ? .37f : .25f);
                const float wrinkles = clamp(.57f + 6.7f * grit.tick(noise(random), .014f));
                const float shape = .66f * flick + .72f * turnPage;
                const float grainy = grain[0].tick(white) + .45f * grain[2].tick(white);
                const float fibers = .38f * rasp + (paper ? .32f : .13f) * hiss
                                   + .38f * bodyNoise + (paper ? .54f : .32f) * grainy;
                out = shape * fibers * (.21f + .64f * wrinkles);
                if (ink) {
                    const float stroke = .52f + .38f * cycleSin(phase, 23.2f + 66.f * wrinkles);
                    out = (.67f * out + .33f * grain[1].tick(white) * shape) * stroke;
                } else if (paper) {
                    const float fold = strikeEnv(t - .104f,.0016f,.009f);
                    const float layFlat = strikeEnv(t - .247f,.002f,.019f);
                    out = .51f * out + .39f * lo * fold
                        + layFlat * (.31f * lo + .34f * thud + .047f * hiss)
                        + strikeEnv(t - .061f,.0009f,.008f) * (.176f * rasp + .14f * grainy);
                    // Keep the small fold under the opening shots. The full
                    // menu rustle masks Ren's first contact at 112 ms.
                    if (quietPage) out = .29f * wind.tick(out,.104f);
                }
                break;
            }
            case Sound::Grunt:
            case Sound::Whoop:
            case Sound::Breath:
                out = voiced(t, white);
                break;
            case Sound::OpeningBell:
            case Sound::EndBell:
                out = resonance * clamp(t * 770.f)
                    + (strikeEnv(t,.00041f,.008f) + .31f * strikeEnv(t-.023f,.0007f,.0051f))
                    * (.47f * h + .51f * bodyNoise + .87f * grain[0].tick(white)
                      + .64f * grain[1].tick(white) + .48f * grain[2].tick(white));
                break;
            case Sound::Buzz:
            case Sound::Back:
            case Sound::Confirm:
            case Sound::Chime:
            case Sound::Count:
            case Sound::Coin:
            case Sound::Select: {
                const float tick = kind == Sound::Count ? .55f : kind == Sound::Chime ? .087f : .19f;
                out = resonance * clamp(t * 940.f)
                    + tick * strikeEnv(t,.00045f,.0049f) * (.77f * h + lo);
                break;
            }
            case Sound::Rattle: {
                const float travel = swell(t,.018f,.24f,1.01f);
                const float teeth = cycleSin(phase, 11.f + 16.f * travel);
                const float rungs = sq(sq(sq(.5f + .5f * teeth)));
                const float stop = strikeEnv(t - .84f,.001f,.042f);
                const float excitation = white * (travel * (.28f + .86f * rungs) + 1.64f * stop);
                out = 1.16f * grain[0].tick(excitation) + grain[1].tick(excitation)
                    + .74f * grain[2].tick(excitation) + travel * .37f * bodyNoise
                    + stop * 1.21f * thud;
                break;
            }
            case Sound::Applause: {
                // Small asynchronous groups. Hands drift in and out of time,
                // the treble click dies first and a lower cupped tone follows.
                for (int i = 0; i < hands; ++i) {
                    if (frame >= nextClap[i]) {
                        const float strength = random.real(.39f,.93f);
                        palm += strength;
                        chatter += strength * random.real(.57f,.83f);
                        fingerDelay = 121 + random.integer(379);
                        nextClap[i] = frame + int(pitches[i] * rate * random.real(.86f,1.14f));
                    }
                }
                if (fingerDelay > 0 && (fingerDelay -= 1) == 0) fingers += random.real(.19f,.53f);
                const float lead = white * (palm + .61f * fingers);
                const float followThrough = white * chatter;
                const float swellUp = smooth(t * 3.6f) * smooth((2.68f - t) * .79f);
                out = (1.13f * grain[0].tick(followThrough) + .87f * grain[1].tick(lead)
                     + .66f * grain[2].tick(lead) + .45f * palm * hiss
                     + .28f * fingers * rasp + .116f * bodyNoise) * swellUp;
                palm *= .9969f;
                chatter *= .99906f;
                fingers *= .9981f;
                break;
            }
        }
        const float end = smooth(float(frames - frame) * .0038f);
        ++frame;
        return out * end;
    }
};

// Six Nights. A felt upright states the falling fourth. The same figures pass
// between a picked string and two bowed voices as the room fills up.
enum class Part { Upright, Pick, Bow, Skin, Rim, Brush };
enum class Passage { Title, Morning, Lesson, Walkout, Ring, Interval, Decision, Dawn };

struct Direction {
    Passage part = Passage::Title;
    int night = 0, lesson = -1, round = 1, route = -1;
    bool won = false, paid = false, pupil = false, practice = false;
    Venue venue = Venue::Gym;
    float pressure = 0;

    static Direction read(const Game& g, Page scene) {
        Direction d;
        d.night = g.day();
        d.venue = g.hall.venue;
        d.paid = g.career.paid();
        d.won = (scene == Page::Epilogue || scene == Page::AfterBell) ? g.finalWin() : g.bout.winner == 0;
        d.pupil = scene == Page::Epilogue || scene == Page::AfterBell || (scene == Page::Ring && g.bout.fighter[1].actor == 1);
        d.practice = g.bout.practice;
        d.round = g.bout.round;
        int best = 0;
        for (int j = 0; j < 3; ++j) {
            const int lessons = scene == Page::Ring && d.pupil ? g.bout.echo[j] : g.career.taught[j];
            if (lessons > best) {
                best = lessons;
                d.route = j;
            }
        }
        switch (scene) {
            case Page::Opening:
            case Page::Morning:
            case Page::Gym:
            case Page::District:case Page::Visit:case Page::Chart:
            case Page::ClassSelect:
            case Page::Desk:
            case Page::Card:
            case Page::Grade:
                d.part = Passage::Morning;
                break;
            case Page::Lesson:
                d.part = Passage::Lesson;
                d.lesson = g.drill.topic;
                break;
            case Page::Walkout: d.part = Passage::Walkout; break;
            case Page::Ring: {
                d.part = Passage::Ring;
                const auto& p = g.bout.fighter[0];
                const auto& o = g.bout.fighter[1];
                const float health = std::min(p.hp / std::max(1.f,p.maxHp), o.hp / std::max(1.f,o.maxHp));
                const float clock = smooth((24.f - g.bout.remaining) / 18.f);
                const float close = smooth((.61f - health) * 2.21f);
                const float chain = clamp(float(std::max(p.chains,o.chains)) / 4.f);
                d.pressure = d.practice ? .09f : clamp(.13f * float(d.round - 1)
                    + .39f * clock + .49f * close + .22f * chain + .18f * g.bout.reaction);
                break;
            }
            case Page::Break: d.part = Passage::Interval; break;
            case Page::Verdict:
            case Page::Receipt: d.part = Passage::Decision; break;
            case Page::AfterBell: case Page::Epilogue: d.part = Passage::Dawn; break;
            default: break;
        }
        return d;
    }
};

// A fractional delay string with a triangular initial displacement. A short
// all-pass section tunes the fractional part without detuning high notes.
struct String {
    static constexpr int maximum = 1420;
    float wave[maximum]{};
    int size = 0, cursor = 0;
    float last = 0, input = 0, output = 0, ap = 0, loss = 1;

    void pick(float frequency, float decay, Rand& rng) {
        const float exact = clamp(float(rate) / frequency - .5f, 4.f, float(maximum));
        size = int(exact);
        const float fraction = exact - float(size);
        ap = (1.f - fraction) / (1.f + fraction);
        loss = std::exp(-1.f / (frequency * decay));
        cursor = 0;
        const float point = rng.real(.133f, .253f);
        float color = 0, average = 0;
        for (int i = 0; i < size; ++i) {
            const float z = float(i) / float(size);
            const float triangle = z < point ? z / point : (1.f - z) / (1.f - point);
            wave[i] = 1.58f * (triangle - .5f) + .28f * follow(color, noise(rng), .37f);
            average += wave[i];
        }
        average /= float(size);
        for (int i = 0; i < size; ++i) wave[i] -= average;
        last = input = output = wave[size - 1];
    }

    float tick() {
        const float y = wave[cursor];
        const float filtered = .5f * (y + last);
        last = y;
        output = input + ap * (filtered - output);
        input = filtered;
        wave[cursor] = output * loss;
        if (++cursor == size) cursor = 0;
        return y;
    }
};

struct Note {
    Part part = Part::Upright;
    Rand rng{};
    String string;
    Mode partial[38]{};
    Pole dark, felt, rosin;
    Band soundboard, action;
    int age = 0, life = 0, attack = 0, release = 0, count = 0;
    float frequency = 0, angle = 0, second = 0, tremolo = 0, phase = 0;
    float keyNoise = 0, drift = 0, brightness = 0;
    Stereo level{};

    void start(Part timbre, int key, float volume, float duration, float pan, int wait, uint32_t seed) {
        part = timbre;
        rng.s = seed;
        age = -wait;
        count = 0;
        life = int(duration * rate);
        const float pitch = (float(key) - 69.f + rng.real(-.021f,.021f)) / 12.f;
        frequency = 440.f * std::exp2(pitch);
        level = {volume * std::sqrt(1.f - pan), volume * std::sqrt(1.f + pan)};
        dark = felt = rosin = Pole{};
        soundboard = action = Band{};
        keyNoise = rng.real(.71f,1.22f);
        drift = rng.real(.988f,1.011f);
        brightness = rng.real(.39f,.53f);
        angle = phase = 0;
        tremolo = rng.real();
        second = rng.real(0,.1f);
        attack = 114;
        release = std::min(int(.24f * rate), life / 3);
        auto add = [this](float hz, float amount, float decay) {
            partial[count++].tune(hz, amount, decay, rng.real(-.31f,.31f));
        };
        switch (part) {
            case Part::Upright: {
                // Each key couples differently to the bridge. The hammer
                // position cancels selected partials and shortens the upper
                // modes, leaving small beats between the longer-lived strings.
                Rand keyColor{uint32_t(key + 1) * 0x85ebca77u};
                const float lowRegister = clamp((272.f - frequency) / 194.f);
                const float stretch = keyColor.real(.000079f,.000166f) * (1.f + .8f * lowRegister);
                const float strike = keyColor.real(.109f,.145f);
                const float damp = clamp(1.65f - frequency * .00112f,.41f,1.67f);
                const float scale = .22f + .27f * lowRegister;
                const float unison = keyColor.real(1.00109f,1.00245f);
                for (int j = 0; j < 22; ++j) {
                    const float n = float(j + 1);
                    const float f = frequency * n * std::sqrt(1.f + stretch * (n * n - 1.f));
                    if (f > 12600.f) break;
                    const float hammer = std::abs(std::sin(pi * n * strike));
                    const float board = keyColor.real(.75f,1.21f) * (.88f + .12f * std::cos(f * .017f));
                    const float bass = j == 0 ? 1.13f - .54f * lowRegister : 1.f;
                    const float amplitude = bass * board * (hammer + .16f) / std::pow(n,.97f + scale * .29f);
                    const float ringTime = damp / (1.f + .064f * n * n);
                    const float phaseAtBridge = keyColor.real(-2.29f,2.29f);
                    partial[count++].tune(f,amplitude,ringTime,phaseAtBridge);
                    if (j < 9)
                        partial[count++].tune(f * unison,amplitude * .57f,ringTime * .81f,phaseAtBridge + .32f);
                    if (j < 6)
                        partial[count++].tune(f * .99911f,amplitude * .33f,ringTime * 1.27f,phaseAtBridge - .51f);
                }
                soundboard.tune(181.f,96.f);
                action.tune(1290.f + 1.4f * frequency,1210.f);
                attack = int(rng.real(158.f,293.f));
                brightness = .49f;
                break;
            }
            case Part::Pick:
                string.pick(frequency, rng.real(.49f,.83f), rng);
                add(frequency * 2.004f, .21f, .26f);
                add(frequency * 3.018f, .131f, .39f);
                add(frequency * 5.067f, .066f, .17f);
                add(frequency * 7.14f, .091f, .074f);
                add(frequency * 9.24f, .053f, .137f);
                soundboard.tune(317,147);
                action.tune(2416,1120);
                attack = 59;
                break;
            case Part::Bow:
                soundboard.tune(498,163);
                action.tune(1746,1232);
                attack = std::min(life / 3, int(rate * rng.real(.43f,.91f)));
                release = std::min(life / 3, int(rate * .88f));
                break;
            case Part::Skin:
                add(frequency * 1.61f, .31f, .14f);
                add(frequency * 2.19f, .18f, .091f);
                add(frequency * 2.74f, .12f, .12f);
                add(frequency * 4.03f, .089f, .039f);
                add(frequency * 6.61f, .134f, .044f);
                add(frequency * 9.39f, .061f, .018f);
                soundboard.tune(386,246);
                action.tune(1181,887);
                attack = 51;
                break;
            case Part::Rim:
                add(frequency, .61f, .043f);
                add(frequency * 1.679f, .31f, .024f);
                add(frequency * 3.217f, .12f, .014f);
                attack = 29;
                break;
            case Part::Brush:
                action.tune(1960,1720);
                attack = int(rng.real(99.f,496.f));
                break;
        }
    }

    float bowed(float& pos, float hz) {
        pos += hz * period;
        if (pos > 1.f) pos -= 1.f;
        const float a = tau * pos;
        const float y = std::sin(a);
        const float k = 2.f * std::cos(a);
        const float h2 = k * y, h3 = k * h2 - y, h4 = k * h3 - h2;
        const float h5 = k * h4 - h3, h6 = k * h5 - h4, h7 = k * h6 - h5;
        const float h8 = k * h7 - h6, h9 = k * h8 - h7;
        return .56f * y + .34f * h2 + .17f * h3 + .19f * h4
             + brightness * (.19f * h5 + .17f * h6 + .12f * h7 + .081f * h8 + .069f * h9);
    }

    Stereo render() {
        if (age < 0) { ++age; return {}; }
        const float env = smooth(float(age) / float(attack)) * smooth(float(life - age) / float(release));
        const float t = period * float(age++);
        float x = ringModes(partial,count,age);
        switch (part) {
            case Part::Upright: {
                const float hammer = strikeEnv(t,.00032f,.011f);
                const float strike = noise(rng);
                const float actionNoise = .81f * action.tick(strike) + 2.4f * felt.tick(strike,.079f);
                const float cabinet = soundboard.tick(x * .51f + strike * hammer * 3.74f);
                const float damper = .14f * swell(t,.012f,.024f,.086f) * rosin.tick(strike,.22f);
                x = .69f * x + .48f * cabinet + keyNoise * (.66f * hammer * actionNoise + damper);
                break;
            }
            case Part::Pick: {
                const float stroke = strikeEnv(t,.0005f,.013f);
                const float click = action.tick(noise(rng));
                const float y = string.tick();
                x += .77f * y + .38f * soundboard.tick(y) + .63f * stroke * click;
                break;
            }
            case Part::Bow: {
                const float bow = noise(rng);
                const float friction = felt.tick(bow,.047f);
                const float breath = cycleSin(phase,.34f * drift);
                const float vibrato = cycleSin(tremolo,4.64f * drift + .34f * breath);
                const float portamento = .013f * smooth(1.f - 3.1f * t);
                const float f = frequency * (1.f + .0031f * vibrato + .004f * friction - portamento);
                const float core = .69f * bowed(angle,f) + .49f * bowed(second,frequency * (1.0033f - .0017f * breath));
                const float scrape = action.tick(bow);
                x = (.76f + .19f * breath) * core + .48f * soundboard.tick(core) + .041f * scrape;
                break;
            }
            case Part::Skin: {
                const float mass = cycleSin(angle,frequency * (1.f + .74f / sq(1.f + 62.f * t)));
                const float wh = noise(rng);
                x += .83f * mass * strikeEnv(t,.002f,.133f)
                  + (1.83f * felt.tick(wh,.143f) + .79f * soundboard.tick(wh)) * strikeEnv(t,.0007f,.022f)
                  + .97f * action.tick(wh) * strikeEnv(t,.0003f,.007f);
                break;
            }
            case Part::Rim: x += .79f * noise(rng) * strikeEnv(t,.0004f,.012f); break;
            case Part::Brush: {
                const float wh = noise(rng);
                const float brush = .65f * (wh - felt.tick(wh,.17f)) + .41f * action.tick(wh);
                x = brush * (strikeEnv(t,.003f,.017f) + .47f * strikeEnv(t - .026f,.005f,.029f));
                break;
            }
        }
        const float cut = part == Part::Bow ? .24f : part == Part::Brush ? .71f : brightness;
        return level * (env * dark.tick(x, cut));
    }
};

struct Harmony {
    int bass, foundation, third, color, answer;
};

struct Composition {
    static constexpr int capacity = 32;
    Note notes[capacity]{};
    int order[capacity]{};
    int active = 0, tick = 0;
    double due = 0;
    Direction direction{};
    Rand decisions{0xcc7ff1au};
    Tail hall;
    Stereo soundstage[2048]{};
    int position = 0;
    float tension = 0, level = 1, goal = 1;
    bool begun = false;

    Composition() {
        for (int j = 0; j < capacity; ++j) order[j] = j;
    }

    void conduct(const Direction& next) {
        const bool transition = !begun || direction.part != next.part
                             || (next.part == Passage::Ring && direction.round != next.round);
        if (transition) {
            for (int i = 0; i < active; ++i) {
                Note& n = notes[order[i]];
                const int fade = int(rate * (n.part == Part::Bow ? .79f : .31f));
                n.life = std::min(n.life, n.age + fade);
                n.release = std::min(n.release, fade);
            }
            // A lesson removes rhythmic layers without restarting the phrase.
            const bool lesson = (next.part == Passage::Lesson && direction.part == Passage::Morning)
                             || (next.part == Passage::Morning && direction.part == Passage::Lesson);
            if (!lesson) {
                tick = 0;
                due = next.part == Passage::Decision ? .53 * rate : 0;
            }
            goal = next.part == Passage::Lesson ? .39f : next.part == Passage::Morning ? .78f
                 : next.part == Passage::Ring ? .86f : 1.f;
            if (!begun) level = goal;
        }
        direction = next;
        begun = true;
    }

    void play(Part timbre, int key, float volume, float duration, float pan, float late = 0) {
        if (active == capacity || volume <= 0.f) return;
        const uint32_t seed = decisions.next();
        const float velocity = decisions.real(.881f, 1.093f);
        const bool rhythm = timbre == Part::Skin || timbre == Part::Rim;
        const int delay = int(rate * late) + decisions.integer(rhythm ? 231 : 703);
        notes[order[active++]].start(timbre, key, volume * velocity, duration, pan, delay, seed);
    }

    Harmony chord(int bar) const {
        constexpr Harmony night[] = {
            {38,50,57,64,65}, {37,52,57,61,64}, {36,50,57,62,65}, {34,50,57,60,65},
            {31,50,58,62,69}, {33,48,55,62,64}, {38,50,57,60,65}, {33,52,55,61,67}
        };
        constexpr Harmony day[] = {
            {38,50,57,64,65}, {34,50,57,60,65}, {41,48,57,62,67}, {40,48,55,60,67},
            {38,48,57,64,65}, {31,50,58,62,65}, {34,50,57,60,65}, {33,52,57,62,64}
        };
        constexpr Harmony home[] = {
            {41,48,57,62,67}, {40,48,55,60,67}, {38,50,57,62,65}, {34,50,57,60,65},
            {31,50,58,62,65}, {36,48,55,62,64}, {41,48,57,60,67}, {41,48,57,62,65}
        };
        const auto stage = direction.part;
        const bool released = (stage == Passage::Dawn && direction.paid)
                           || (stage == Passage::Decision && direction.won);
        if (released) return home[bar & 7];
        if (stage == Passage::Morning || stage == Passage::Lesson) return day[bar & 7];
        return night[bar & 7];
    }

    void theme(int bar, int step, const Harmony& h, float beat) {
        // Sparse responses leave room for the harbor, conversation and bell.
        struct Figure { int position, key; float velocity, beats; };
        constexpr Figure lead[] = {
            { 2,74,1.f,1.37f}, { 8,69,.81f,1.85f}, {15,65,.62f,.66f}, {18,64,.84f,2.8f},
            {36,69,.82f,1.23f}, {42,72,.69f,1.45f}, {48,69,.91f,2.28f}, {58,65,.63f,1.37f},
            {65,62,.82f,1.74f}, {72,65,.83f,.95f}, {77,67,.66f,.73f}, {82,64,.97f,2.65f},
            {96,65,.91f,1.36f}, {102,64,.67f,1.12f}, {109,62,.85f,2.1f}, {120,57,.61f,1.53f}
        };
        constexpr Figure reply[] = {
            { 1,62,.82f,1.53f}, { 8,65,1.f,2.1f}, {20,69,.82f,1.54f}, {27,64,.79f,1.28f},
            {32,65,.74f,2.63f}, {45,67,.62f,.65f}, {49,69,.93f,2.56f}, {61,65,.68f,.89f},
            {67,62,.82f,1.74f}, {76,58,.73f,.84f}, {81,60,.75f,1.21f}, {89,64,.85f,1.34f},
            {97,62,.87f,3.1f}, {113,57,.64f,1.9f}, {122,64,.47f,1.35f}
        };
        const auto stage = direction.part;
        const bool reprising = (bar & 8) != 0 || stage == Passage::Dawn;
        const int at = (bar & 7) * 16 + step;
        const bool morning = stage == Passage::Morning;
        const float levelScale = morning ? .084f : .113f;
        const bool finalPhrase = stage == Passage::Dawn && (bar & 7) == 7;
        auto phrase = [&](Figure v) {
            if (v.position != at || finalPhrase) return;
            const bool plucked = (morning && (bar & 4)) || (direction.pupil && reprising);
            play(plucked ? Part::Pick : Part::Upright, v.key, levelScale * v.velocity,
                 beat * v.beats, plucked ? -.32f : .16f);
        };
        if (reprising) { for (Figure v : reply) phrase(v); }
        else { for (Figure v : lead) phrase(v); }
        if (finalPhrase && step == 2)
            play(Part::Upright, direction.won ? 69 : 62, .092f, beat * 3.7f, .11f);
        if (step == 11 && (bar & 3) == 1)
            play(Part::Pick, h.answer - 12, .055f, beat * 1.7f, -.36f, .017f);
    }

    void ringside(int bar, int step, const Harmony& h, float beat) {
        const bool final = direction.pupil;
        const int route = direction.route;
        const float drive = .57f + .52f * tension;
        const int drum = direction.venue == Venue::Arena ? 33 : 38;
        const bool backbeat = (step == 10 && (bar & 3) != 3) || (step == 6 && (bar & 1));
        const bool pickup = tension > .46f && ((step == 14 && (bar & 1)) || (step == 3 && !(bar & 1)));
        if (step == 0 || backbeat || pickup)
            play(Part::Skin, drum + (pickup ? 7 : 0), (step == 0 ? .19f : .108f) * drive,
                 .63f, step == 0 ? -.07f : .12f);
        if ((step == 4 && (bar & 3) != 2) || (step == 12 && (bar & 1)) || (tension > .6f && step == 7))
            play(Part::Brush, 65, .054f * drive, .24f, -.29f, .014f);
        if (step == 12 && (bar & 1))
            play(Part::Rim, 72, .057f * drive, .22f, .34f);
        if ((bar & 3) == 3 && step == 11) {
            play(Part::Skin, drum + 5, .067f * drive, .51f, .21f);
            play(Part::Skin, drum + 2, .094f * drive, .58f, .16f, .051f);
        }
        if (step == 0 || (step == 6 && !(bar & 1)) || (step == 10 && (bar & 3) != 2))
            play(Part::Pick, step == 6 ? h.foundation + 7 : h.foundation, .09f * drive,
                 beat * 1.3f, -.21f, step == 0 ? .011f : .022f);
        // Ren's learned rhythm answers the player. Pressure doubles the
        // attack, counters wait across the beat, range leaves the middle open.
        if (final) {
            if (route == 0 && (step == 2 || step == 11 || step == 13))
                play(Part::Pick, h.third, .072f, beat * .75f, .29f);
            if (route == 1 && (step == 5 || step == 15))
                play(Part::Upright, h.color, .094f, beat * 1.85f, .32f);
            if (route == 2 && step == 8)
                play(Part::Pick, h.answer + 12, .081f, beat * 3.51f, .33f);
        }
        if (step == 2 && (bar & 3) == 0)
            play(Part::Upright, 74, .081f, beat * 1.45f, .17f);
        if (step == 8 && (bar & 3) == 0)
            play(Part::Upright, 69, .074f, beat * 2.37f, .08f);
        if (tension > .63f && step == 1 && (bar & 1))
            play(Part::Bow, h.color, .037f, beat * 4.29f, .42f);
    }

    void advance() {
        const auto stage = direction.part;
        const bool ring = stage == Passage::Ring;
        const bool lesson = stage == Passage::Lesson;
        const bool quiet = lesson || stage == Passage::Interval || stage == Passage::Decision;
        const bool walk = stage == Passage::Walkout;
        const float tempo = ring ? (direction.practice ? 80.f : 88.f + 19.f * tension)
                          : stage == Passage::Morning || lesson ? 76.f : walk ? 81.f : 67.f;
        const float beat = 60.f / tempo;
        const int step = tick & 15;
        const int phrase = tick >> 4;
        int bar = phrase;
        if (ring) bar += 2 * ((direction.round + direction.night - 1) & 3);
        if (stage == Passage::Morning || lesson) bar += direction.night * 2;
        const Harmony h = chord(bar);
        if (step == 0) {
            const float bass = ring ? .071f : quiet ? .081f : .099f;
            play(Part::Upright, h.bass, bass, beat * 3.84f, -.064f);
            if (!ring || !direction.practice)
                play(Part::Bow, h.foundation, ring ? .057f : .048f, beat * 4.74f, -.26f, .043f);
            if (!quiet && (bar & 3) != 3)
                play(Part::Bow, h.third, .035f, beat * 4.37f, .29f, .16f);
            if (walk || (stage == Passage::Decision && direction.won && phrase == 0))
                play(Part::Skin, 33, .157f, .74f, -.03f, .078f);
            if (stage == Passage::Dawn && phrase == 0)
                play(Part::Upright, direction.won ? 69 : 57, .079f, beat * 3.36f, .21f, .081f);
        }
        if (ring) {
            ringside(bar,step,h,beat);
        } else if (walk) {
            if (step == 6 || step == 12 || step == 14)
                play(Part::Skin, step == 6 ? 40 : 45, .097f, .59f, .22f);
            if (step == 4) play(Part::Pick,h.color,.094f,2.2f,-.38f);
        } else if (quiet) {
            if (step == 2 || (step == 9 && !lesson))
                play(Part::Upright, step == 2 ? h.third : h.color, .083f, beat * 2.94f, .19f);
            if (lesson && step == 11 && direction.lesson >= 0)
                play(Part::Pick, direction.lesson == 2 ? h.answer + 12 : h.answer,
                    .048f, beat * 1.81f, -.31f);
        } else {
            if (step == 5 || (step == 12 && (bar & 1) == 0))
                play(Part::Upright, step == 5 ? h.third : h.color,
                     step == 5 ? .066f : .052f, beat * 2.76f, -.16f);
            if ((phrase & 15) < 12 || stage == Passage::Dawn) theme(bar,step,h,beat);
            else if (step == 7) play(Part::Pick,h.answer,.078f,beat * 2.87f,-.26f);
        }
        tick = (tick + 1) & 511;
        const double feel = ring ? .022 : .031;
        const double pulse = 1.0 + ((step & 1) ? -feel : feel);
        due += pulse * double(rate) * 15.0 / double(tempo);
    }

    Stereo render() {
        follow(tension,direction.pressure,.000052f);
        if (due <= 0) advance();
        due -= 1.;
        Stereo sum{};
        for (int j = 0; j < active;) {
            Note& n = notes[order[j]];
            sum += n.render();
            if (n.age >= n.life) {
                active -= 1;
                std::swap(order[j],order[active]);
            } else ++j;
        }
        // Near soundboard and wall returns precede the diffuse tail. The
        // stereo ribbon image stays intact when summed to a single speaker.
        soundstage[position] = sum;
        const auto& a = soundstage[(position + 2048 - 371) & 2047];
        const auto& b = soundstage[(position + 2048 - 599) & 2047];
        const auto& c = soundstage[(position + 2048 - 1127) & 2047];
        const auto& d = soundstage[(position + 2048 - 1519) & 2047];
        position = (position + 1) & 2047;
        const Stereo early = {.23f * a.r + .16f * c.l - .11f * d.r, .22f * b.l + .15f * d.r - .13f * c.l};
        const Stereo room = hall.process(sum + early,.801f,.291f);
        return (sum + early + room * .46f) * (1.48f * follow(level,goal,.00013f));
    }
};

struct Climate {
    float port = 0, motor = 0, fans = 0, rain = 0, crowd = 0, energy = 0;

    void ease(const Climate& target) {
        follow(port,target.port,.00014f);
        follow(motor,target.motor,.00014f);
        follow(fans,target.fans,.00014f);
        follow(rain,target.rain,.00014f);
        follow(crowd,target.crowd,.00014f);
        follow(energy,target.energy,energy < target.energy ? .00037f : .000052f);
    }
};

struct AirChannel {
    Pole rumble, breeze, hiss, murmur, shift;
    Band lowVoice, middle, upper, rail;
    Rand rng;
    void start(uint32_t seed, float ratio) {
        rng.s = seed;
        lowVoice.tune(296 * ratio, 124);
        middle.tune(572 * ratio, 216);
        upper.tune(1266 * ratio, 553);
        rail.tune(1950 * ratio, 124);
    }

    float render(const Climate& s, float gust) {
        const float wh = noise(rng);
        const float low = rumble.tick(wh,.012f);
        const float rush = breeze.tick(wh,.072f);
        const float air = hiss.tick(wh,.39f) - rush;
        const float people = noise(rng);
        const float voices = lowVoice.tick(people) + .83f * middle.tick(people)
                           + (.28f + .66f * s.energy) * upper.tick(people);
        const float movement = 1.f + clamp(15.f * shift.tick(noise(rng),.00045f),-.43f,.54f);
        const float seats = s.crowd * (.047f + .089f * s.energy) * movement
                          * (voices + .47f * murmur.tick(people,.051f));
        const float traffic = (.11f * low + .025f * rush) * s.port * gust;
        const float fan = (.091f * low + .027f * rush) * s.fans;
        const float concrete = (.147f * low + .011f * rail.tick(wh)) * s.motor;
        const float bay = (.108f * low * gust + .078f * rush + .034f * air
                          + .0043f * (wh - air)) * s.rain;
        return seats + traffic + fan + concrete + bay;
    }
};

// Each seating section has its own speech rhythms. Short unvoiced gaps keep
// the roar from becoming a steady wash of high-frequency noise.
struct Spectator {
    Band lower, upper;
    Pole jitter;
    int age = 0, life = 0;
    float pitch = 0, phase = 0, drift = 0, amount = 0;
    float render(Rand& random, float energy) {
        if (age >= life) {
            const float activity = .35f + .65f * energy;
            age = -int(random.real(.009f,.39f) * rate * (1.6f - activity));
            life = int(random.real(.157f,.624f) * rate);
            pitch = random.real(92.f,242.f) * (1.f + .46f * energy);
            drift = random.real(-.27f,.39f);
            amount = random.real(.57f,1.14f);
            lower = upper = Band{};
            lower.tune(random.real(401.f,716.f), 179.f);
            upper.tune(random.real(870.f,1540.f), 358.f);
        }
        if (++age <= 0) return 0.f;
        const float t = float(age) / float(life);
        const float shape = swell(t,0,.32f,1);
        const float wh = noise(random);
        phase += period * pitch * (1.f + drift * shape + .47f * jitter.tick(wh,.005f));
        if (phase >= 1.f) phase -= 1.f;
        const float pulse = phase < .58f ? std::sin(tau * phase / .58f) : 0.f;
        const float x = .61f * pulse + .72f * wh;
        return amount * shape * (.81f * lower.tick(x) + .49f * upper.tick(x) + .086f * pulse);
    }
};

struct Anchor {
    Path propagation;
    Rand random{};
    Spectator seats[6]{};
    Pole flow;
    Venue room = Venue::Gym;
    bool live = false;
    float blade = 0, motor = 0, rotation = 0, fade = 0;

    void update(const Listener& head, Venue venue, int i, bool audible) {
        // Tideway's wall fans and the two-tier seating have fixed world
        // coordinates. They stay put while the ringside camera circles.
        constexpr V vents[] = {{-7.774f,2.18f,6.1f},{-7.774f,-2.26f,6.1f},{-1.983f,-8.78f,6.94f}};
        constexpr V rail[] = {{-4.49f,5.96f,1.91f},{3.98f,5.92f,1.83f},{5.73f,-.87f,1.83f}};
        constexpr V upper[] = {{-8.32f,2.15f,3.9f},{2.36f,8.14f,3.5f},{7.83f,-2.73f,3.3f}};
        if (audible && (!live || room != venue)) {
            const V source = venue == Venue::Gym ? vents[i] : venue == Venue::Arena ? upper[i] : rail[i];
            propagation.start(head,source,true,0);
            random.s = 0x3bcde1au + uint32_t(i) * 0x713091adu;
            rotation = (i == 1 ? 2.52f : 3.27f) * 5.f / tau;
            motor = random.real();
            blade = random.real();
            fade = 0;
            room = venue;
        } else if (audible) {
            propagation.orient(head,false);
        }
        live = audible;
    }

    Stereo render(const Climate& mixState) {
        if (!live) return {};
        float x = 0;
        if (room == Venue::Gym) {
            const float chop = .83f + .21f * cycleSin(blade,rotation);
            const float flowNoise = flow.tick(noise(random),.041f);
            const float hum = cycleSin(motor,91.f + rotation * 4.3f);
            x = (.115f * flowNoise + .0093f * hum) * chop * mixState.fans;
        } else {
            for (auto& member : seats) x += member.render(random,mixState.energy);
            x *= (.047f + .137f * mixState.energy) * mixState.crowd;
        }
        return propagation.render(x * follow(fade,1.f,.0012f));
    }
};

// Beds move with the rendered objects on the street clock. Path supplies the
// same obstruction, head shadow and stereo switch as the foreground cues.
struct StreetSource {
    Path path;
    Rand rng;
    float level = 0, target = 0;

    void place(const Listener& head, V point, float radius, float scale, float gain = 1.f) {
        target = gain * smooth((radius - len(point - head.eye)) * (3.f / radius));
        if (target <= 0) return;
        if (level == 0) path.start(head,point,true,0,scale);
        else {
            path.position = point;
            path.orient(head,false);
        }
    }
    bool audible() const { return target > 0 || level > 0; }
    void silence() { level = target = 0; }
    Stereo send(float sample) {
        follow(level,target,.00059f);
        if (target == 0 && level < .0001f) level = 0;
        return path.render(sample) * level;
    }
};

struct RailCar : StreetSource {
    Band wheels, steel;
    Pole roll;
    float motor = 0, shift = 1, axle = 0;
    RailCar() {
        wheels.tune(158,106);
        steel.tune(1750,293);
    }
    void update(const Listener& head, float x, float delta, bool moving) {
        const V bogie{x,-48.71f,5.39f};
        place(head,bogie,46,2.16f,moving ? 1.f : 0.f);
        if (!target || delta <= 0 || delta > 1.2f) return;
        // Two pairs of axles hit joints above the 12.243 metre pier spans.
        for (float offset : {-6.1f,-4.33f,4.33f,6.1f}) {
            const float joint = (x + offset) / 12.243f;
            if (std::floor(joint) != std::floor(joint - delta / 12.243f))
                axle = rng.real(.7f,1.f);
        }
        shift = 1.f - (349.f / 38.92f / 343.f) * unit(bogie - head.eye).x;
    }
    Stereo render() {
        const float air = noise(rng);
        const float drone = cycleSin(motor,327.f * shift);
        const float track = wheels.tick(air);
        const float scrape = steel.tick(air);
        axle = clean(axle * .99894f);
        return send(.32f * roll.tick(air,.015f) + .17f * track + .029f * scrape
                  + .0039f * drone + axle * (.81f * track + .43f * scrape + .048f * air));
    }
};

struct HarborTug : StreetSource {
    Pole wake;
    float propeller = 0, diesel = 0, low = 0, high = 0, desired = 0, horn = 0;
    void update(const Listener& head, float x, bool moving) {
        // Fade before the boat wraps behind the breakwater. The two calls
        // belong to its mast and can be heard from either end of the quay.
        place(head,{x,78.446f,4.02f},91,5.6f,moving ? smooth((120.f-std::abs(x))*.05f) : 0.f);
        const float t = ((x > 0 ? 60.f : -60.f) - x) * (91.4f / 244.f);
        desired = smooth(t * 3.5f) * smooth((2.27f - t) * 1.65f)
                + .73f * swell(t,2.68f,2.96f,3.91f);
    }
    Stereo render() {
        const float chop = cycleSin(propeller,11.59f);
        const float motor = cycleSin(diesel,46.36f + .55f * chop);
        const float wash = wake.tick(noise(rng),.044f);
        const float engine = (.022f * motor + .01f * std::sin(2.f * tau * diesel) + .095f * wash)
                           * (.82f + .22f * chop);
        const float a = cycleSin(low,110.3f + .35f * chop);
        const float b = cycleSin(high,164.7f + .47f * chop);
        const float call = .087f * a + .071f * b + .047f * std::sin(2.f * tau * low)
                         + .028f * std::sin(2.f * tau * high) + .053f * wash;
        return send(engine + call * follow(horn,desired,.00069f));
    }
};

struct Breaker : StreetSource {
    Pole water, foam;
    Mode bubble;
    int age = 0, duration = 0, next = 0;
    float size = 0, crest = 0;
    Stereo render() {
        if (age >= duration) {
            age = 0;
            duration = int(rng.real(1.21f,3.36f) * rate);
            crest = rng.real(.09f,.26f);
            size = rng.real(.53f,1.19f);
        }
        const float t = float(age++) / duration;
        const float slap = swell(t,0,crest,.64f);
        const float draw = swell(t,crest,.61f,1);
        const float white = noise(rng);
        const float rush = water.tick(white,.046f);
        const float spray = foam.tick(white,.37f) - rush;
        if (next <= 0) {
            bubble.tune(rng.real(431,1761),rng.real(.003f,.026f),rng.real(.006f,.016f));
            next = int(rng.real(.012f,.093f) * rate);
        }
        next -= 1;
        return send(.055f * rush + size * (slap * (.34f * rush + .134f * spray + bubble.tick())
                    + draw * (.1f * rush + .056f * spray)));
    }
};

struct Stall : StreetSource {
    Pole steam, pop;
    Mode porcelain[3];
    int until = 0, taps = 0, count = 0;
    float snap = 0;
    Stereo render(bool tea) {
        // A light glass wind bell on the tea awning. Shorter paired ceramic
        // taps over bubbling broth at the open Night Noodles counter.
        if (until <= 0) {
            const float pitch = rng.real(.985f,1.015f);
            const float strength = rng.real(.48f,.94f);
            porcelain[0].tune((tea ? 1963 : 821) * pitch,.066f * strength,tea ? .38f : .049f);
            porcelain[1].tune((tea ? 3417 : 2098) * pitch,.051f * strength,tea ? .24f : .083f);
            porcelain[2].tune((tea ? 4821 : 3781) * pitch,.037f * strength,.038f);
            count = 3;
            until = int(rate * (taps == 0 ? rng.real(.104f,.29f) : rng.real(3.3f,8.74f)));
            taps ^= 1;
        }
        until -= 1;
        float sound = ringModes(porcelain,count,until);
        if (!tea) {
            const float oil = noise(rng);
            if (rng.real() < .00083f) snap = rng.real(.1f,1.f);
            snap = clean(snap * .991f);
            const float hiss = steam.tick(oil,.58f) - pop.tick(oil,.084f);
            sound += (.046f + .26f * snap) * hiss + .074f * pop.value;
        }
        return send(sound);
    }
};

struct Waterfront {
    RailCar cars[5];
    Breaker waves[3];
    HarborTug vessel;
    Stall noodles, tea;
    float previous = 0;
    bool live = false;

    Waterfront() {
        Rand seeds{0x94fbb72u};
        for (auto& car : cars) {
            car.rng.s = seeds.next();
            car.motor = seeds.real();
        }
        for (auto& wave : waves) {
            wave.rng.s = seeds.next();
            wave.duration = int(seeds.real(1.4f,3.f) * rate);
            wave.age = seeds.integer(wave.duration);
            wave.size = seeds.real(.53f,1.19f);
            wave.crest = seeds.real(.09f,.26f);
        }
        noodles.rng.s = seeds.next();
        noodles.until = int(.71f * rate);
        tea.rng.s = seeds.next();
        tea.until = int(1.46f * rate);
    }

    void silence() {
        // Muting skips render entirely. Release the envelopes immediately so
        // bringing the effects fader back in another scene cannot revive them.
        for (auto& car : cars) { car.silence(); car.axle = 0; }
        for (auto& wave : waves) wave.silence();
        vessel.silence();
        vessel.horn = 0;
        noodles.silence();
        tea.silence();
        noodles.count = tea.count = 0;
        noodles.snap = 0;
        live = false;
    }

    void update(const Listener& head, const Game& game) {
        if (game.prefs.effects <= 0 || (!head.outside && !live)) return;
        live = head.outside;
        if (!live) {
            for (auto& car : cars) car.target = 0;
            for (auto& wave : waves) wave.target = 0;
            noodles.target = tea.target = vessel.target = 0;
            return;
        }
        // Match Harbor.cpp's commuter and tugboat. The district clock holds
        // under menus, so stop rolling and never schedule a new axle there.
        const bool moving = game.page == Page::District;
        const float t = game.street.elapsed;
        auto cycle = [](float p) { return p - std::floor(p); };
        const float nose = -133.f + 349.f * cycle(t / 38.92f + .288f);
        for (int i = 0; i < 5; ++i)
            cars[i].update(head,nose - i * 16.347f,nose - previous,moving);
        previous = nose;
        vessel.update(head,122.f - 244.f * cycle(.727f + t / 91.4f),moving);

        // Three fixed water patches bracket the nearest section of sea wall.
        // Recycle a slot only beyond its audible radius, never at the listener.
        const int center = int(std::round(clamp(head.eye.x,-72.f,72.f) / 12.f));
        for (int n = center - 1; n <= center + 1; ++n)
            waves[(n + 9) % 3].place(head,{12.f * n,53.65f,-1.81f},18,1.72f);
        const float open = moving || game.page == Page::Visit ? 1.f : 0.f;
        noodles.place(head,{-27.4f,6.09f,1.22f},17,1.32f,open);
        tea.place(head,{-14.48f,14.238f,3.17f},16,1.17f,open);
    }

    Stereo render() {
        Stereo scene{};
        for (auto& car : cars) if (car.audible()) scene += car.render();
        for (auto& wave : waves) if (wave.audible()) scene += wave.render();
        if (vessel.audible()) scene += vessel.render();
        if (noodles.audible()) scene += noodles.render(false);
        if (tea.audible()) scene += tea.render(true);
        return scene;
    }
};

struct Atmosphere {
    AirChannel left, right;
    Climate now{}, target{};
    Anchor anchors[3]{};
    Waterfront waterfront;
    float motor = 0, gust = 0, swellPhase = 0;
    Atmosphere() {
        left.start(0x15b82e4u, .92f);
        right.start(0x30cb56du, 1.08f);
    }

    void prepare(const Listener& head, Page page, Venue venue, bool venueLive, const Game& game) {
        target = {};
        const bool menu = page == Page::Title || page == Page::Overwrite || page == Page::Exhibition;
        for (int i = 0; i < 3; ++i) anchors[i].update(head,venue,i,!menu && !head.outside);
        waterfront.update(head,game);
        if (head.outside) {
            target.port = game.street.late ? .69f : .9f;
            return;
        }
        if (menu) {
            target.port = .87f;
            return;
        }
        switch (venue) {
            case Venue::Gym: target.port = .58f; target.fans = .71f; break;
            case Venue::Garage: target.motor = .84f; target.crowd = .73f; break;
            case Venue::Rooftop: target.rain = .78f; target.crowd = .64f; break;
            case Venue::Arena: target.crowd = 1.19f; break;
        }
        if (!venueLive) target.crowd = 0;
        if (game.bout.practice) target.crowd *= .38f;
        if (page == Page::Receipt) target.crowd *= .45f;
        if (page == Page::Lesson) target.fans *= .63f;
        target.energy = page == Page::Walkout ? .72f : page == Page::Ring ? clamp(game.bout.reaction)
                      : page == Page::Verdict ? .76f : .03f;
    }

    Stereo render() {
        now.ease(target);
        const float wind = 1.f + .27f * cycleSin(gust,.113f) + .16f * cycleSin(swellPhase,.275f);
        const float hum = .0051f * cycleSin(motor,50.34f) * now.motor;
        Stereo scene{left.render(now,wind) + hum, right.render(now,wind) + hum * .87f};
        for (auto& source : anchors) scene += source.render(now);
        scene += waterfront.render();
        return scene;
    }
};

struct Voice {
    Source generator;
    Path path;
    float volume = 0, send = 0;
    int delay = 0, tail = 0, rank = 0, fade = 0;
    bool foreground = false;
    int rider = -1, action = -1;
    V relative{};
    Page origin = Page::Title;
};

bool fightScene(Page p) {
    return p == Page::Walkout || p == Page::Ring || p == Page::Break || p == Page::Verdict || p == Page::Receipt;
}

bool interfaceSound(Sound sound) {
    switch(sound) {
        case Sound::Chime:
        case Sound::Confirm:
        case Sound::Back:
        case Sound::Select:
        case Sound::Buzz:
        case Sound::Count:
        case Sound::PageTurn:
        case Sound::Coin:
        case Sound::Ink: return true;
        default: return false;
    }
}

struct Effects {
    static constexpr int capacity = 80;
    Voice pool[capacity]{};
    int order[capacity]{};
    int active = 0;
    Rand seeds{0x4c87fd31u};
    Listener listener;
    Tail hall;
    Atmosphere bed;
    float damp = 0, depth = 0, wet = .23f;
    bool muted = false;
    Page scene = Page::Title;

    Effects() {
        for (int i = 0; i < capacity; ++i) order[i] = i;
    }

    void setListener(const Game& game, Page page, Venue venue) {
        scene = page;
        const bool crossing = listener.outside != game.outside;
        listener.aim(game.camera);
        listener.headphones = game.prefs.audio3D != 0;
        listener.outside = game.outside;
        listener.room = game.outside ? Room{0,0,0,0,0,0,.36f,.26f,.087f} : acoustics(venue);
        if (game.worldLive)
            listener.solids = game.outside ? &game.street.block.solids : &game.hall.solids;
        for (int i = 0; i < active;) {
            Voice& v = pool[order[i]];
            bool cancelled = v.delay > 0 && v.origin != scene && !v.foreground
                          && !(v.origin == Page::Verdict && scene == Page::Receipt);
            const Detail detail = v.generator.detail;
            const bool interrupted = (detail == Detail::Wrap || detail == Detail::Mitt)
                && (scene != Page::Opening || game.paused() || game.story != (detail == Detail::Wrap ? 0 : 2));
            if (interrupted && v.generator.frame == 0) cancelled = true;
            const bool cut = interrupted || crossing || fightScene(v.origin) != fightScene(scene)
                          || (scene == Page::Title && v.origin != Page::Title)
                          || (scene == Page::Ring && v.origin == Page::Verdict);
            if (cut && !v.foreground && !v.fade) v.fade = rate / 10;
            if (v.rider >= 0 && scene == Page::Ring) {
                const Exchange& f = game.bout.fighter[v.rider];
                v.path.position = f.pos + v.relative;
                if (v.action >= 0 && v.delay > 0 && f.technique != v.action) cancelled = true;
            }
            if (cancelled) {
                active -= 1;
                std::swap(order[i],order[active]);
            } else {
                if (v.path.openAir == listener.outside) v.path.orient(listener,false);
                ++i;
            }
        }
    }

    Voice* start(Cue cue, int rank, float wait = 0, float pan = 0, Detail detail = Detail::Usual) {
        if (muted || cue.volume <= 0 || !std::isfinite(cue.volume)
            || !std::isfinite(cue.pitch) || !std::isfinite(len2(cue.pos))) return nullptr;
        int index = active;
        if (active < capacity) {
            ++active;
        } else {
            // Reserve the decisive cues under input floods. A late ambience
            // grain must never steal a bell or a lesson beat.
            float least = float(rank);
            for (int i = 0; i < active; ++i) {
                const auto& v = pool[order[i]];
                const float left = 1.f - float(v.generator.frame) / float(v.generator.frames);
                const float priority = float(v.rank) + left * .67f;
                if (priority < least) {
                    index = i;
                    least = priority;
                }
            }
            if (index == active) return nullptr;
        }
        Voice& voice = pool[order[index]];
        voice.origin = scene;
        voice.fade = 0;
        voice.action = voice.rider = -1;
        voice.rank = rank;
        voice.volume = std::min(1.4f, cue.volume) * seeds.real(.952f,1.035f);
        voice.delay = int(float(rate) * wait);
        voice.foreground = detail == Detail::Usual && interfaceSound(cue.kind);
        voice.send = voice.foreground ? .22f : cue.kind == Sound::Applause ? 1.43f
                   : cue.spatial ? .88f : .76f;
        voice.generator.begin(cue.kind, cue.pos, cue.pitch, seeds.next(), detail);
        voice.generator.quietPage = scene == Page::Opening && cue.kind == Sound::PageTurn;
        voice.path.start(listener,cue.pos,cue.spatial,pan);
        voice.tail = cue.spatial ? (listener.outside ? 128 : Path::size) : 0;
        return &voice;
    }

    void trace(Cue c, const Game& g) {
        const auto& f = g.bout.fighter;
        const int index = len2((c.pos-f[0].pos).xy()) < len2((c.pos-f[1].pos).xy()) ? 0 : 1;
        const Exchange& actor = f[index];
        // A kick has a longer wind-up than a jab. Match the rush of air to
        // the extension, and cancel it if a stagger interrupts the wind-up.
        const bool swing = actor.attack() && actor.technique < 5 &&
            ((c.kind == Sound::Air && c.pitch > .74f) || (c.kind == Sound::Grunt && c.volume < .5f));
        float wait = 0;
        if (swing) {
            const float before = c.kind == Sound::Air ? .137f : .168f;
            wait = std::max(0.f, actor.duration * contactPhases[actor.technique] - actor.time - before);
        }
        if (c.kind == Sound::Grunt) {
            constexpr float registerScale[] = {.93f,1.08f,1.28f,1.04f,.87f,.98f,.95f,1.02f,.89f};
            c.pitch *= registerScale[std::clamp(actor.actor,0,8)];
        }
        Voice* voice = start(c,2,wait);
        if (voice) {
            voice->rider = index;
            voice->relative = c.pos - actor.pos;
            if (swing) voice->action = actor.technique;
        }
    }

    void counter(Cue c, int technique) {
        // A clean counter can be a short jab, a cross, a hook or a drive.
        // Retain the surface sound of the move inside the heavier accent.
        constexpr float pitch[] = {1.22f,1.07f,.94f,.93f,.84f};
        constexpr float strength[] = {.79f,.91f,.98f,.97f,1.f};
        constexpr Sound edge[] = {Sound::Glove,Sound::Blow,Sound::Glove,Sound::Kick,Sound::Stomp};
        constexpr float layer[] = {.71f,.53f,.48f,.47f,.41f};
        constexpr float lag[] = {.003f,.006f,.011f,.012f,.024f};
        damp = std::max(damp,.50f);
        const float volume = c.volume;
        const float pitchScale = c.pitch;
        c.volume *= strength[technique];
        c.pitch *= pitch[technique];
        start(c,3);
        c.kind = edge[technique];
        c.pitch = pitchScale;
        c.volume = volume * layer[technique];
        start(c,2,lag[technique]);
    }

    void cue(Cue c, bool smallRoom, int technique) {
        if (muted || !(c.volume > 0.f) || !std::isfinite(c.volume) || !std::isfinite(c.pitch)) return;
        switch (c.kind) {
            case Sound::EndBell:
                start(c,4);
                c.volume *= .73f;
                start(c,4,.243f);
                c.volume *= .84f;
                start(c,4,.517f);
                damp = std::max(damp,.57f);
                return;
            case Sound::OpeningBell:
                start(c,4);
                damp = std::max(damp,.46f);
                return;
            case Sound::Applause: {
                // The class is a few people in a small room. The grandstand
                // gets a wider field, a more sustained peak and a late group.
                const float wait = scene == Page::Verdict ? .27f : .012f;
                c.volume *= smallRoom ? .34f : .38f;
                start(c,1,wait,-.74f,smallRoom ? Detail::Classmates : Detail::Usual);
                start(c,1,wait + .067f,.73f,smallRoom ? Detail::Classmates : Detail::Usual);
                if (!smallRoom) {
                    c.volume *= .67f;
                    start(c,1,wait + .224f,-.18f);
                }
                return;
            }
            case Sound::Coin:
                start(c,2);
                c.pitch *= 1.162f;
                c.volume *= .59f;
                start(c,2,.089f);
                return;
            case Sound::Count:
                damp = std::max(damp,.31f);
                start(c,4);
                return;
            case Sound::Counter:
                if (technique >= 0 && technique < 5) {
                    counter(c,technique);
                    return;
                }
                [[fallthrough]];
            case Sound::Kick:
            case Sound::Blow:
            case Sound::Glove:
            case Sound::Guard:
                damp = std::max(damp, c.kind == Sound::Counter ? .50f : .32f);
                start(c,3);
                return;
            case Sound::Whoop:
                c.volume *= .73f;
                start(c,1,.121f);
                return;
            case Sound::Step:
                if (listener.outside && c.spatial) {
                    start(c,1,0,0,Detail::Street);
                    return;
                }
                [[fallthrough]];
            case Sound::Breath:
            case Sound::Cloth:
                start(c,1);
                return;
            default:
                start(c,2);
                return;
        }
    }

    Stereo render(float world) {
        if (muted) return {};
        Stereo sum{}, send{};
        for (int j = 0; j < active;) {
            auto& v = pool[order[j]];
            if (v.delay > 0) {
                v.delay -= 1;
                ++j;
                continue;
            }
            if (v.generator.frame >= v.generator.frames) v.tail -= 1;
            const float raw = v.generator.sample() * v.volume;
            float gain = v.foreground ? 1.f : world;
            if (v.fade > 0) gain *= smooth(float(v.fade) * (10.f / rate));
            const Stereo signal = v.path.render(raw) * gain;
            sum += signal;
            send += signal * v.send;
            const bool faded = v.fade > 0 && (v.fade -= 1) == 0;
            if (faded || (v.generator.frame >= v.generator.frames && v.tail <= 0)) {
                active -= 1;
                std::swap(order[j],order[active]);
            } else ++j;
        }
        damp = clean(damp * .999876f);
        follow(depth,damp,depth < damp ? .008f : .0004f);
        const Room& h = listener.room;
        const Stereo reverb = hall.process(send,h.feedback,h.highCut);
        sum += reverb * follow(wet,h.wet,.00022f);
        sum += bed.render() * (world * (1.f - .53f * depth));
        return sum;
    }
};

struct Scheduler {
    Rand stream{0x749ca1u};
    float previous = 0, breath[2]{1.13f,2.22f};
    float horn = 7.8f, rain = .041f, shout = 4.2f;
    int stride = 0;
    Page last = Page::Title;

    int openingLine = -1;
    Move gesture = Move::Rest;
    float phase = 0;

    void opening(const Game& g, bool advancing, Effects& effects) {
        const auto& coach = g.faces[0];
        const bool wrap = g.story == 0;
        const auto& actor = wrap ? coach : g.faces[1];
        // Only a drawn pose can make a sound. A camera-only diagnostic may
        // still have the actor tracks from an earlier screenshot.
        if (!g.worldLive || !coach.visible || coach.time != g.sceneTime || !actor.visible
            || (!wrap && g.story != 2)) {
            openingLine = -1;
            return;
        }

        const bool cut = openingLine != g.story;
        const bool same = !cut && gesture == actor.move;
        const float before = same ? phase : 0.f;
        openingLine = g.story;
        gesture = actor.move;
        phase = std::max(before,actor.phase); // One crossing even if the reading speed changes.
        // The first cross can already reach its mitt on the first slow frame.
        if (!advancing || (!same && (!cut || g.sceneAge() > .126f))) return;

        if (wrap && gesture == Move::Intro && before < .426f && phase >= .426f) {
            // Start the slide one third of a second before bindWrist peaks at .461.
            const V wrist = actor.externalArms ? mix(actor.joints.wrists[0],actor.joints.wrists[1],.5f)
                          : actor.frame.origin + actor.frame.y * .146f - up * .30f;
            effects.start({Sound::Cloth,wrist,.29f},1,0,0,Detail::Wrap);
        } else if (!wrap && (gesture == Move::Jab || gesture == Move::Cross)) {
            const int hand = gesture == Move::Jab ? 0 : 1;
            const float contact = contactPhases[hand];
            if (before < contact && phase >= contact) {
                const V mitt = actor.externalArms ? actor.joints.knuckles[hand]
                             : mix(actor.frame.origin,coach.frame.origin,.74f) - up * .20f;
                effects.start({Sound::Glove,mitt,hand ? .35f : .28f,hand ? .98f : 1.09f},2,0,0,Detail::Mitt);
            }
        }
    }

    void classes(const Game& g, Effects& effects) {
        for (int i = 0; i < 3; ++i) {
            if (g.career.taughtToday(i) || len(stations[i] - g.walking) < 2.1f) continue;
            // Match Scene.cpp's three phase offsets. Ren makes contact during
            // the extension, Aya changes feet and Sota brings his guard up.
            const float offset = float(i) * 3.27f;
            const float contact = .24f + .49f * contactPhases[0];
            const float before = std::floor((previous + offset) * .71f - contact);
            const float after = std::floor((g.sceneTime + offset) * .71f - contact);
            if (before == after) continue;
            const V source = stations[i] + V{i == 2 ? .58f : -.58f,0,i == 1 ? 0.f : 1.29f};
            const Sound kind = i == 0 ? Sound::Glove : i == 1 ? Sound::Step : Sound::Cloth;
            const float volume = i == 0 ? .36f : i == 1 ? .32f : .24f;
            effects.start({kind,source,volume,stream.real(.85f,1.10f)},0);
        }
    }

    void update(const Game& g, Page scene, bool suspended, Effects& effects) {
        const bool change = scene != last;
        const float elapsed = suspended ? 0.f : clamp(g.sceneTime - previous,0.f,.18f);
        if (scene == Page::Ring && change) {
            breath[0] = 1.16f;
            breath[1] = 2.08f;
            shout = stream.real(3.1f,6.1f);
        }
        if (scene == Page::Opening) opening(g,elapsed > 0 && g.sceneTime - previous <= .18f,effects);
        else openingLine = -1;
        if (scene == Page::Gym && !change && elapsed > 0) classes(g,effects);
        if (scene == Page::Verdict && change && g.bout.knockout
            && (g.bout.winner == 0 || g.bout.winner == 1)) {
            const auto& down = g.bout.fighter[1 - g.bout.winner];
            effects.start({Sound::Stomp,down.pos,.83f,.92f},3,.835f);
        }
        if (!suspended && (scene == Page::Ring || scene == Page::Break)) {
            for (int j = 0; j < 2; ++j) {
                const auto& f = g.bout.fighter[j];
                const float exhaustion = clamp(1.f - f.gas / std::max(f.maxGas,1.f)
                                             + .34f * (1.f - f.hp / std::max(f.maxHp,1.f)));
                // Break freezes the scene clock. The cut itself gets one
                // recovery breath from each corner.
                breath[j] -= elapsed;
                if (breath[j] <= 0 || (scene == Page::Break && change)) {
                    const float effort = scene == Page::Break ? .91f : exhaustion;
                    const float pitch = (f.actor == 2 ? 1.23f : f.actor == 0 ? .89f : 1.f) + .15f * effort;
                    Voice* inhale = effects.start({Sound::Breath,f.pos + up * 1.53f,.103f + .41f * effort,pitch},
                                                  1,scene == Page::Break ? .36f + .67f * j : 0.f);
                    if (inhale) {
                        inhale->rider = j;
                        inhale->relative = up * 1.53f;
                    }
                    breath[j] = stream.real(2.43f,3.51f) * (1.f - .55f * effort);
                }
            }
        }
        if (!suspended && scene == Page::Ring && g.hall.venue != Venue::Gym && !g.bout.practice) {
            shout -= elapsed;
            if (shout <= 0) {
                const float side = stream.real(-4.9f,4.9f);
                const float row = g.hall.venue == Venue::Arena ? 8.3f : 5.93f;
                effects.start({Sound::Whoop,{side,row,2.17f},.174f,stream.real(.87f,1.15f)},0);
                shout = stream.real(6.1f,13.7f) - g.bout.reaction * 2.f;
            }
        }
        if (!g.outside && (effects.bed.target.port > 0 || effects.bed.target.rain > 0)) {
            horn -= elapsed;
            if (horn <= 0) {
                effects.start({Sound::Air,{-6.3f,8.1f,4.4f},.078f,stream.real(.98f,1.02f)},
                              0,0,0,Detail::Ferry);
                horn = stream.real(38.f,71.f);
            }
        }
        if (effects.bed.target.rain > 0 && elapsed > 0) {
            rain -= elapsed;
            while (rain < 0) {
                const V drop{stream.real(-5.3f,5.3f),stream.real(-5.3f,5.3f),matZ};
                effects.start({Sound::Air,drop,stream.real(.034f,.102f),stream.real(.54f,1.41f)},
                              0,0,0,Detail::Rain);
                rain += stream.real(.031f,.143f);
            }
        }
        previous = g.sceneTime;
        last = scene;
    }
};

struct Fader {
    float gain = 0, target = 0;
    Pole l, r;

    void set(int amount, bool first) {
        target = clamp(.01f * float(amount));
        if (first || target == 0) gain = target;
        if (target == 0) l = r = Pole{};
    }

    Stereo render(Stereo x) {
        if (target == 0) return {};
        const float k = follow(gain,target,.0031f);
        return {(x.l - l.tick(x.l,.00222f)) * k, (x.r - r.tick(x.r,.00222f)) * k};
    }
};

} // namespace ringside

struct Score::State {
    ringside::Effects effects;
    ringside::Composition score;
    ringside::Scheduler clock;
    ringside::Fader musicLevel, effectLevel;
    float focus = 1, focusGoal = 1, safety = 1;
    bool begun = false;

    void update(const Game& g) {
        const Page scene = g.scenePage();
        const bool inFight = ringside::fightScene(scene);
        const bool suspended = g.paused() && (inFight || g.inDialogue() || scene == Page::Gym || scene == Page::District || scene == Page::Lesson);
        const Venue venue = inFight ? g.hall.venue : Venue::Gym;
        focusGoal = suspended ? .23f : 1.f;
        musicLevel.set(g.prefs.music,!begun);
        effectLevel.set(g.prefs.effects,!begun);
        if (!effects.muted && effectLevel.target == 0) {
            effects.active = 0;
            effects.hall.clear();
            effects.bed.waterfront.silence();
            effects.damp = effects.depth = 0;
        }
        effects.muted = effectLevel.target == 0;
        effects.setListener(g,scene,venue);
        effects.bed.prepare(effects.listener,scene,venue,inFight,g);
        score.conduct(ringside::Direction::read(g,scene));
        clock.update(g,scene,suspended,effects);
        const int actor = g.bout.lastImpact;
        const int method = inFight && (actor == 0 || actor == 1)
                         ? g.bout.fighter[actor].lastStrike : -1;
        for (Cue cue : g.cues) {
            if (cue.kind == Sound::Step && cue.spatial && (scene == Page::Gym || g.outside)) {
                clock.stride ^= 1;
                cue.pos += right(g.heading) * (clock.stride ? .096f : -.096f);
                if (g.outside) cue.volume *= 1.f + .22f * smooth((len(g.velocity) - 2.f) * .4f);
            }
            if (cue.kind == Sound::Step && cue.spatial && scene == Page::Lesson) cue.pos.z = 0.f;
            if (scene == Page::Ring && cue.spatial && (cue.kind == Sound::Grunt || cue.kind == Sound::Air))
                effects.trace(cue,g);
            else
                effects.cue(cue,venue == Venue::Gym,method);
        }
        effects.listener.solids = nullptr;
        begun = true;
    }

    ringside::Stereo next() {
        ringside::follow(focus,focusGoal,.00057f);
        const auto fx = effectLevel.render(effects.render(focus));
        const float duck = effects.depth * clamp(effectLevel.gain / .65f);
        const float bed = (.48f + .52f * focus) * (1.f - duck);
        const auto music = musicLevel.render(score.render()) * bed;
        const auto sum = fx + music;
        // Linked gain reduction protects the direction of very loud, coincident
        // attacks. Ordinary transients pass at unity. Reserve room for the host.
        const float peak = std::max(std::abs(sum.l),std::abs(sum.r));
        const float over = std::max(0.f,peak - .69f);
        const float ceiling = .69f + over / (1.f + over * 4.8f);
        const float required = peak > ceiling ? ceiling / peak : 1.f;
        if (safety > required) safety = required;
        else ringside::follow(safety,required,.00036f);
        return sum * safety;
    }
};

Score::Score() : state(new State) {}
Score::~Score() { delete state; }

void Score::sync(const Game& game) { state->update(game); }

void Score::mix(int16_t* interleaved, int frames) {
    if (!interleaved || frames <= 0) return;
    if (!state->begun) {
        std::fill_n(interleaved, static_cast<std::size_t>(frames) * 2, int16_t(0));
        return;
    }
    for (int i = 0; i < frames; ++i) {
        const auto sample = state->next();
        *interleaved++ = int16_t(std::lrint(sample.l * 32767.f));
        *interleaved++ = int16_t(std::lrint(sample.r * 32767.f));
    }
}

} // namespace siraj
