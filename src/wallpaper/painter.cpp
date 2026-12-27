#include "painter.h"
#include <d3dcompiler.h>
#include <cmath>
#include <cstring>

// Shared by every scene. A scene is "float3 scene(float2 uv, float2 p)": uv runs 0 to 1 from the top left, and p is
// centred with up being positive and the height running from -0.5 to 0.5. T is the time in seconds.
static const char* kShared = R"(
cbuffer C : register(b0) { float2 R; float T; float Light; float2 P; float2 Mouse; float Follow; float3 spare; };
float hash(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float noise(float2 p) {
    float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y);
}
float fbm(float2 p) {
    float v = 0, a = .5;
    for (int i = 0; i < 5; i++) { v += a * noise(p); p = float2(1.6 * p.x + 1.2 * p.y, 1.6 * p.y - 1.2 * p.x); a *= .5; }
    return v;
}
float stars(float2 p, float size) {
    p *= size; float2 i = floor(p), f = frac(p) - .5; float r = hash(i);
    float2 o = (float2(hash(i + 7.1), hash(i + 3.7)) - .5) * .7;
    return smoothstep(.93, 1, r) * (.6 + .4 * sin(T * (1 + r * 2) + r * 400)) * smoothstep(.07, 0, length(f - o));
}
float embers(float2 p, float size) {
    p *= size; p.y -= T * (.6 + size * .02); p.x += .3 * sin(p.y * .8 + T * .5);
    float2 i = floor(p), f = frac(p) - .5; float r = hash(i);
    float2 o = (float2(hash(i + 2.3), hash(i + 5.9)) - .5) * .7;
    return step(.86, r) * smoothstep(.075, 0, length(f - o)) * (.55 + .45 * sin(T * (3 + 4 * r) + r * 90));
}
)";

static const char* kMain = R"(
float4 main(float4 pos : SV_Position) : SV_Target {
    float2 uv = pos.xy / R, p = float2((uv.x - .5) * R.x / R.y, .5 - uv.y);
    return float4(saturate(scene(uv, p)) * Light + (hash(pos.xy) - .5) / 255, 1);
}
)";

// Drawn over any wallpaper. Each gives a colour, and how much of what's behind it covers.
const std::vector<Effect> kEffects = {{"None", ""},
                                      {"Rain", R"(
float4 effect(float2 uv, float2 p) {
    float v = 0;
    for (int i = 0; i < 4; i++) {
        float s = 26 + i * 17; float2 q = float2(p.x + p.y * .1, p.y) * float2(s, s * .075); q.y += T * (2.3 - i * .25) + hash(float2(floor(q.x), i)) * 9;
        float2 n = floor(q), f = frac(q); float r = hash(n + i * 31);
        v += step(.62, r) * smoothstep(.07, 0, abs(f.x - .5)) * smoothstep(0, .2, f.y) * smoothstep(1, .15, f.y) * (.42 - i * .07);
    }
    float2 g = float2(p.x * 30, floor((p.y + .5) * 24)), n = floor(g); float t = frac(T * 1.7 + hash(n)), r2 = hash(n + floor(T * 1.7 + hash(n)));
    float2 f = float2(frac(g.x) - .5, (frac((p.y + .5) * 24) - .5) * 2.4);
    v += step(.82, r2) * smoothstep(.09, 0, abs(length(f) - t * .45)) * (1 - t) * smoothstep(-.3, -.42, p.y) * .35;
    return float4(float3(.72, .78, 1) * v, .1);
})"},
                                      {"Snow", R"(
float4 effect(float2 uv, float2 p) {
    float v = 0;
    for (int i = 0; i < 6; i++) {
        float s = 5 + i * 4.5; float2 q = p * s; q.y += T * (.75 + .12 * i); q.x += .5 * sin(T * .35 + i * 2 + p.y * 2) + T * .12;
        float2 n = floor(q), f = frac(q) - .5; float r = hash(n + i * 13);
        float2 o = (float2(hash(n + 2.7), hash(n + 6.1)) - .5) * .7; float z = .03 + .05 * r;
        v += step(.45, r) * smoothstep(z * 1.6, z * .3, length(f - o)) * (.85 - i * .09);
    }
    v = min(v, 1) * .9; return float4(float3(.95, .96, 1) * v, v);
})"},
                                      {"Embers", R"(
float4 effect(float2 uv, float2 p) {
    float v = embers(p, 9) + .8 * embers(p + 3, 16) + .7 * embers(p + 7, 25) + .5 * embers(p + 1, 38);
    float heat = smoothstep(.45, 1, uv.y) * (.6 + .4 * fbm(float2(p.x * 2 + T * .06, p.y * 3 - T * .25)));
    return float4(float3(1, .5, .16) * (v * smoothstep(-.1, .5, uv.y) * 1.2 + heat * .16), 0);
})"},
                                      {"Fog", R"(
float4 effect(float2 uv, float2 p) {
    float a = fbm(float2(p.x * 1.3 + T * .05, p.y * 2.6 + T * .012)), b = fbm(float2(p.x * 2.4 - T * .035, p.y * 4 + 7));
    float v = smoothstep(.35, 1, a * .65 + b * .5) * smoothstep(-.1, .9, uv.y) * .75;
    return float4(float3(.72, .7, .82) * v, v);
})"},
                                      {"Fireflies", R"(
float4 effect(float2 uv, float2 p) {
    float v = 0;
    for (int i = 0; i < 3; i++) {
        float2 q = p * (5 + i * 3) + i * 9, n = floor(q); float r = hash(n + i);
        float2 o = .33 * float2(sin(T * (.4 + r) + r * 50), cos(T * (.3 + r * .7) + r * 90)); float d = length(frac(q) - .5 - o);
        v += step(.55, r) * (smoothstep(.035, .01, d) + .1 * smoothstep(.16, 0, d)) * smoothstep(-.2, .8, sin(T * (.9 + r) + r * 70)) * smoothstep(.1, .6, uv.y);
    }
    return float4(float3(.85, 1, .4) * v, 0);
})"}};

const std::vector<Scene> kScenes = {{"Moonlit hills", "A crescent moon over drifting purple hills",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.03, .02, .09), float3(.27, .13, .42), pow(uv.y, 1.6));
    c += stars(p + float2(T * .002, 0), 34) * (1 - uv.y) + stars(p + float2(T * .001, 5), 60) * .6 * (1 - uv.y);
    float2 m = p - float2(.42, .24);
    float moon = smoothstep(.082, .079, length(m)) * smoothstep(.068, .074, length(m - float2(.036, .02)));
    c += moon * float3(.95, .88, 1) + .06 / (1 + 60 * dot(m, m)) * float3(.7, .5, 1);
    float n = floor(T / 9), t = frac(T / 9) * 9;                 // a shooting star now and then
    float2 a = float2(-.7 + 1.1 * hash(float2(n, 1)), .2 + .25 * hash(float2(n, 2))), d = normalize(float2(1, -.35));
    float2 q = p - a - d * t * .9; float along = dot(q, -d), off = abs(dot(q, float2(-d.y, d.x)));
    c += step(0, along) * smoothstep(.22, 0, along) * smoothstep(.0025, 0, off) * smoothstep(1.1, .5, t);
    for (int i = 0; i < 5; i++) {
        float k = i / 4., x = p.x * (1.4 + k * 1.2) + T * (.006 + .022 * k) + i * 13.7;
        float top = -.02 - k * .32 + (noise(float2(x, i)) - .5) * .28 + (noise(float2(x * 3.1, i)) - .5) * .06;
        float3 hill = lerp(float3(.25, .13, .42), float3(.025, .015, .06), k);
        c = lerp(c, hill + .05 * (1 - k) * smoothstep(-.3, 0, p.y - top), smoothstep(.0015, -.0015, p.y - top));
    }
    return c;
})",
                                     .75f},
                                    {"Aurora", "Slow curtains of light in a starry sky",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.015, .015, .05), float3(.07, .035, .14), uv.y);
    c += stars(p, 40) * (1 - uv.y * .7);
    for (int i = 0; i < 3; i++) {
        float x = p.x * (1 + i * .35) + i * 4.7;
        float base = -.16 + i * .1 + .22 * (fbm(float2(x * .9 + T * .03, T * .035 + i * 9)) - .5) + .06 * sin(x * 2 + T * .2);
        float up = p.y - base, rays = .55 + .45 * noise(float2(x * 16 + 5 * fbm(float2(x * 2, T * .1)), T * .35 + i));
        float light = smoothstep(-.012, .02, up) * exp(-max(up, 0) * (5.5 - i)) * rays;
        c += light * lerp(float3(.2, .95, .7), float3(.62, .25, 1), saturate(up * 3.4 + i * .18)) * (.62 - i * .1);
    }
    return c;
})",
                                     .5f},
                                    {"Nebula", "Purple clouds folding in deep space",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float2 q = p * 2.1; float t = T * .025;
    float a = fbm(q + float2(t, -t * .6)), b = fbm(q + float2(4.2 - t * .7, 1.3 + t));
    float v = fbm(q + 2.6 * float2(a, b) + t * .5);
    float3 c = lerp(float3(.02, .01, .05), float3(.3, .1, .62), smoothstep(.25, .85, v));
    c += float3(.75, .2, .7) * pow(saturate(b * v * 1.7), 3) + float3(.15, .35, .9) * pow(saturate(a * 1.15), 6) * .8;
    c += (stars(p, 44) + .6 * stars(p + 3, 75)) * (1.1 - v);
    return c * (1 - .55 * dot(p, p));
})",
                                     .5f},
                                    {"Neon drive", "An endless grid under a setting sun",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float h = -.06; float3 c;
    if (p.y > h) {
        float y = (p.y - h) / (.5 - h);
        c = lerp(float3(.42, .1, .5), float3(.03, .015, .09), pow(y, .55)) + stars(p, 40) * y;
        float2 s = p - float2(0, .13); float r = length(s);
        float bars = smoothstep(-.004, .004, sin((s.y + T * .012) * 110) * .02 + (s.y + .1) * .16);
        float3 sun = lerp(float3(1, .2, .62), float3(1, .78, .35), saturate(s.y * 3 + .5));
        c = lerp(c, sun, smoothstep(.202, .198, r) * bars);
        c += float3(.9, .25, .8) * .035 / (.06 + r * r * 3.2);
        float x = p.x * 2.4, top = h + .02 + .13 * noise(float2(x * 1.7, 3)) * smoothstep(.25, .9, abs(p.x));
        c = lerp(c, float3(.06, .02, .13), smoothstep(.002, -.002, p.y - top));
    } else {
        float z = .16 / (h - p.y + .002); float2 g = float2(p.x * z * 5, z * 3 + T * .9);
        float2 w = float2(z * 5, z * z * 19) / R.y * 1.3, d = abs(frac(g + .5) - .5);
        float2 l = smoothstep(w * 1.6 + .015, w * .3, d);
        c = float3(.045, .015, .1) + max(l.x, l.y) * lerp(float3(.35, .25, 1), float3(1, .3, .9), saturate(z * .35)) / (1 + z * z * .035);
        c += float3(.6, .12, .55) * exp(-(h - p.y) * 22) * .7;
    }
    return c;
})",
                                     .75f},
                                    {"Violet rain", "Glowing streaks falling in the dark",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.02, .015, .05), float3(.08, .035, .16), uv.y);
    for (int i = 0; i < 4; i++) {
        float n = 26 + i * 22, x = p.x * n + i * 17.3, id = floor(x), r = hash(float2(id, i)), r2 = hash(float2(id, i + 9));
        float y = frac(uv.y * (.55 + .3 * r2) - T * (.1 + .16 * r) / (1 + i * .35) + r * 7);
        float tail = pow(y, 7) * smoothstep(1, .994, y), thin = smoothstep(.16, .0, abs(frac(x) - .5));
        c += step(.45, r2) * tail * thin * lerp(float3(.45, .2, 1), float3(1, .45, .95), r) * (1.15 - i * .24);
        c += step(.45, r2) * smoothstep(.985, .996, y) * smoothstep(1, .997, y) * thin * .7;
    }
    return c + float3(.2, .07, .35) * .3 * fbm(float2(p.x * 2, p.y * 2 + T * .05)) * uv.y;
})",
                                     .75f},
                                    {"Silk", "Smooth ribbons of purple light",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.045, .025, .1), float3(.015, .01, .04), length(p));
    for (int i = 0; i < 9; i++) {
        float k = i / 8., y = .17 * sin(p.x * (1.5 + k * .7) + T * (.16 + k * .07) + k * 2.6) +
                              .08 * sin(p.x * 3.3 - T * .21 + k * 4) + (k - .5) * .2;
        float d = p.y - y, glow = .0021 / (abs(d) + .0016);
        float3 tone = lerp(float3(.32, .22, 1), float3(1, .3, .82), .5 + .5 * sin(k * 3 + p.x * 1.2 + T * .1));
        c += tone * (glow * .33 + .045 * smoothstep(-.22, 0, d) * step(d, 0));
    }
    return c;
})",
                                     .6f},
                                    {"Night ops", "Searchlights and a patrol over a ruined city",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.025, .045, .055), float3(.36, .3, .19), pow(uv.y, 1.8));
    c += stars(p, 40) * (1 - uv.y) * .6;
    float smoke = fbm(p * float2(1.6, 3) + float2(T * .03, -T * .015));
    float fire = .75 + .25 * noise(float2(T * 3, 1));
    c += float3(1, .38, .08) * exp(-5 * length((p - float2(.48, -.24)) * float2(1, 1.5))) * fire * (.4 + smoke);
    for (int i = 0; i < 3; i++) {                                // searchlights
        float2 q = p - float2(-.62 + i * .55, -.3);
        float a = atan2(q.x, q.y) - .5 * sin(T * (.16 + i * .05) + i * 2.1);
        c += float3(.75, .9, .85) * smoothstep(.05, 0, abs(a)) * step(0, q.y) * exp(-length(q) * 1.7) * (.3 + .6 * smoke);
    }
    float2 h = p - float2(frac(T * .014) * 2.6 - 1.3, .2 + .012 * sin(T * .7));   // a helicopter on patrol
    float body = min(length(h * float2(1, 1.8)) - .017, max(abs(h.y - .003) - .0022, abs(h.x + .032) - .034));
    body = min(body, max(abs(h.x + .064) - .003, abs(h.y - .008) - .01));
    body = min(body, max(abs(h.y - .017) - .0012, abs(h.x) - .05 * (.35 + .65 * abs(sin(T * 24)))));
    c = lerp(c, float3(.01, .015, .015), smoothstep(.0015, 0, body));
    c += float3(1, .1, .05) * step(.5, frac(T * .8)) * smoothstep(.007, 0, length(h + float2(.064, -.018)));
    for (int k = 0; k < 3; k++) {                                // broken buildings
        float n = 9 - k * 2.2, x = p.x + k * 3.7, id = floor(x * n), r = hash(float2(id, k));
        float top = -.3 + r * (.34 - k * .07) - k * .05 + .03 * floor(noise(float2(x * 70, k)) * 3) * step(.35, r);
        float3 wall = lerp(float3(.17, .155, .12), float3(.018, .024, .026), k / 2.);
        float2 g = frac(float2(x * n * 5, p.y * 38)), w = floor(float2(x * n * 5, p.y * 38));
        float hole = step(.3, g.x) * step(g.x, .72) * step(.3, g.y) * step(g.y, .75) * step(p.y, top - .02);
        wall = lerp(wall, wall * .35, hole);
        wall += hole * step(.965, hash(w + k)) * float3(.9, .5, .15) * .6;
        c = lerp(c, wall, smoothstep(.0015, -.0015, p.y - top));
    }
    c = lerp(c, float3(.006, .009, .01), smoothstep(.003, -.003, p.y + .42 - .03 * noise(float2(p.x * 9, 2))));
    return c + float3(1, .45, .12) * (embers(p, 16) + .6 * embers(p + 4, 28)) + smoke * .03;
})",
                                     .75f, "Shooters"},
                                    {"Sunset city", "Palm trees and city lights by the water",
                                     R"(
float palm(float2 q, float size) {
    q /= size; float sway = .02 * sin(T * .6 + size * 40);
    float bend = .1 * q.y * q.y + sway * q.y * 2;
    float m = smoothstep(.004, 0, abs(q.x - bend) - .011 + .004 * q.y) * step(q.y, .62) * step(-1, q.y);
    float2 f = q - float2(.1 * .384 + sway * 1.24, .62);
    for (int k = 0; k < 10; k++) {
        float side = k % 2 ? 1 : -1, s = 1.15 - (k / 2) * .52, len = .3 - .02 * abs(s), u = f.x * side;
        float line_ = s * u - (2.6 + .5 * s) * u * u + sway * u * 3, t = saturate(u / len);
        float leaf = .034 * sin(t * 3.1) * (.55 + .45 * step(.35, frac(u * 52))) + .003;
        m = max(m, smoothstep(.004, 0, abs(f.y - line_) - leaf) * step(0, u) * step(u, len));
    }
    return m;
}
float3 dusk(float2 p) {
    float y = saturate((p.y + .12) / .62);
    float3 c = lerp(float3(1, .5, .27), float3(.86, .23, .5), smoothstep(0, .35, y));
    c = lerp(c, float3(.17, .1, .4), smoothstep(.25, 1, y));
    c = lerp(c, float3(1, .63, .42), .4 * smoothstep(.5, .8, fbm(float2(p.x * 1.6 + T * .012, p.y * 8))) * (1 - y));
    float r = length(p - float2(-.2, .02));
    c = lerp(c, lerp(float3(1, .55, .4), float3(1, .93, .62), saturate(p.y * 5 + .5)), smoothstep(.112, .109, r));
    c += float3(1, .4, .2) * .03 / (.07 + r * r * 2);
    for (int k = 0; k < 2; k++) {
        float n = 17 - k * 5, x = p.x + k * 5.3, id = floor(x * n), h = hash(float2(id, k + 3));
        float top = -.12 + (.05 + .24 * h * h) * (.55 + .45 * k) * smoothstep(1.3, .2, abs((id + .5) / n - k * 5.3 - .35 + k * .2));
        float3 b = lerp(float3(.52, .2, .43), float3(.17, .07, .26), k);
        float2 w = float2(x * n * 6, p.y * 95); float2 g = frac(w);
        float lit = step(.6, hash(floor(w) + k * 9 + floor(T * .08 + hash(floor(w)) * 9)));
        b += lit * step(.25, g.x) * step(g.x, .75) * step(.3, g.y) * step(g.y, .75) * float3(1, .72, .35) * (.3 + .5 * k);
        c = lerp(c, b, smoothstep(.0012, -.0012, p.y - top));
    }
    return c;
}
float3 scene(float2 uv, float2 p) {
    float3 c;
    if (p.y > -.12) c = dusk(p);
    else {
        float d = -.12 - p.y;
        float2 q = float2(p.x + (noise(float2(p.x * 9, p.y * 130 / (1 + d * 5) + T * 1.3)) - .5) * (.02 + d * .16), -.12 + d * .95);
        c = dusk(q) * lerp(.78, .3, saturate(d * 2.6)) + float3(.02, .01, .05);
        c += float3(1, .75, .5) * step(.86, noise(float2(p.x * 26, p.y * 190 + T * 1.7))) * exp(-abs(p.x + .2) * 5) * .3;
    }
    float3 dark = float3(.045, .015, .085);
    c = lerp(c, dark, smoothstep(.003, -.003, p.y + .41 - .02 * sin(p.x * 3 + 1)));
    c = lerp(c, dark, palm(p - float2(.63, -.3), .92));
    c = lerp(c, dark, palm(p - float2(.42, -.37), .62));
    return lerp(c, dark, palm(p - float2(-.75, -.36), .8));
})",
                                     .75f, "Racing"},
                                    {"Block world", "Blocky hills rolling by under square clouds",
                                     R"(
float ground(float x, float k) { return floor((noise(float2(x * .045, k)) * 26 + noise(float2(x * .14, k + 5)) * 7)); }
float3 scene(float2 uv, float2 p) {
    float s = 100; float2 q = floor(p * s);
    float y = (q.y / s + .5);
    float3 c = lerp(float3(.98, .62, .55), float3(.24, .3, .75), smoothstep(.25, .95, y));
    c += step(.985, hash(q)) * smoothstep(.7, 1, y) * .5;
    float2 sun = abs(q - float2(38, 20));
    c = lerp(c, float3(1, .93, .7), step(max(sun.x, sun.y), 8)); c += float3(1, .6, .3) * .12 * step(max(sun.x, sun.y), 13);
    float2 cl = floor((p * s + float2(T * 1.6, 0)) / float2(6, 3));
    c = lerp(c, float3(1, .9, .93), .75 * step(.64, noise(cl * float2(.21, .5))) * step(24, q.y) * step(q.y, 41));
    for (int k = 0; k < 3; k++) {
        float size = 1 + k, go = T * (1 + k * 1.7);
        float2 b = float2(floor((p.x * s + go) / size) + k * 400, floor((p.y * s) / size));
        float top = floor((-38 - k * 9) / size) + floor(ground(b.x, k) * (1.15 - k * .18));
        float d = top - b.y, r = hash(b + k);
        float3 g = lerp(float3(.52, .5, .72), lerp(float3(.33, .52, .42), float3(.27, .5, .2), k - 1), min(k, 1));
        float3 m = d < 1 ? g * 1.15 : d < 2 + 2 * r ? g * .85 : d < 6 ? float3(.42, .28, .2) : float3(.36, .35, .4);
        if (k == 0) m = lerp(m, g, .7);
        c = lerp(c, m * (.86 + .2 * r), step(0, d));
        for (int n = -1; n <= 1; n++) {                          // a tree here and there
            float cell = floor(b.x / 17) + n, tx = cell * 17 + 3 + floor(hash(float2(cell, k + 20)) * 11);
            if (hash(float2(cell, k + 40)) < .45) continue;
            float base = floor((-38 - k * 9) / size) + floor(ground(tx, k) * (1.15 - k * .18)), up = b.y - base, a = abs(b.x - tx);
            if (a < 1 && up > 0 && up < 5) c = float3(.3, .2, .15);
            if (up > 3 && ((a < 3 && up < 7) || (a < 2 && up < 9))) c = lerp(g * .75, g, hash(b * 1.7)) * (k ? 1 : .95);
        }
    }
    return c;
})",
                                     .75f, "Building"},
                                    {"Hyperspace", "Stars streaking past at light speed",
                                     R"(
float3 scene(float2 uv, float2 p) {
    p -= .03 * float2(sin(T * .23), cos(T * .19));
    float r = length(p) + .0001, a = atan2(p.y, p.x) / 6.2831853 + .5;
    float3 c = float3(.012, .008, .035) + float3(.22, .1, .5) * .3 * fbm(float2(a * 12, log(r) * 1.2 - T * .5)) * smoothstep(0, .7, r);
    for (int i = 0; i < 5; i++) {
        float n = 70 + i * 47, x = a * n + i * .37, id = floor(x), h = hash(float2(id, i)), h2 = hash(float2(id, i + 11));
        float v = frac(log(r) * .32 - T * (.22 + .3 * h) + h2 * 5);
        float streak = pow(v, 9) * smoothstep(1, .985, v), thin = smoothstep(.5, .05, abs(frac(x) - .5) * (1 + 2 * h));
        c += step(.4, h2) * streak * thin * smoothstep(.02, .45, r) * lerp(float3(.55, .45, 1), float3(.85, .97, 1), h) * 1.5;
    }
    return c + float3(.6, .5, 1) * .0035 / (r * r + .008);
})",
                                     .75f, "Sci-fi"},
                                    {"Rain city", "Neon signs and flying traffic in the rain",
                                     R"(
float3 town(float2 p) {
    float3 c = lerp(float3(.32, .08, .38), float3(.03, .02, .09), saturate((p.y + .2) * 1.7));
    c += float3(.1, .25, .4) * .5 * fbm(p * 3 + float2(T * .03, 0)) * saturate(.6 - p.y);
    for (int k = 0; k < 3; k++) {
        float n = 11 - k * 3, x = p.x + k * 2.9 + T * .002 * (k + 1), id = floor(x * n), f = frac(x * n);
        float h = hash(float2(id, k)), h2 = hash(float2(id, k + 7)), top = -.12 + (.2 + .42 * h) * (1.05 - k * .2);
        float3 b = lerp(float3(.17, .07, .27), float3(.022, .015, .05), k / 2.);
        float2 w = float2(f * (9 + 3 * k), p.y * (75 - k * 14)), g = frac(w);
        float lit = step(.66, hash(floor(w) + id * 3.1 + k));
        float3 tone = h2 < .5 ? float3(.25, .8, 1) : float3(1, .5, .75);
        b += lit * step(.2, g.x) * step(g.x, .8) * step(.35, g.y) * step(g.y, .7) * tone * (.22 + .14 * k);
        float sign = step(.72, h2) * step(abs(f - .22), .055) * step(p.y, top - .05) * step(top - .05 - .2 * h, p.y);
        float on = .75 + .25 * step(.1, noise(float2(T * 5, id)));
        float3 neon = h < .35 ? float3(1, .15, .6) : h < .7 ? float3(.1, .9, 1) : float3(.7, .3, 1);
        b += sign * neon * on * (.55 + .6 * step(.4, frac(p.y * 48)));
        b += step(.72, h2) * neon * on * .22 * exp(-abs(f - .22) * 7) * step(top - .28, p.y);
        c = lerp(c, b, step(p.y, top) * step(.03, f));
        float lane = .05 + k * .085, car = frac(p.x * (2.2 - k * .4) * (k % 2 ? 1 : -1) - T * (.07 + .03 * k) + k * .3);
        c += (k % 2 ? float3(1, .25, .15) : float3(.8, .9, 1)) * smoothstep(.0045, 0, abs(p.y - lane)) * pow(car, 26) * smoothstep(1, .995, car) * 1.3;
    }
    return c;
}
float3 scene(float2 uv, float2 p) {
    float3 c; float h = -.27;
    if (p.y > h) c = town(p);
    else {
        float d = h - p.y; float2 q = p; q.y = h + d * 1.5;
        q.x += (noise(float2(p.x * 24, p.y * 65 + T * 2)) - .5) * .035 * (.4 + d * 4);
        c = town(q) * .55 + .02;
    }
    for (int i = 0; i < 3; i++) {
        float2 r = float2(p.x * (42 + i * 26) + p.y * 3 + i * 7, 0); float id = floor(r.x), a = hash(float2(id, i + 2));
        float v = frac(p.y * (1 + .5 * a) + T * (1.5 + a) + a * 9);
        c += smoothstep(.12, 0, abs(frac(r.x) - .5)) * smoothstep(.93, 1, 1 - v) * float3(.55, .65, .9) * (.34 - i * .08);
    }
    return c;
})",
                                     .75f, "Sci-fi"},
                                    {"Ember peaks", "Lava glowing through dark fantasy mountains",
                                     R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.55, .14, .05), float3(.04, .012, .035), smoothstep(-.2, .42, p.y));
    float ash = fbm(p * float2(2, 3.4) + float2(T * .025, -T * .012));
    c = lerp(c, float3(.05, .025, .04), smoothstep(.4, .75, ash) * .8);
    float2 v = p - float2(.24, 0);                                // the volcano
    float side = -.02 - abs(v.x) * 1.05 + .16 + .03 * noise(float2(v.x * 22, 1)), cone = min(side, .13);
    float plume = smoothstep(.09 + v.y * .3, 0, abs(v.x + .06 * (noise(float2(v.y * 5 - T * .25, 2)) - .5))) * smoothstep(.1, .17, v.y);
    c += plume * float3(1, .32, .08) * exp(-max(v.y - .1, 0) * 7) * (.6 + .5 * noise(float2(v.x * 12, v.y * 12 - T * 1.2)));
    float3 rock = float3(.07, .025, .035);
    float run = pow(saturate(1 - abs(v.x + .03 * sin(v.y * 24) + .05 * v.y) * 34), 1.5) * step(v.y, .13);
    rock += run * float3(1, .4, .08) * (.65 + .35 * noise(float2(v.x * 40, v.y * 22 + T * .7)));
    c = lerp(c, rock, smoothstep(.002, -.002, v.y - cone));
    for (int k = 0; k < 3; k++) {
        float x = p.x * (1.6 + k * .5) + k * 9.1 + T * .002 * k, peak = 0, a = .5, f = 2;
        for (int o = 0; o < 4; o++) { peak += a * (1 - abs(2 * noise(float2(x * f, k + o * 7)) - 1)); a *= .48; f *= 2.1; }
        float top = -.42 - k * .07 + peak * (.42 - k * .07), d = top - p.y;
        float3 m = lerp(float3(.11, .035, .045), float3(.018, .008, .014), k / 2.);
        float crack = 1 - abs(2 * fbm(float2(p.x * 7 + k * 5, p.y * 9)) - 1);
        m += pow(saturate(crack), 22) * float3(1, .33, .05) * (.5 + .5 * sin(T * .5 + p.x * 9 + k)) * smoothstep(.02, .15, d);
        c = lerp(c, m, smoothstep(.0015, -.0015, -d));
    }
    return c + float3(1, .42, .1) * (embers(p, 13) + .7 * embers(p + 9, 22) + .5 * embers(p + 3, 36));
})",
                                     .75f, "Fantasy"},
                                    {"Haunted woods", "Bare trees, drifting fog and watching eyes", R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.03, .04, .08), float3(.12, .13, .2), uv.y);
    float2 m = p - float2(-.3, .26);
    c += smoothstep(.075, .07, length(m)) * float3(.75, .78, .7) * (.8 + .2 * noise(p * 22)) + float3(.3, .33, .36) * .012 / (.02 + dot(m, m) * 3);
    for (int i = 0; i < 4; i++) {
        float k = i / 3., wide = lerp(.1, .34, k), x = p.x + T * .003 * (1 + i) + i * 3.17;
        float n = floor(x / wide), r = hash(float2(n, i + 2)), f = (frac(x / wide) - .5) * wide;
        float bend = .018 * (1 + k) * (noise(float2(p.y * 6, n)) - .5) * 2, thick = lerp(.006, .03, k) * (.6 + r);
        float at = f - (r - .5) * wide * .4 - bend, tree = smoothstep(.003, -.003, abs(at) - thick * (1.1 - p.y * .7));
        for (int b = 0; b < 4; b++) {                          // branches
            float y = -.05 + b * .13 + r * .08, side = (b % 2) * 2 - 1, out2 = at * side;
            float line2 = abs(p.y - y - out2 * (.6 + .5 * r) - .012 * sin(out2 * 60 + r * 9));
            tree = max(tree, smoothstep(.003, 0, line2 - thick * .28 * (1 - out2 / (wide * .42))) * step(0, out2) * step(out2, wide * .42));
        }
        float3 bark = lerp(float3(.1, .11, .17), float3(.008, .008, .015), k);
        c = lerp(c, bark, saturate(tree));
        float ground = -.3 - k * .13 + .04 * noise(float2(x * 5, i));
        c = lerp(c, bark * .8, smoothstep(.004, -.004, p.y - ground));
        float er = hash(float2(n, i + 40)), open = step(.08, frac(T * .13 + er)) * step(.62, er) * smoothstep(0, .3, sin(T * .25 + er * 60));
        float2 e = float2(abs(f + .3 * wide * (er - .5)) - .008, p.y + .17 + er * .08);
        c += open * smoothstep(.0045, .002, length(e * float2(1, 1.5))) * float3(1, .75, .2);
        float fog = fbm(float2(p.x * 1.6 + T * (.03 + .02 * i), p.y * 3.5 + i * 5));
        c = lerp(c, float3(.2, .22, .3), smoothstep(.35, .9, fog) * smoothstep(.15, -.4, p.y) * .55 * (1 - k * .4));
    }
    return c;
}
)",
                                     .75f, "Horror"},
                                    {"Stadium night", "Floodlights and camera flashes on match night", R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.02, .02, .07), float3(.13, .08, .26), saturate(1 - p.y * 2));
    float stand = .1 + p.x * p.x * .16, field = -.1 - .03 * p.x * p.x;
    if (p.y < stand && p.y > field) {
        float2 g = float2(p.x * 95 / (1 + p.x * p.x * .2), (p.y - p.x * p.x * .1) * 95), i = floor(g); float r = hash(i);
        c = lerp(float3(.05, .035, .1), float3(.2, .11, .3), r) * (.6 + .4 * smoothstep(field, stand, p.y));
        c *= .75 + .25 * sin(p.x * 8 - T * 1.6);                // a wave going round
        c *= step(.12, frac((p.y - p.x * p.x * .1) * 11));
        float f = hash(i + floor(T * 5 + r * 9));
        c += step(.9965, f) * smoothstep(.6, .1, length(frac(g) - .5)) * 2;
    }
    if (p.y <= field) {
        float z = 1 / (field - p.y + .09), x = p.x * z;
        c = lerp(float3(.03, .22, .1), float3(.05, .3, .13), step(.5, frac(z * .55)));
        c *= .75 + .25 * noise(float2(x * 60, z * 60));
        float w = z * .006;
        float lines = smoothstep(w * 1.5, w * .5, abs(x)) + smoothstep(w * 1.5, w * .5, abs(length(float2(x, (z - 5) * .8)) - 1.2));
        lines += smoothstep(w * 1.5, w * .5, abs(abs(x) - 4.6)) + smoothstep(.1, .05, abs(z - 5));
        c = lerp(c, .8, saturate(lines) * .7);
        c *= smoothstep(-.75, -.05, p.y) + .25;
    }
    for (int k = 0; k < 4; k++) {
        float2 l = float2((k - 1.5) * .46, .33 + .04 * abs(k - 1.5)), q = p - l;
        c = lerp(c, .02, smoothstep(.003, 0, abs(q.x) - .003) * step(q.y, 0) * step(stand, p.y));
        float2 b = float2(q.x / .055, q.y / .028);
        if (max(abs(b.x), abs(b.y)) < 1) c = lerp(.08, float3(1, .96, .9), smoothstep(.42, .25, length(frac((b * .5 + .5) * float2(5, 3)) - .5)));
        c += float3(.75, .72, 1) * .0035 / (.004 + dot(q, q)) * .35;
        float a = .35 * sin(T * .35 + k * 1.9), along = -q.y, off = abs(q.x - along * (a - l.x * .7));
        c += float3(.5, .45, .8) * smoothstep(.03 + along * .16, 0, off) * step(0, along) * .16 * exp(-along * 1.4);
    }
    return c;
}
)",
                                     .75f, "Sport"},
                                    {"Night race", "Speeding down a lit motorway", R"(
float3 scene(float2 uv, float2 p) {
    float bend = .22 * sin(T * .13), h = .04;
    float3 c = lerp(float3(.16, .06, .22), float3(.015, .012, .05), saturate((p.y - h) * 2.4));
    float cx = p.x + bend * .6 + T * .004, n = floor(cx * 26), tall = h + .02 + .13 * hash(float2(n, 3)) * (.4 + noise(float2(cx * 2, 1)));
    if (p.y > h - .01 && p.y < tall) {
        float2 g = float2(cx * 26 * 5, p.y * 120);
        c = float3(.03, .02, .07) + step(.72, hash(floor(g))) * step(.25, frac(g.x)) * step(.3, frac(g.y)) * lerp(float3(1, .7, .35), float3(.6, .5, 1), hash(float2(n, 9))) * .55;
    }
    if (p.y < h) {
        float d = h - p.y, z = .13 / d, mid = -bend * (1 - d / .54) * (1 - d / .54), x = (p.x - mid) * z * 3.2, far = z * 6 + T * 13;
        float road = 1.9, w = z * .012;
        c = float3(.045, .04, .06) * (.8 + .4 * noise(float2(x * 40, far * 3)));
        c += smoothstep(w * 2 + .02, w, abs(abs(x) - .62)) * step(.55, frac(far * .22)) * .75;
        c += smoothstep(w * 2 + .03, w, abs(abs(x) - road)) * float3(1, .85, .5) * .7;
        if (abs(x) > road + .1) c = float3(.02, .025, .04) * (.7 + .6 * noise(float2(x * 3, far)));
        c += float3(.6, .25, .9) * .05 / (.1 + abs(abs(x) - road)) * exp(-z * .06) * .5;
        c += float3(1, .92, .8) * exp(-x * x * 1.6) * smoothstep(2.6, .25, z) * .16;       // our headlights
        c += float3(.4, .15, .5) * exp(-d * 26) * .5;
    }
    for (int i = 0; i < 9; i++) {                               // lamps rushing past
        float t = frac(T * .42 + i / 9.), z = 9 * (1 - t) * (1 - t) + .28, d = .13 / z, side = (i % 2) * 2 - 1;
        float mid = -bend * pow(saturate(1 - d / .54), 2);
        float2 q = p - float2(mid + side * 2.3 / z / 3.2, h + .1 / z), l = q; float s = .012 / z;
        c += float3(1, .72, .4) * (smoothstep(s, s * .5, length(l * float2(.6, 1.5))) + .25 * s / (s * .6 + length(l) * 2)) * smoothstep(0, .2, t);
    }
    for (int j = 0; j < 4; j++) {                               // cars ahead, being caught
        float t = frac(T * (.05 + .013 * j) + j * .27), z = 5.5 * (1 - t) + .42, d = .13 / z, lane = (j % 3 - 1) * 1.22;
        float mid = -bend * pow(saturate(1 - d / .54), 2), s = .055 / z;
        float2 q = p - float2(mid + lane / z / 3.2, h - d + s * .42);
        float body = smoothstep(.0015, -.0015, max(abs(q.x) - s * (1 - .5 * saturate(q.y / s * 1.5)), abs(q.y) - s * .5));
        c = lerp(c, float3(.03, .02, .05), body * smoothstep(0, .1, t));
        float2 r = float2(abs(q.x) - s * .75, q.y + s * .02);
        c += float3(1, .08, .16) * (smoothstep(s * .17, s * .08, length(r * float2(.6, 1.3))) + .012 * s / (s * s * .1 + dot(r, r)) * s) * smoothstep(0, .1, t);
    }
    return c;
}
)",
                                     .75f, "Racing"},
                                    {"Deep sea", "Light, bubbles and fish far below the waves", R"(
float3 scene(float2 uv, float2 p) {
    float3 c = lerp(float3(.08, .42, .62), float3(.01, .04, .14), pow(uv.y, .7));
    float a = (p.x + .15) / (1.15 - p.y);
    float rays = noise(float2(a * 9 + T * .08, T * .12)) * noise(float2(a * 21 - T * .1, 4 + T * .1));
    c += float3(.35, .75, .8) * rays * smoothstep(-.4, .5, p.y) * .75;
    for (int i = 0; i < 3; i++) {
        float k = i / 2., s = 5. - i * 1.4, dir = (i % 2) * 2 - 1;
        float2 q = float2(p.x * dir + T * (.02 + .012 * i), p.y + .04 * sin(T * .3 + p.x * 3 + i)) * s, n = floor(q); float r = hash(n + i * 17);
        float2 f = frac(q) - .5 - (float2(hash(n + 3), hash(n + 8)) - .5) * .5; f.x = -f.x;
        float size = .1 + .09 * r, wag = .035 * sin(T * 6 + r * 40) * saturate(-f.x / size + .3);
        float2 b = float2(f.x, f.y + wag);
        float fish = smoothstep(.012, -.012, length(b * float2(1, 2.4)) - size * .8);
        float tail = smoothstep(.012, -.012, abs(b.y) - (-b.x - size * .55) * .75) * step(-b.x, size * 1.35) * step(size * .55, -b.x);
        c = lerp(c, lerp(float3(.05, .22, .36), float3(.02, .06, .13), k), max(fish, tail) * step(.66, r) * smoothstep(-.42, -.2, p.y) * .9);
    }
    for (int j = 0; j < 3; j++) {
        float k = j / 2., x = p.x + j * 2.3 + T * .002, g = -.36 - k * .06 + .11 * noise(float2(x * 3, j)) * (1.3 - k);
        float3 rock = lerp(float3(.02, .13, .22), float3(.005, .02, .05), k);
        c = lerp(c, rock, smoothstep(.004, -.004, p.y - g));
        float cell = .055 + .02 * j, n = floor(x / cell), r = hash(float2(n, j + 30)), up = (p.y - g + .02) / (.12 + .22 * r);
        float sway = .018 * sin(T * .8 + p.y * 14 + r * 20) * saturate(up), f = (frac(x / cell) - .5) * cell - sway;
        c = lerp(c, lerp(float3(.03, .3, .26), float3(.01, .06, .08), k) * (.7 + .6 * up), smoothstep(.002, -.002, abs(f) - .0075 * (1 - up) * (1 + .5 * sin(up * 40))) * step(up, 1) * step(0, up) * step(.45, r));
    }
    for (int b = 0; b < 3; b++) {
        float s = 9 + b * 7; float2 q = float2(p.x + .01 * sin(T * 2 + p.y * 20), p.y - T * (.05 + .02 * b)) * s, n = floor(q); float r = hash(n + b * 5);
        float2 f = frac(q) - .5 - (float2(hash(n + 1), hash(n + 4)) - .5) * .6; float l = length(f), z = .05 + .07 * r;
        c += step(.88, r) * (smoothstep(.025, 0, abs(l - z)) * .35 + smoothstep(.03, 0, length(f - float2(-.35, .35) * z)) * .5);
    }
    return c * (1.05 - .5 * dot(p, p));
}
)",
                                     .75f, "Adventure & more"},
                                    {"Dungeon", "Torchlight flickering down a stone hall", R"(
float3 scene(float2 uv, float2 p) {
    float2 q = p + float2(.012 * sin(T * .21), .008 * sin(T * .33)); float walk = .35 * sin(T * .05);
    float2 a = abs(q) / float2(.62, .36); float side = step(a.y, a.x), m = max(a.x, a.y) + .0001, z = 1 / m;
    float2 t = side > .5 ? float2(z * 2.6 + walk, q.y / .36 * z * 1.5) : float2(z * 2.6 + walk, q.x / .62 * z * 2.6);
    float row = floor(t.y * 2.2); float2 b = float2(t.x * 1.1 + .5 * fmod(abs(row), 2), t.y * 2.2), f = abs(frac(b) - .5);
    float r = hash(floor(b) + side * 50);
    float gap = smoothstep(.5, .44, f.x) * smoothstep(.5, .42, f.y);
    float3 c = lerp(float3(.2, .17, .22), float3(.32, .27, .3), r) * lerp(.22, 1, gap) * (.65 + .5 * fbm(t * 5));
    float light = 0; float3 flames = 0;
    for (int i = 0; i < 5; i++) {
        float d = i * .85 + .95 - walk * .0, zf = 1 / d, flick = .8 + .2 * noise(float2(T * 6, i * 7)) + .1 * sin(T * 17 + i * 3);
        light += flick * exp(-abs(z - d) * 2.6) * (side > .5 ? exp(-pow(abs(t.y - .1), 2) * .5) : .55);
        for (int s = -1; s <= 1; s += 2) {
            float2 l = float2(s * .56 * zf, .06 * zf), e = (q - l) / zf; e.x += .02 * noise(float2(T * 3 + i, e.y * 14)) * step(0, e.y) - .01;
            float shape = length(float2(e.x * (2.4 + 6 * max(e.y, 0)), e.y * (e.y > 0 ? .85 : 2.4)));
            float fire = smoothstep(.07, .0, shape + .035 * noise(float2(e.x * 40, e.y * 30 - T * 7)));
            flames += lerp(float3(1, .3, .05), float3(1, .85, .45), fire) * fire * 1.5 + float3(1, .42, .12) * .0012 / (.004 + dot(e, e)) * flick * saturate(1.4 - d * .25);
            float stick = smoothstep(.003, -.003, max(abs(e.x) - .011, abs(e.y + .1) - .07));
            c = lerp(c, float3(.06, .035, .03), stick);
        }
    }
    c *= float3(1.5, .82, .48) * light * 1.1 + float3(.05, .04, .1);
    c *= saturate(1.7 - z * .2); c = lerp(c, float3(.015, .01, .03), smoothstep(3.4, 7, z));
    float2 e2 = float2(abs(q.x) - .014, q.y - .008);           // something waiting at the end
    c += smoothstep(.0045, .002, length(e2 * float2(1, 1.6))) * float3(.75, .25, 1) * smoothstep(-.1, .3, sin(T * .4)) * step(.06, frac(T * .23));
    c += flames + float3(1, .5, .2) * embers(p, 26) * .5;
    return c * (1.1 - .6 * dot(p, p));
}
)",
                                     .75f, "Fantasy"},
                                    {"Ringed planet", "A gas giant, its rings and passing ships", R"(
float3 scene(float2 uv, float2 p) {
    float3 c = float3(.012, .01, .03) + stars(p + T * .0008, 38) + .7 * stars(p + 4 + T * .0005, 70);
    c += float3(.22, .08, .4) * pow(fbm(p * 1.7 + 3), 3) * 1.6;
    float2 o = p - float2(.2, -.02); float rad = .27, l = length(o);
    float2x2 tilt = float2x2(.94, .34, -.34, .94); float2 q = mul(tilt, o), ring = float2(q.x, q.y * 4.2); float rr = length(ring);
    float bands = .45 + .55 * noise(float2(rr * 75, 2)) * smoothstep(.02, .035, abs(rr - .47));
    float dust = .8 + .4 * noise(float2(atan2(ring.y, ring.x) * 30 + T * .25, rr * 60));
    float isRing = smoothstep(.345, .36, rr) * smoothstep(.6, .57, rr) * bands * dust;
    float3 rc = lerp(float3(.95, .72, .6), float3(.55, .42, .9), saturate((rr - .36) * 4.5));
    float shade = 1 - .85 * smoothstep(.02, -.02, abs(dot(o, float2(.45, .89))) - rad * .93) * step(0, dot(o, float2(.89, -.45))) * step(0, q.y);
    if (l < rad + .003) {
        float zz = sqrt(max(rad * rad - l * l, 0)); float3 n = float3(o, zz) / rad; float2 s = mul(tilt, n.xy);
        float y = s.y + .035 * (fbm(float2(s.x * 3 + T * .03, s.y * 9)) - .5) * 2;
        float3 g = lerp(float3(.85, .5, .42), float3(.38, .2, .62), noise(float2(y * 11, 1)));
        g = lerp(g, float3(1, .82, .66), smoothstep(.55, .9, noise(float2(y * 23 + 4, s.x * .8 + T * .04))) * .6);
        float sun = saturate(dot(n, normalize(float3(-.75, .45, .45))));
        g *= sun * 1.25 + .015; g += float3(.6, .4, 1) * pow(1 - zz / rad, 3) * sun * .8;
        c = lerp(c, g, smoothstep(.0025, -.001, l - rad));
    } else c += float3(.45, .25, .8) * exp(-(l - rad) * 28) * .35 * saturate(.5 - dot(o, float2(.75, -.45)) * 3);
    if (l > rad || q.y < 0) c = lerp(c, rc * shade, isRing * .85);
    float2 mo = p - float2(-.52 + .02 * sin(T * .03), .25); float ml = length(mo);
    if (ml < .042) { float3 n = float3(mo, sqrt(.042 * .042 - ml * ml)) / .042; c = lerp(c, float3(.6, .58, .7) * (.7 + .4 * noise(mo * 120)) * (saturate(dot(n, normalize(float3(-.75, .45, .45)))) + .02), smoothstep(.042, .0405, ml)); }
    for (int i = 0; i < 4; i++) {
        float t = frac(T * (.018 + .006 * i) + i * .31), s = (i % 2) * 2 - 1;
        float2 at = float2(s * (t * 2.4 - 1.2), -.3 + .17 * i + .09 * t), e = p - at; float back = -e.x * s;
        c += float3(.6, .8, 1) * (smoothstep(.0028, .001, length(e)) + smoothstep(.0014, 0, abs(e.y + back * .037 * s * s)) * step(0, back) * smoothstep(.13, 0, back) * .55);
    }
    return c;
}
)",
                                     .75f, "Sci-fi"}};

struct Constants {
    float w, h, t, light, pw, ph, mx, my, follow, spare[3];
};

Painter::Painter(ID3D11Device* d, ID3D11DeviceContext* c)
    : dev(d), ctx(c), scenes(kScenes.size()), effects(kEffects.size()) {
    static const char* code =
        "float4 main(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); }";
    ComPtr<ID3DBlob> b, e;
    if (SUCCEEDED(D3DCompile(code, strlen(code), nullptr, nullptr, nullptr, "main", "vs_4_0", 0, 0, &b, &e)))
        dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs);
    D3D11_BUFFER_DESC bd{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    dev->CreateBuffer(&bd, nullptr, &cb);
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    dev->CreateSamplerState(&sd, &smooth);
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    dev->CreateRasterizerState(&rd, &flat);
    D3D11_BLEND_DESC on{};
    auto& t = on.RenderTarget[0];
    t.BlendEnable = TRUE;
    t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_ONE;
    t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    dev->CreateBlendState(&on, &over);
}

ComPtr<ID3D11PixelShader> Painter::Compile(const std::string& code) {
    ComPtr<ID3DBlob> b, e;
    ComPtr<ID3D11PixelShader> ps;
    auto all = kShared + code;
    if (FAILED(D3DCompile(all.data(), all.size(), nullptr, nullptr, nullptr, "main", "ps_4_0",
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e)))
        error = e ? std::string((const char*)e->GetBufferPointer(), e->GetBufferSize()) : "It couldn't be compiled.";
    else
        dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps);
    return ps;
}

bool Painter::Draw(ID3D11PixelShader* ps, float t, float pw, float ph, ID3D11RenderTargetView* to, int w, int h,
                   ID3D11BlendState* mix) {
    if (!ps || !vs || !cb || !to) return false;
    Constants k{(float)w, (float)h, t, light, pw, ph, mouseX, mouseY, follow ? 1.f : 0.f, {}};
    ctx->UpdateSubresource(cb.Get(), 0, nullptr, &k, 0, 0);
    D3D11_VIEWPORT v{0, 0, (float)w, (float)h, 0, 1};
    ctx->RSSetViewports(1, &v);
    ctx->RSSetState(flat.Get());
    ctx->OMSetRenderTargets(1, &to, nullptr);
    ctx->OMSetBlendState(mix, nullptr, 0xffffffff);
    ctx->OMSetDepthStencilState(nullptr, 0);
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs.Get(), nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->PSSetShader(ps, nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, cb.GetAddressOf());
    ctx->PSSetSamplers(0, 1, smooth.GetAddressOf());
    ctx->Draw(3, 0);
    ID3D11RenderTargetView* none = nullptr;
    ctx->OMSetRenderTargets(1, &none, nullptr);
    return true;
}

bool Painter::DrawScene(int i, double t, ID3D11RenderTargetView* to, int w, int h) {
    if (i < 0 || i >= (int)kScenes.size()) return false;
    if (!scenes[i]) scenes[i] = Compile(std::string(kScenes[i].code) + kMain);
    return Draw(scenes[i].Get(), (float)std::fmod(t, 7200.), 0, 0, to, w, h);
}

bool Painter::DrawEffect(int i, double t, ID3D11RenderTargetView* to, int w, int h) {
    if (i < 1 || i >= (int)kEffects.size()) return false;
    if (!effects[i])
        effects[i] = Compile(std::string(kEffects[i].code) + R"(
float4 main(float4 pos : SV_Position) : SV_Target {
    float2 uv = pos.xy / R; float4 e = saturate(effect(uv, float2((uv.x - .5) * R.x / R.y, .5 - uv.y)));
    return float4(e.rgb * Light, e.a);
})");
    return Draw(effects[i].Get(), (float)std::fmod(t, 7200.), 0, 0, to, w, h, over.Get());
}

bool Painter::DrawPicture(ID3D11ShaderResourceView* pic, int pw, int ph, ID3D11RenderTargetView* to, int w, int h) {
    if (!picture)
        picture = Compile(R"(
Texture2D pic : register(t0); SamplerState s : register(s0);
float4 main(float4 pos : SV_Position) : SV_Target {
    float k = max(R.x / P.x, R.y / P.y) * (1 + .05 * Follow);    // fills the screen, cropping what doesn't fit
    float2 room = (1 - R / (P * k)) * .5;
    return float4(pic.Sample(s, .5 + room * Mouse * Follow + (pos.xy - R * .5) / (P * k)).rgb * Light, 1);
})");
    ctx->PSSetShaderResources(0, 1, &pic);
    bool ok = Draw(picture.Get(), 0, (float)pw, (float)ph, to, w, h);
    ID3D11ShaderResourceView* none = nullptr;
    ctx->PSSetShaderResources(0, 1, &none);
    return ok;
}

// Game artwork is much wider than a screen, so there's room to drift slowly across it, with sparks in its own colour
bool Painter::DrawArt(ID3D11ShaderResourceView* pic, int pw, int ph, double t, ID3D11RenderTargetView* to, int w,
                      int h) {
    if (!art)
        art = Compile(R"(
Texture2D pic : register(t0); SamplerState s : register(s0);
float4 main(float4 pos : SV_Position) : SV_Target {
    float2 uv = pos.xy / R, p = float2((uv.x - .5) * R.x / R.y, .5 - uv.y);
    float k = max(R.x / P.x, R.y / P.y) * (1.06 + .03 * sin(T * .11));
    float2 view = R / (P * k), room = (1 - view) * .5;
    float2 mid = .5 + room * lerp(float2(sin(T * .055), .8 * sin(T * .083 + 1)), Mouse, .6 * Follow);
    float2 at = mid + (uv - .5) * view;
    float3 c = pic.Sample(s, at).rgb, tone = 0;
    for (int i = 0; i < 9; i++) tone += pic.Sample(s, float2(.17 + .33 * (i % 3), .2 + .3 * (i / 3))).rgb;
    tone = lerp(1, tone / max(max(tone.r, max(tone.g, tone.b)), .01), .75);
    float haze = fbm(p * float2(1.4, 2.6) + float2(T * .04, -T * .01));
    c += tone * smoothstep(.5, .95, haze) * .22 * smoothstep(.2, 1, uv.y);
    float beam = smoothstep(.12, 0, abs(p.x + p.y * .6 - 2.6 * (frac(T / 17) - .5)));
    c += c * beam * .3;
    c += tone * (embers(p, 12) + .7 * embers(p + 7, 21) + .4 * embers(p + 2, 34)) * smoothstep(.05, .7, uv.y);
    c *= 1 - .5 * dot(uv - .5, uv - .5);
    return float4(saturate(c) * Light + (hash(pos.xy) - .5) / 255, 1);
})");
    ctx->PSSetShaderResources(0, 1, &pic);
    bool ok = Draw(art.Get(), (float)std::fmod(t, 7200.), (float)pw, (float)ph, to, w, h);
    ID3D11ShaderResourceView* none = nullptr;
    ctx->PSSetShaderResources(0, 1, &none);
    return ok;
}
