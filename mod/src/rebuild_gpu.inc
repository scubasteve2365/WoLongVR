// WoLongVR. Copyright (c) 2026 scubasteve2365. MIT licence.
// Rebuilt Stereo steps 3 and 4 (RESTEREO_PLAN.md), after Rift Apart VR's rebuild (same author, MIT). Included after rebuild.inc.

// ---------------------------------------------------------------- step 3: both eyes' cameras every tick
// World-to-clip (record +0x100, row vectors, reversed Z) of each eye for the tick being drawn, including an eye not drawn.
static float g_rbVP[2][16];
static std::atomic<int> g_rbFilter{3};  // build 88: 3 = 5-tap Catmull-Rom (Experimental row Rebuilt sharpness, Sharp); build 89: default
  // build 67 lab `rbfilter`: 1 Catmull-Rom colour fetch (scored 0.1-0.3 dB worse than bilinear on RigB), 0 bilinear
static bool g_rbVizAll = false;  // lab `rbviz 1`: every rebuilt eye shows where its pixels came from (build 68)
static int g_rbEdgeB = -1;            // lab `rbpairp near move lum edge`: paired second picture's outline rules (-1: same)
static std::atomic<int> g_rbEdge{18};  // ghost 74g8 default 18 (Fill gaps: no character copy at any World scale, RE_NOTES 2026-12-05); build 74 was 2;  // build 74 default 2 (Steve, build 73: Full shimmers more on branches); 6 = own empty (2) + held colour next to a nearer depth step (4)  // lab `rbedge`: build 71 outline rules (bit 1 own nearer at centre, bit 2 own empty)
static float g_rbNearB = 0, g_rbMoveB = 0, g_rbLumB = 0;  // lab `rbpairp near move`: the paired second picture with these instead (0: same)
static int g_rbFiltB = -1; static bool g_rbVizB = true;  // lab `rbpairf F`: the paired second picture uses filter F instead of the source map
static int g_pktNow = 0, g_pktPrev = 0;  // packet +0x256 of this pair and the one before (lab, build 67)
static bool g_rbHaveVP = false;
// Guide step 6 (build 48): the camera each eye's saved picture and depth were drawn with (its "held" image).
static float g_rbHeldVP[2][16];
static bool g_rbHeldOk[2] = {false, false};
// Build 74g (H2): the rebuild ran at Present with the live matrices above, which belong to the window thread's latest draw.
// The saved picture can be an older draw (VIEWS lag). Each draw's matrices are now kept under its draw number (the same
// number the views travel with) and the rebuild takes the ones of the draw whose picture it rebuilds from.
struct RbDrawMats { uint32_t no; float vp[2][16], held[2][16], prev[2][16]; bool heldOk[2]; };
static RbDrawMats g_rbDrawRing[16];
static std::atomic<int> g_rbRingOn{1};
static std::atomic<int> g_rbJitBOn{0}; static std::atomic<float> g_rbJitBx{1.f}, g_rbJitBy{1.f};  // lab `rbjitb sx sy` / `rbjitb off`      // lab `rbring 0|1`
static uint32_t g_rbRunNo = 0;              // window thread: draw number of the picture the next RbRun rebuilds from (0: live)
static std::atomic<uint64_t> c_rbRingUse{0}, c_rbRingDiff{0}, c_rbRingMiss{0};
static void RbNoteDraw(uint32_t no) {  // window thread, when a draw gets its number (after its matrices were set)
    RbDrawMats& r = g_rbDrawRing[no & 15];
    r.no = 0;
    memcpy(r.vp, g_rbVP, sizeof r.vp); memcpy(r.held, g_rbHeldVP, sizeof r.held); memcpy(r.prev, g_rbPrevVP, sizeof r.prev);
    r.heldOk[0] = g_rbHeldOk[0]; r.heldOk[1] = g_rbHeldOk[1];
    r.no = no;
}

// ---------------------------------------------------------------- step 4: rebuild one eye from the other (first version)
// Guide step 5: clear a depth map, forward-splat every depth texel of the source eye into the target eye's view (nearest
// wins, reversed Z so the larger value), then for each output pixel take the nearest depth of the 3x3 map texels around it,
// put it back in the world from the target camera and fetch the source colour where that point lands. Sky (no depth):
// treated as very far, so it only turns.
static const char kRbHlsl[] =
"cbuffer C : register(b0) {\n"
"    row_major float4x4 srcInv; row_major float4x4 dstVP; row_major float4x4 dstInv; row_major float4x4 srcVP;\n"
"    uint2 ds; uint2 os;\n"
"    row_major float4x4 heldInv; row_major float4x4 heldVP; uint own; float nearer; uint filt; uint edge;\n"
"    row_major float4x4 srcPrev; row_major float4x4 heldPrev; float moveThr; float lumThr; float2 srcJit;\n"
"    float2 heldJit; float jitSign; float viz; uint closeR0; uint closeMin0; float closeTol0; float closeFar0; uint gapR; uint skySel;\n"
"    uint look; uint lookPad0; uint lookPad1; uint lookPad2;\n"
"};\n"
"RWTexture2D<uint> tagOut : register(u3);  // build 91: look probe, where each rebuilt pixel came from\n"
"void Tag(uint2 id, uint v) { if (look & 1) tagOut[id] = v; }\n"
"Texture2D<float4> srcColor : register(t0);\n"
"Texture2D<float> srcDepth : register(t1);\n"
"RWTexture2D<uint> map : register(u0);\n"
"RWTexture2D<float4> outColor : register(u1);\n"
"Texture2D<float4> heldColor : register(t2);\n"
"Texture2D<float> heldDepth : register(t3);\n"
"RWTexture2D<uint> ownMap : register(u2);\n"
"Texture2D<float2> srcMv : register(t4);\n"
"Texture2D<float2> heldMv : register(t5);\n"
"// Build 53: how far a texel moved by itself in one draw (uv): where its camera alone would put it before, against where\n"
"// the game's motion vector says it was (the game's vectors are 2 x (now - before) in uv, measured on RigB).\n"
"float ObjMove(float2 uv, float d, float4x4 inv, float4x4 prevVP, float2 mv) {\n"
"    float2 n = uv * 2 - 1; n.y = -n.y;\n"
"    float4 w = mul(float4(n, d, 1), inv); w /= w.w;\n"
"    float4 c = mul(w, prevVP);\n"
"    float2 pc = float2(c.x / c.w * 0.5 + 0.5, -c.y / c.w * 0.5 + 0.5);\n"
"    return length(pc - (uv - mv * 0.5));\n"
"}\n"
"SamplerState lin : register(s0);\n"
"// Build 67: Catmull-Rom (9 bilinear taps) instead of one bilinear tap. Bilinear softens every edge by a different amount\n"
"// each frame the picture moves by part of a pixel, so the rebuilt frames were softer than the drawn ones and edges\n"
"// flickered while the head moved (Steve, build 66). Kept inside the 2x2 texels around it, so it cannot ring.\n"
"float4 FetchF(Texture2D<float4> t, float2 uv, uint fm) {\n"
"    if (fm == 2) return t[min(int2(uv * float2(os)), int2(os) - 1)];\n"
"    if (!fm) return t.SampleLevel(lin, uv, 0);\n"
"    float2 sz = float2(os), sp = uv * sz, t1 = floor(sp - 0.5) + 0.5, f = sp - t1;\n"
"    float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);\n"
"    float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);\n"
"    float2 w12 = w1 + w2, o12 = w2 / w12;\n"
"    float2 p0 = (t1 - 1) / sz, p3 = (t1 + 2) / sz, p12 = (t1 + o12) / sz;\n"
"    float4 r;\n"
"    if (fm == 3) {  // build 88: 5 taps (the 9 without the corners), weights renormalised\n"
"        float wc = w12.x * w12.y, wu = w12.x * w0.y, wd = w12.x * w3.y, wl = w0.x * w12.y, wr = w3.x * w12.y;\n"
"        r = (t.SampleLevel(lin, p12, 0) * wc + t.SampleLevel(lin, float2(p12.x, p0.y), 0) * wu + t.SampleLevel(lin, float2(p12.x, p3.y), 0) * wd\n"
"           + t.SampleLevel(lin, float2(p0.x, p12.y), 0) * wl + t.SampleLevel(lin, float2(p3.x, p12.y), 0) * wr) / (wc + wu + wd + wl + wr);\n"
"    } else\n"
"    r = t.SampleLevel(lin, float2(p0.x, p0.y), 0) * w0.x * w0.y + t.SampleLevel(lin, float2(p12.x, p0.y), 0) * w12.x * w0.y + t.SampleLevel(lin, float2(p3.x, p0.y), 0) * w3.x * w0.y\n"
"             + t.SampleLevel(lin, float2(p0.x, p12.y), 0) * w0.x * w12.y + t.SampleLevel(lin, float2(p12.x, p12.y), 0) * w12.x * w12.y + t.SampleLevel(lin, float2(p3.x, p12.y), 0) * w3.x * w12.y\n"
"             + t.SampleLevel(lin, float2(p0.x, p3.y), 0) * w0.x * w3.y + t.SampleLevel(lin, float2(p12.x, p3.y), 0) * w12.x * w3.y + t.SampleLevel(lin, float2(p3.x, p3.y), 0) * w3.x * w3.y;\n"
"    int2 b = clamp(int2(t1 - 0.5), int2(0, 0), int2(os) - 2);\n"
"    float4 a0 = t[b], a1 = t[b + int2(1, 0)], a2 = t[b + int2(0, 1)], a3 = t[b + int2(1, 1)];\n"
"    return clamp(r, min(min(a0, a1), min(a2, a3)), max(max(a0, a1), max(a2, a3)));\n"
"}\n"
"float4 Fetch(Texture2D<float4> t, float2 uv) { return FetchF(t, uv, filt); }\n"
"// ghost 74g9 (Steve's sky, one eye dithered, one smooth): skySel bits 0-1 the sky's fetch (0 as filt, 1 Catmull-Rom,\n"
"// 2 nearest texel), bit 2 the sky from the drawn eye first (same tick) instead of the held picture.\n"
"float4 FetchSky(Texture2D<float4> t, float2 uv) { uint m = skySel & 3; return FetchF(t, uv, m ? m : filt); }\n"
"[numthreads(16, 16, 1)] void Clear(uint2 id : SV_DispatchThreadID) { if (all(id < ds)) { map[id] = 0; ownMap[id] = 0; } }\n"
"[numthreads(16, 16, 1)] void SplatOwn(uint2 id : SV_DispatchThreadID) {\n"
"    if (!own || any(id >= ds)) return;\n"
"    float d = heldDepth[id];\n"
"    if (d <= 0) return;\n"
"    float2 n = (float2(id) + 0.5 + heldJit * jitSign) / float2(ds) * 2 - 1; n.y = -n.y;\n"
"    float4 w = mul(float4(n, d, 1), heldInv); w /= w.w;\n"
"    float4 c = mul(w, dstVP);\n"
"    if (c.w <= 0) return;\n"
"    float3 q = c.xyz / c.w;\n"
"    float2 p = float2(q.x * 0.5 + 0.5, -q.y * 0.5 + 0.5) * float2(ds);\n"
"    if (p.x < 0 || p.y < 0 || p.x >= ds.x || p.y >= ds.y || q.z <= 0) return;\n"
"    uint v = asuint(q.z) & ~1u;\n"
"    if (own >= 3 && ObjMove((float2(id) + 0.5 + heldJit * jitSign) / float2(ds), d, heldInv, heldPrev, heldMv[id]) > moveThr) v |= 1;\n"
"    InterlockedMax(ownMap[uint2(p)], v);\n"
"}\n"
"[numthreads(16, 16, 1)] void Splat(uint2 id : SV_DispatchThreadID) {\n"
"    if (any(id >= ds)) return;\n"
"    float d = srcDepth[id];\n"
"    if (d <= 0) return;\n"
"    float2 n = (float2(id) + 0.5 + srcJit * jitSign) / float2(ds) * 2 - 1; n.y = -n.y;\n"
"    float4 w = mul(float4(n, d, 1), srcInv); w /= w.w;\n"
"    float4 c = mul(w, dstVP);\n"
"    if (c.w <= 0) return;\n"
"    float3 q = c.xyz / c.w;\n"
"    float2 p = float2(q.x * 0.5 + 0.5, -q.y * 0.5 + 0.5) * float2(ds);\n"
"    if (p.x < 0 || p.y < 0 || p.x >= ds.x || p.y >= ds.y || q.z <= 0) return;\n"
"    uint v = asuint(q.z) & ~1u;\n"
"    if (own >= 3 && ObjMove((float2(id) + 0.5 + srcJit * jitSign) / float2(ds), d, srcInv, srcPrev, srcMv[id]) > moveThr) v |= 1;\n"
"    InterlockedMax(map[uint2(p)], v);\n"
"}\n"
"// Build 55 (guide step 9): which depth for this output pixel. Edges: of the four map texels around it (and the 3x3\n"
"// nearest), keep the one whose depth the source picture agrees with best where it lands. Gaps: nothing near, so the\n"
"// farthest depth within 8 texels (filled from the background side, not from whatever is nearest).\n"
"float PickDepth(bool fromOwn, float2 uv, int2 m, float2 n, uint nearest) {\n"
"    float2 f = uv * float2(ds) - 0.5; int2 b = int2(floor(f));\n"
"    uint cand[5]; cand[4] = nearest;\n"
"    [unroll] for (int k = 0; k < 4; k++) { int2 t = clamp(b + int2(k & 1, k >> 1), int2(0, 0), int2(ds) - 1); cand[k] = fromOwn ? ownMap[t] : map[t]; }\n"
"    float bestErr = 1e9, bestD = 0;\n"
"    [unroll] for (int k2 = 0; k2 < 5; k2++) {\n"
"        if (!cand[k2]) continue;\n"
"        float d = asfloat(cand[k2] & ~1u);\n"
"        float4 w = mul(float4(n, d, 1), dstInv); w /= w.w;\n"
"        float4 c = mul(w, fromOwn ? heldVP : srcVP);\n"
"        float3 q = c.xyz / c.w;\n"
"        int2 st = clamp(int2(float2(q.x * 0.5 + 0.5, -q.y * 0.5 + 0.5) * float2(ds) - (fromOwn ? heldJit : srcJit) * jitSign), int2(0, 0), int2(ds) - 1);\n"
"        float sd = fromOwn ? heldDepth[st] : srcDepth[st];\n"
"        float err = abs(sd - q.z) / max(q.z, 1e-7);\n"
"        if (err < bestErr) { bestErr = err; bestD = d; }\n"
"    }\n"
"    if (bestD > 0) return bestD;\n"
"    uint far = 0xffffffff;\n"
"    for (int y = -8; y <= 8; y += 2) for (int x = -8; x <= 8; x += 2) {\n"
"        int2 t = clamp(m + int2(x, y), int2(0, 0), int2(ds) - 1);\n"
"        uint v = fromOwn ? ownMap[t] : map[t];\n"
"        if (v) far = min(far, v);\n"
"    }\n"
"    return far != 0xffffffff ? asfloat(far & ~1u) : 0;\n"
"}\n"
"[numthreads(16, 16, 1)] void Resolve(uint2 id : SV_DispatchThreadID) {\n"
"    if (any(id >= os)) return;\n"
"    float2 uv = (float2(id) + 0.5) / float2(os);\n"
"    int2 m = int2(uv * float2(ds));\n"
"    uint best = 0;\n"
"    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {\n"
"        int2 t = clamp(m + int2(x, y), int2(0, 0), int2(ds) - 1);\n"
"        best = max(best, map[t]);\n"
"    }\n"
"    float2 n = uv * 2 - 1; n.y = -n.y;\n"
"    if (own) {\n"
"        uint ob = 0;\n"
"        [unroll] for (int y2 = -1; y2 <= 1; y2++) [unroll] for (int x2 = -1; x2 <= 1; x2++) {\n"
"            int2 t = clamp(m + int2(x2, y2), int2(0, 0), int2(ds) - 1);\n"
"            ob = max(ob, ownMap[t]);\n"
"        }\n"
"        float od = ob ? asfloat(ob) : 0, cd = best ? asfloat(best) : 0;\n"
"        bool useOwn = ob != 0 ? !(cd > od * nearer) : best == 0;\n"
"        // own = 2 (build 49): where the own image is clearly nearer than what the drawn eye sees here, the thing it\n"
"        // held has moved away (a still thing would splat to the same place from both eyes): take the drawn eye.\n"
"        if (own == 2 && ob != 0 && best != 0 && od > cd * nearer) useOwn = false;\n"
"        // own = 3 (build 53, guide step 8): things that move by themselves come from the drawn eye (this tick's pose):\n"
"        // where the held image has a moving thing, and where the drawn eye sees a moving thing at about the same depth or nearer.\n"
"        if (own >= 3 && best != 0 && ((ob & 1) || ((best & 1) && cd >= od * 0.97))) useOwn = false;\n"
"        // build 71 outline: at this texel itself (not the 3x3 nearest). edge 1: the own picture holds something clearly\n"
"        // nearer than what the drawn eye sees here (revealed background); edge 2: own has nothing, drawn has. Take drawn.\n"
"        if (edge != 0 && useOwn && best != 0) {\n"
"            uint oc1 = ownMap[m], dc1 = map[m];\n"
"            if ((edge & 1) && oc1 != 0 && dc1 != 0 && asfloat(oc1) > asfloat(dc1) * nearer) useOwn = false;\n"
"            if ((edge & 2) && oc1 == 0 && dc1 != 0) useOwn = false;\n"
"        }\n"
"        if (useOwn) {\n"
"            float d2 = ob ? od : 1e-7;\n"
"            if (own >= 4) { float pd = PickDepth(true, uv, m, n, ob); d2 = pd > 0 ? pd : 1e-7; }\n"
"            // ghost 74g (edge 32: 2 texels, 64: 4, both 6): fringe moves with the thing in front. Hair, fur and spike tips\n"
"            // are thinner than a depth texel: the depth (DLSS input size, jittered) holds a strand on some texels and the\n"
"            // background on the next, but the colour (DLSS output) holds the whole strand. Per pixel, half the strand went\n"
"            // with the background: speckled hair and fur on every rebuilt frame (end-to-end crops). Near a clearly nearer\n"
"            // thing, the pixel is moved with that thing when the held picture shows it around the landing point.\n"
"            if (edge & 96) {\n"
"                int R = ((edge & 32) ? 2 : 0) + ((edge & 64) ? 4 : 0); uint mx = 0;\n"
"                [loop] for (int r5 = 1; r5 <= R; r5++) [unroll] for (int k5 = 0; k5 < 8; k5++) {\n"
"                    int2 dv = int2(k5 == 0 || k5 == 1 || k5 == 7 ? 1 : k5 == 3 || k5 == 4 || k5 == 5 ? -1 : 0, k5 == 1 || k5 == 2 || k5 == 3 ? 1 : k5 == 5 || k5 == 6 || k5 == 7 ? -1 : 0);\n"
"                    mx = max(mx, ownMap[clamp(m + dv * r5, int2(0, 0), int2(ds) - 1)]);\n"
"                }\n"
"                mx = max(mx, ob);\n"
"                float dn = asfloat(mx & ~1u);\n"
"                if (mx != 0 && dn > d2 * 1.3) {\n"
"                    float4 w5 = mul(float4(n, dn, 1), dstInv); w5 /= w5.w;\n"
"                    float4 c5 = mul(w5, heldVP);\n"
"                    float2 s5 = float2(c5.x / c5.w * 0.5 + 0.5, -c5.y / c5.w * 0.5 + 0.5);\n"
"                    int2 h5 = int2(s5 * float2(ds) - heldJit * jitSign); float hx = 0;\n"
"                    [unroll] for (int y5 = -1; y5 <= 1; y5++) [unroll] for (int x5 = -1; x5 <= 1; x5++) hx = max(hx, heldDepth[clamp(h5 + int2(x5, y5), int2(0, 0), int2(ds) - 1)]);\n"
"                    if (hx * nearer >= dn && hx <= dn * nearer) { d2 = dn; }\n"
"                }\n"
"            }\n"
"            float4 w2 = mul(float4(n, d2, 1), dstInv); w2 /= w2.w;\n"
"            float4 c2 = mul(w2, heldVP);\n"
"            float2 s2 = float2(c2.x / c2.w * 0.5 + 0.5, -c2.y / c2.w * 0.5 + 0.5);\n"
"            // build 66: past the edge of the own picture (the head turned), the drawn eye if it has something there\n"
"            bool out2 = s2.x < 0 || s2.x > 1 || s2.y < 0 || s2.y > 1;\n"
"            // build 72: the held colour next to a depth step is a blend of both sides (antialiasing, DLSS). Carried with the\n"
"            // background it leaves a thin copy of the character's outline behind (lab zoom, fast spin). edge 4: held depth\n"
"            // around the fetch has something clearly nearer than this point; edge 8: clearly farther. Take the drawn eye.\n"
"            if ((edge & 12) && !out2 && best != 0) {\n"
"                int2 hs = int2(s2 * float2(ds) - heldJit * jitSign); float hn = 0, hf = 1e9;\n"
"                [unroll] for (int y3 = -1; y3 <= 1; y3++) [unroll] for (int x3 = -1; x3 <= 1; x3++) {\n"
"                    float hd = heldDepth[clamp(hs + int2(x3, y3), int2(0, 0), int2(ds) - 1)];\n"
"                    hn = max(hn, hd); hf = min(hf, hd > 0 ? hd : 0);\n"
"                }\n"
"                if (((edge & 4) && hn > d2 * nearer * nearer) || ((edge & 8) && hf * nearer * nearer < d2)) out2 = true;\n"
"            }\n"
"            if (!out2 || best == 0) {\n"
"            float4 oc = Fetch(heldColor, s2);\n"
"            // own = 5 (build 56): a shadow or light that moved by itself changes a still surface's colour without moving\n"
"            // its depth. Where the drawn eye sees the same surface (depth within 3 %) and its brightness differs a lot,\n"
"            // the drawn eye's colour is this tick's. Highlights differ less between the eyes than that.\n"
"            if (own >= 5 && best != 0 && !(best & 1)) {\n"
"                float dd2 = PickDepth(false, uv, m, n, best);\n"
"                if (dd2 > 0 && abs(dd2 - d2) <= d2 * 0.03) {\n"
"                    float4 w3 = mul(float4(n, dd2, 1), dstInv); w3 /= w3.w;\n"
"                    float4 c3 = mul(w3, srcVP);\n"
"                    float4 dc = srcColor.SampleLevel(lin, float2(c3.x / c3.w * 0.5 + 0.5, -c3.y / c3.w * 0.5 + 0.5), 0);\n"
"                    float lo = dot(oc.rgb, float3(0.299, 0.587, 0.114)), ld = dot(dc.rgb, float3(0.299, 0.587, 0.114));\n"
"                    if (abs(lo - ld) > lumThr * max(max(lo, ld), 0.05)) oc = dc;\n"
"                }\n"
"            }\n"
"            outColor[id] = viz > 0 ? float4(0, 0.8, 0, 1) : oc;\n"
"            return;\n"
"            }\n"
"        }\n"
"    }\n"
"    float dd = best ? asfloat(best) : 1e-7;\n"
"    if (own >= 4) { float pd = PickDepth(false, uv, m, n, best); dd = pd > 0 ? pd : 1e-7; }\n"
"    float4 w = mul(float4(n, dd, 1), dstInv); w /= w.w;\n"
"    float4 c = mul(w, srcVP);\n"
"    float2 s = float2(c.x / c.w * 0.5 + 0.5, -c.y / c.w * 0.5 + 0.5);\n"
"    // Build 64: outside the drawn eye's picture (the outer edge of each eye's view) its edge texels were smeared in\n"
"    // (Steve's snapshot: streaks down the left edge of the left eye). Take the eye's own last picture there instead.\n"
"    if (own && (s.x < 0 || s.x > 1 || s.y < 0 || s.y > 1)) {\n"
"        float4 w4 = mul(float4(n, dd, 1), dstInv); w4 /= w4.w;\n"
"        float4 c4 = mul(w4, heldVP);\n"
"        float2 s4 = float2(c4.x / c4.w * 0.5 + 0.5, -c4.y / c4.w * 0.5 + 0.5);\n"
"        outColor[id] = viz > 0 ? float4(0, 0, 1, 1) : Fetch(heldColor, s4);\n"
"        return;\n"
"    }\n"
"    outColor[id] = viz > 0 ? (own ? float4(1, 0, 0, 1) : float4(1, 1, 0, 1)) : Fetch(srcColor, s);\n"
"}\n"
// Build 75: Resolve2 (outline bit 16), after Rift Apart VR's resolve (same author, MIT: TryOwn / TryOther and its "seen" check).
// The first resolve never checked a fetch against the depth of the picture it fetches from. Where neither picture has the
// spot (background uncovered by a camera spin that the drawn eye cannot see either, a band as wide as the eyes' parallax
// beside the character), it took a far depth and fetched the held picture there, which is the character itself: a copy of
// the character's edge beside the character, in one eye, every other frame. Here every depth guess must agree with the
// depth of its source picture where it lands, no guess is taken from the 3x3 nearest (that grew outlines by a texel), and
// a spot with no valid guess is filled from the nearest valid background texel around it (stretched), never from a far guess.
R"HLSL(
// One depth guess d (or the sky) for the output pixel on ray n, looked up in the held picture (fromOwn) or the drawn eye's.
// Returns how far that picture's depth is from the guess where it lands (smaller is better), 1e9 when it shows something
// else there or the spot is outside it. s: where to fetch the colour.
float Try2(bool fromOwn, float2 n, float d, bool sky, out float2 s) {
    s = 0;
    float4 w = mul(float4(n, sky ? 1e-7 : d, 1), dstInv); w /= w.w;
    float4 c = fromOwn ? mul(w, heldVP) : mul(w, srcVP);
    if (c.w <= 0) return 1e9;
    float3 q = c.xyz / c.w;
    s = float2(q.x * 0.5 + 0.5, -q.y * 0.5 + 0.5);
    if (s.x < 0 || s.x > 1 || s.y < 0 || s.y > 1) return 1e9;
    float2 j = fromOwn ? heldJit : srcJit;
    int2 st = clamp(int2(s * float2(ds) - j * jitSign), int2(0, 0), int2(ds) - 1);
    float sd = 0;
    if (fromOwn) sd = heldDepth[st]; else sd = srcDepth[st];
    if (sky) return sd <= 0 ? 1.0 : 1e9;
    if (sd > q.z * nearer || sd * nearer * nearer < q.z) return 1e9;  // reversed Z: larger is nearer
    return abs(sd - q.z) / max(q.z, 1e-7);
}
// Build 92: look match (lab `lookmatch 1`). LookCell: per 16x16 cell of the output, 4 samples; where the held picture and
// the drawn eye both see the same surface (depth within 2 %), the sum of (held - drawn) colour and the count. Resolve2 adds
// the 3x3-cell tent average of that (about 32 px), clamped, to pixels it takes from the drawn eye only.
RWTexture2D<float4> lookW : register(u4);
Texture2D<float4> lookMap : register(t6);
[numthreads(8, 8, 1)] void LookCell(uint2 id : SV_DispatchThreadID) {
    uint2 cs = (os + 15) / 16;
    if (any(id >= cs)) return;
    float3 sum = 0; float w = 0;
    [unroll] for (int q = 0; q < 4; q++) {
        float2 px = float2(id * 16) + float2((q & 1) ? 12 : 4, (q >> 1) ? 12 : 4);
        if (px.x >= os.x || px.y >= os.y) continue;
        float2 uv = px / float2(os); float2 n = uv * 2 - 1; n.y = -n.y;
        int2 b = int2(floor(uv * float2(ds) - 0.5));
        float eo = 1e9, ed = 1e9; float2 so = 0, sdr = 0, s = 0; uint ko = 0, kd = 0;
        [unroll] for (int k = 0; k < 4; k++) {
            int2 t = clamp(b + int2(k & 1, k >> 1), int2(0, 0), int2(ds) - 1);
            uint a = own ? ownMap[t] : 0;
            if (a) { float e = Try2(true, n, asfloat(a & ~1u), false, s); if (e < eo) { eo = e; so = s; ko = a; } }
            uint c = map[t];
            if (c) { float e2 = Try2(false, n, asfloat(c & ~1u), false, s); if (e2 < ed) { ed = e2; sdr = s; kd = c; } }
        }
        float od = asfloat(ko & ~1u), cd = asfloat(kd & ~1u);
        if (eo < 1e8 && ed < 1e8 && abs(cd - od) <= od * 0.02 && !(ko & 1) && !(kd & 1)) {
            sum += heldColor.SampleLevel(lin, so, 0).rgb - srcColor.SampleLevel(lin, sdr, 0).rgb; w += 1;
        }
    }
    lookW[id] = float4(sum, w);
}
float4 LookFix(float4 c, uint2 id, float2 n, float z) {
    if (!(look & 2)) return c;
    int2 cs = int2((os + 15) / 16), cc = int2(id) / 16; float3 s = 0; float w = 0;
    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
        float k = (2 - abs(x)) * (2 - abs(y)); float4 v = lookMap[clamp(cc + int2(x, y), int2(0, 0), cs - 1)];
        s += v.rgb * k; w += v.a * k;
    }
    if (w < 1) return c;
    float dm = 1e9;  // distance in metres (game units are cm): along the ray from depth z to depth z / 2 (reversed Z, about 1 / distance)
    if (z > 0) { float4 a = mul(float4(n, z, 1), dstInv); a /= a.w; float4 b = mul(float4(n, z * 0.5, 1), dstInv); b /= b.w; dm = length(b.xyz - a.xyz) / 100; }
    float lim = lerp(0.12, 0.6, saturate((1.5 - dm) / 1.2));
    return float4(saturate(c.rgb + clamp(s / w, -lim, lim)), c.a);
}
[numthreads(16, 16, 1)] void Resolve2(uint2 id : SV_DispatchThreadID) {
    if (any(id >= os)) return;
    float2 uv = (float2(id) + 0.5) / float2(os);
    float2 n = uv * 2 - 1; n.y = -n.y;
    int2 m = int2(uv * float2(ds));
    int2 b = int2(floor(uv * float2(ds) - 0.5));
    float eo = 1e9, ed = 1e9; float2 so = 0, sdr = 0, s = 0; uint ko = 0, kd = 0;
    // the four map texels around this pixel, each checked in its own source picture; the best agreeing one of each map
    [unroll] for (int k = 0; k < 4; k++) {
        int2 t = clamp(b + int2(k & 1, k >> 1), int2(0, 0), int2(ds) - 1);
        uint a = own ? ownMap[t] : 0;
        if (a) { float e = Try2(true, n, asfloat(a & ~1u), false, s); if (e < eo) { eo = e; so = s; ko = a; } }
        uint c = map[t];
        if (c) { float e2 = Try2(false, n, asfloat(c & ~1u), false, s); if (e2 < ed) { ed = e2; sdr = s; kd = c; } }
    }
    bool ownOk = eo < 1e8, drawnOk = ed < 1e8;
    float od = asfloat(ko & ~1u), cd = asfloat(kd & ~1u);
    // The drawn eye where the held picture has nothing valid, where it sees something clearly nearer (moved in front since),
    // and for things that move by themselves (as the first resolve, own 3).
    bool takeDrawn = drawnOk && (!ownOk || cd > od * nearer || (own >= 3 && ((ko & 1) || ((kd & 1) && cd >= od * 0.97))));
    if (takeDrawn) { Tag(id, (own >= 3 && ((ko & 1) || ((kd & 1) && cd >= od * 0.97))) && !(!ownOk || cd > od * nearer) ? 2 : 3); outColor[id] = viz > 0 ? float4(1, 0, 0, 1) : LookFix(Fetch(srcColor, sdr), id, n, cd); return; }
    if (ownOk) {
        float4 hc = Fetch(heldColor, so);
        if (look & 1) {  // build 91b: where both pictures see the same surface (depth within 2 %), held minus drawn (luma, tint)
            uint tv = 1;
            if (drawnOk && abs(cd - od) <= od * 0.02) {
                float4 dc = Fetch(srcColor, sdr); float3 w3 = float3(0.299, 0.587, 0.114);
                float3 ch = hc.rgb / max(hc.r + hc.g + hc.b, 0.02), cq = dc.rgb / max(dc.r + dc.g + dc.b, 0.02);
                uint q0 = (uint)clamp(round((dot(hc.rgb, w3) - dot(dc.rgb, w3)) * 255) + 256, 0, 511);
                uint q1 = (uint)clamp(round((ch.r - cq.r) * 255) + 256, 0, 511), q2 = (uint)clamp(round((ch.b - cq.b) * 255) + 256, 0, 511);
                tv |= 16u | (q0 << 5) | (q1 << 14) | (q2 << 23);
            }
            tagOut[id] = tv;
        }
        outColor[id] = viz > 0 ? float4(0, 0.8, 0, 1) : hc; return;
    }
    // sky (no depth, so never in a map): valid only where the source picture shows sky there too
    if ((skySel & 4) && Try2(false, n, 0, true, s) < 1e8) { Tag(id, 5); outColor[id] = viz > 0 ? float4(0.5, 0, 0, 1) : LookFix(FetchSky(srcColor, s), id, n, 0); return; }
    if (own && Try2(true, n, 0, true, s) < 1e8) { Tag(id, 1); outColor[id] = viz > 0 ? float4(0, 0.4, 0, 1) : FetchSky(heldColor, s); return; }
    if (Try2(false, n, 0, true, s) < 1e8) { Tag(id, 5); outColor[id] = viz > 0 ? float4(0.5, 0, 0, 1) : LookFix(FetchSky(srcColor, s), id, n, 0); return; }
    // Seen by neither picture. Walk out in 8 directions to the first texel with a valid guess of its own (or valid sky).
    // Of those, leave out the nearest thing (the outline that uncovered this spot) and take the closest of the rest:
    // its colour is stretched over the gap.
    float hk[8] = {0, 0, 0, 0, 0, 0, 0, 0}; float hr[8] = {0, 0, 0, 0, 0, 0, 0, 0}; bool ho[8] = {false, false, false, false, false, false, false, false};
    float2 hs[8] = {float2(0, 0), float2(0, 0), float2(0, 0), float2(0, 0), float2(0, 0), float2(0, 0), float2(0, 0), float2(0, 0)};
    float kn = 0;
    [loop] for (int i = 0; i < 8; i++) {
        int2 dir = int2(i == 0 || i == 1 || i == 7 ? 1 : i == 3 || i == 4 || i == 5 ? -1 : 0, i == 1 || i == 2 || i == 3 ? 1 : i == 5 || i == 6 || i == 7 ? -1 : 0);
        hr[i] = 0; hk[i] = 0; hs[i] = 0; ho[i] = false;
        // ghost 74g8: reach from the eye geometry (gapR, CPU: the stereo band of a near thing), not a fixed 24 texels;
        // step 1 up to 8 texels, then 2 up to 32, then 4, so a wide band (large World scale) costs few more steps
        [loop] for (int r = 1; r <= (int)gapR; r += (r < 8 ? 1 : r < 32 ? 2 : 4)) {
            int2 t2 = m + dir * r;
            if (t2.x < 0 || t2.y < 0 || t2.x >= (int)ds.x || t2.y >= (int)ds.y) break;
            float2 nt = (float2(t2) + 0.5) / float2(ds) * 2 - 1; nt.y = -nt.y;
            uint a2 = own ? ownMap[t2] : 0; uint c2 = map[t2];
            bool hit = false;
            if (a2 && Try2(true, nt, asfloat(a2 & ~1u), false, s) < 1e8) { hit = true; ho[i] = true; hk[i] = asfloat(a2 & ~1u); }
            else if (c2 && Try2(false, nt, asfloat(c2 & ~1u), false, s) < 1e8) { hit = true; hk[i] = asfloat(c2 & ~1u); }
            else if (!a2 && !c2) {
                if (own && Try2(true, nt, 0, true, s) < 1e8) { hit = true; ho[i] = true; }
                else if (Try2(false, nt, 0, true, s) < 1e8) hit = true;
            }
            if (hit) { hs[i] = s; hr[i] = r * ((dir.x != 0 && dir.y != 0) ? 1.414 : 1.0); kn = max(kn, hk[i]); break; }
        }
    }
    int pick = -1; float pr = 1e9;
    [loop] for (int i2 = 0; i2 < 8; i2++) if (hr[i2] > 0 && hk[i2] * nearer < kn && hr[i2] < pr) { pr = hr[i2]; pick = i2; }
    if (pick < 0) { [loop] for (int i3 = 0; i3 < 8; i3++) if (hr[i3] > 0 && hr[i3] < pr) { pr = hr[i3]; pick = i3; } }
    if (pick >= 0) {
        float4 col = 0;
        if (ho[pick]) col = Fetch(heldColor, hs[pick]); else col = LookFix(Fetch(srcColor, hs[pick]), id, n, hk[pick]);
        Tag(id, 4); outColor[id] = viz > 0 ? float4(0, 0, 1, 1) : col;
        return;
    }
    // last resort (nothing valid within reach): the held picture turned to this view, as the first resolve did
    float4 w9 = mul(float4(n, 1e-7, 1), dstInv); w9 /= w9.w;
    float4 c9 = own ? mul(w9, heldVP) : mul(w9, srcVP);
    float2 s9 = saturate(float2(c9.x / c9.w * 0.5 + 0.5, -c9.y / c9.w * 0.5 + 0.5));
    float4 col9 = 0;
    if (own) col9 = Fetch(heldColor, s9); else col9 = Fetch(srcColor, s9);
    Tag(id, 4); outColor[id] = viz > 0 ? float4(1, 0, 1, 1) : col9;
}
)HLSL";
// Build 91: look probe (lab `lookprobe 1`, log only). Per 16x16 cell and per source of the rebuilt pixels (tag written by
// Resolve2: 1 held picture, 2 drawn eye for motion, 3 drawn eye because nearer or the held has nothing, 4 gap walk, 5 sky
// from the drawn eye), the mean colour of the rebuilt pixels against the mean colour of the same pixels in the eye's next
// drawn frame. Per source: sum over cells (with 16 or more of its pixels) of |luma difference| and |tint difference|, cell
// count, pixel count, and the drawn luma (scale). Fixed point x1024 into a raw buffer read back on the CPU (LOOKPROBE).
static const char kRbLookHlsl[] = R"HLSL(
cbuffer C : register(b0) { float4 s0[16]; uint2 ds; uint2 os; };
Texture2D<float4> drawn : register(t0);
Texture2D<float4> reb : register(t2);
Texture2D<uint> tagIn : register(t6);
RWByteAddressBuffer sums : register(u4);
groupshared uint g[39];
[numthreads(16, 16, 1)] void LookProbe(uint2 id : SV_DispatchThreadID, uint gi : SV_GroupIndex) {
    if (gi < 39) g[gi] = 0;
    GroupMemoryBarrierWithGroupSync();
    if (all(id < os)) {
        uint tf = tagIn[id], t = tf & 15u;
        if (tf & 16u) { InterlockedAdd(g[35], (tf >> 5) & 511u); InterlockedAdd(g[36], (tf >> 14) & 511u); InterlockedAdd(g[37], (tf >> 23) & 511u); InterlockedAdd(g[38], 1u); }
        if (t >= 1 && t <= 5) {
            uint b = (t - 1) * 7;
            float3 a = saturate(reb[id].rgb), c = saturate(drawn[id].rgb);
            InterlockedAdd(g[b + 0], (uint)(a.r * 255 + 0.5)); InterlockedAdd(g[b + 1], (uint)(a.g * 255 + 0.5)); InterlockedAdd(g[b + 2], (uint)(a.b * 255 + 0.5));
            InterlockedAdd(g[b + 3], (uint)(c.r * 255 + 0.5)); InterlockedAdd(g[b + 4], (uint)(c.g * 255 + 0.5)); InterlockedAdd(g[b + 5], (uint)(c.b * 255 + 0.5));
            InterlockedAdd(g[b + 6], 1u);
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if (gi < 5) {
        uint b = gi * 7, n = g[b + 6];
        if (n >= 16) {
            float3 a = float3(g[b], g[b + 1], g[b + 2]) / (255.0 * n), c = float3(g[b + 3], g[b + 4], g[b + 5]) / (255.0 * n);
            float3 w = float3(0.299, 0.587, 0.114);
            float la = dot(a, w), lc = dot(c, w);
            float3 ca = a / max(a.r + a.g + a.b, 0.02), cc = c / max(c.r + c.g + c.b, 0.02);
            float tint = abs(ca.r - cc.r) + abs(ca.b - cc.b);
            sums.InterlockedAdd(gi * 20 + 0, (uint)(abs(la - lc) * 1024 + 0.5));
            sums.InterlockedAdd(gi * 20 + 4, (uint)(min(tint, 2.0) * 1024 + 0.5));
            sums.InterlockedAdd(gi * 20 + 8, 1u);
            sums.InterlockedAdd(gi * 20 + 16, (uint)(lc * 1024 + 0.5));
        }
        if (n) sums.InterlockedAdd(gi * 20 + 12, n);
    }
    if (gi == 5) {  // build 91b: same surface, held minus drawn, per cell mean (the low-frequency look gap a look match would add)
        uint n = g[38];
        if (n >= 16) {
            float ml = (float(g[35]) / n - 256) / 255, mr = (float(g[36]) / n - 256) / 255, mb = (float(g[37]) / n - 256) / 255;
            sums.InterlockedAdd(100, (uint)(abs(ml) * 1024 + 0.5)); sums.InterlockedAdd(104, (uint)((abs(mr) + abs(mb)) * 1024 + 0.5));
            sums.InterlockedAdd(108, 1u); sums.InterlockedAdd(112, n); sums.InterlockedAdd(116, (uint)((ml + 1) * 1024 + 0.5));
        }
    }
}
)HLSL";
static ID3D12PipelineState* g_rbPsoLook = nullptr; static ID3D12DescriptorHeap* g_rbHeapL = nullptr;
static std::atomic<int> g_lookProbe{0};  // build 91: lab `lookprobe 0/1`
static ID3D12Resource *g_lkTagNow = nullptr, *g_lkOut[2] = {}, *g_lkTag[2] = {}, *g_lkSum = nullptr, *g_lkZero = nullptr, *g_lkRead = nullptr;
static uint32_t* g_lkReadMem = nullptr; static bool g_lkHave[2] = {}; static bool g_lkSlot[64] = {};
static double g_lkAcc[32] = {}; static uint32_t g_lkProbes = 0;
static void LookRead(int a) {
    if (a < 0 || a >= 64 || !g_lkSlot[a] || !g_lkReadMem) return;
    const uint32_t* u = g_lkReadMem + 64 * a;
    for (int i = 0; i < 30; i++) g_lkAcc[i] += u[i];
    g_lkProbes++; g_lkSlot[a] = false;
}

// Guide step 10 (build 57): in Rebuilt Stereo each eye's DLSS history is two ticks old. The camera part of the game's
// vectors follows the eye's own previous camera (two ticks), but things moving by themselves carry one tick of movement,
// so DLSS is told they moved half as far and trails them. Right before an eye's DLSS call, the vectors are split into
// the camera part (from depth and the eye's two cameras) and the rest, the rest is doubled, and the result is copied
// over the game's motion vector texture (DLSS is its last reader). Game vectors: 2 x (now - before) in uv.
static const char kRbMvHlsl[] =
"cbuffer C : register(b0) {\n"
"    row_major float4x4 curInv; row_major float4x4 p1; row_major float4x4 p2; row_major float4x4 p3;\n"
"    uint2 ds; uint2 os;\n"
"    row_major float4x4 p4; row_major float4x4 p5; uint own; float objScale; uint2 pad;\n"
"    row_major float4x4 prevVP;\n"
"    row_major float4x4 p6; float2 q0; float2 jit; float2 q1; float jitSign; float q2;\n"
"};\n"
"Texture2D<float> depth : register(t1);\n"
"Texture2D<float2> mv : register(t4);\n"
"RWTexture2D<float2> mvOut : register(u1);\n"
"RWTexture2D<float2> tileOut : register(u0);\n"
"Texture2D<float2> tiles : register(t5);\n"
"groupshared float gs1[256]; groupshared float gs2[256]; groupshared uint gv[32]; groupshared float gk;\n"
"float2 CamMv(uint2 id, out bool sky) {\n"
"    float d = depth[id]; sky = d <= 0; if (sky) d = 1e-6;\n"
"    float2 uv = (float2(id) + 0.5 + jit * jitSign) / float2(ds);  // build 67: now and before at the same (jittered) point\n"
"    float2 n = uv * 2 - 1; n.y = -n.y;\n"
"    float4 w = mul(float4(n, d, 1), curInv); w /= w.w;\n"
"    float4 c = mul(w, prevVP);\n"
"    float2 pc = float2(c.x / c.w * 0.5 + 0.5, -c.y / c.w * 0.5 + 0.5);\n"
"    return 2 * (uv - pc);\n"
"}\n"
"// Build 67 mode 4 (Matched). Each eye's DLSS history is that eye's own last draw (two ticks back), but the camera part\n"
"// of the game's vectors spans anywhere from about one to two ticks, changing from draw to draw (RigB, head and stick).\n"
"// Pass 1: per 16x16 tile, the least-squares span k (game = k x camera over two ticks) and its weight.\n"
"[numthreads(16, 16, 1)] void MvTile(uint2 id : SV_DispatchThreadID, uint gi : SV_GroupIndex, uint2 gid : SV_GroupID) {\n"
"    bool inside = all(id < ds); uint2 ic = min(id, ds - 1); bool sky;\n"
"    float2 cam = CamMv(ic, sky); float2 g = mv[ic];\n"
"    bool use = inside && !sky;\n"
"    gs1[gi] = use ? dot(g, cam) : 0; gs2[gi] = use ? dot(cam, cam) : 0;\n"
"    GroupMemoryBarrierWithGroupSync();\n"
"    for (uint st = 128; st > 0; st >>= 1) { if (gi < st) { gs1[gi] += gs1[gi + st]; gs2[gi] += gs2[gi + st]; } GroupMemoryBarrierWithGroupSync(); }\n"
"    if (gi == 0) tileOut[gid] = float2(gs2[0] > 0 ? gs1[0] / gs2[0] : 0, gs2[0]);\n"
"}\n"
"// Pass 2: every group samples 256 tiles across the picture and takes the most common span (moving things, such as the\n"
"// character the camera follows, vote apart from the world); then the object part = game - k x camera, doubled.\n"
"[numthreads(16, 16, 1)] void MvFix(uint2 id : SV_DispatchThreadID, uint gi : SV_GroupIndex) {\n"
"    if (gi < 32) gv[gi] = 0;\n"
"    GroupMemoryBarrierWithGroupSync();\n"
"    uint2 tn = (ds + 15) / 16;\n"
"    uint2 tp = min(uint2((gi % 16) * tn.x / 16 + tn.x / 32, (gi / 16) * tn.y / 16 + tn.y / 32), tn - 1);\n"
"    float2 t = tiles[tp];\n"
"    float kt = t.x; bool vote = t.y > 256 * 1e-7 && kt > 0.2 && kt < 1.75;\n"
"    uint bin = vote ? min((uint)((kt - 0.2) / 0.05), 31u) : 0;\n"
"    if (vote) InterlockedAdd(gv[bin], 1);\n"
"    gs1[gi] = 0; gs2[gi] = 0;\n"
"    GroupMemoryBarrierWithGroupSync();\n"
"    if (gi == 0) { uint b = 0, bn = 0; for (uint i = 0; i < 32; i++) if (gv[i] > bn) { bn = gv[i]; b = i; } gk = bn ? b : 99; }\n"
"    GroupMemoryBarrierWithGroupSync();\n"
"    if (vote && gk < 99 && abs((int)bin - (int)gk) <= 1) { gs1[gi] = kt * t.y; gs2[gi] = t.y; }\n"
"    GroupMemoryBarrierWithGroupSync();\n"
"    for (uint st = 128; st > 0; st >>= 1) { if (gi < st) { gs1[gi] += gs1[gi + st]; gs2[gi] += gs2[gi + st]; } GroupMemoryBarrierWithGroupSync(); }\n"
"    float k = gs2[0] > 0 ? gs1[0] / gs2[0] : 1;\n"
"    if (any(id >= ds)) return;\n"
"    bool sky; float2 cam = CamMv(id, sky); float2 g = mv[id];\n"
"    if (sky) { mvOut[id] = own == 4 || own == 2 ? cam : g; return; }  // sky: camera motion at a far depth\n"
"    mvOut[id] = own == 4 ? cam + (g - k * cam) * objScale : own == 2 ? cam : own == 3 ? g * objScale : cam + (g - cam) * objScale;\n"
"}\n";
static std::atomic<float> g_rbObjScale{2.0f};  // lab `rbobj` (1 = the game's vectors unchanged)
static std::atomic<int> g_rbMvFixOn{5};  // build 69: 5 = Matched for the rebuild only (4 blurred DLSS while moving, Steve build 68)       // lab `rbmvfix`; build 65: Game's (Steve: by far the steadiest); build 67: 4 (see the shader)
static int RbMvFixMode() { return g_rbMvFixOn.load(); }
static std::atomic<int> g_rbMvCopyFlag{1};
static int RbMvCopyOn() { return g_rbMvCopyFlag.load(); }
static ID3D12Resource* g_rbMvFixTex = nullptr;
static ID3D12Resource* g_rbMvTileTex = nullptr;  // build 67: per-tile span fit (R32G32_FLOAT)
static int g_rbMvAt = 0;
static std::atomic<uint64_t> c_rbMvFix{0};
// ghost 74g5: closed depth for the rebuild only (never for the game or DLSS). The game draws the hair plume into its depth as
// scattered dots with background depth between them, so in the splat the dots and the background between them travelled
// apart. A texel clearly farther than the nearest depth within radius closeR, with at least closeMin texels near that
// nearest depth on opposite sides of it (a hole between dots, not open background beside a solid edge), takes the nearest
// depth and the motion vector of the texel that supplied it. Lab `rbclose r min` / `rbcloseb r min` (paired B).
static const char kRbCloseHlsl[] =
"cbuffer C : register(b0) { float4 s0[16]; uint2 ds; uint2 os; float4 s1[19]; uint closeR; uint closeMin; float closeTol; float closeFar; };\n"
"Texture2D<float4> inC : register(t0);\n"
"Texture2D<float> inD : register(t1);\n"
"Texture2D<float2> inM : register(t4);\n"
"RWTexture2D<float> outD : register(u0);\n"
"RWTexture2D<float2> outM : register(u1);\n"
"[numthreads(16, 16, 1)] void Close(uint2 id : SV_DispatchThreadID) {\n"
"    if (any(id >= ds)) return;\n"
"    int R = (int)closeR; float d = inD[id]; float nb = d; int2 ni = int2(id);\n"
"    for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) { int2 t = clamp(int2(id) + int2(x, y), int2(0, 0), int2(ds) - 1); float v = inD[t]; if (v > nb) { nb = v; ni = t; } }\n"
"    float od = d; float2 om = inM[id];\n"
"    if (nb > 0 && nb > d * closeFar) {\n"
"        uint cnt = 0, side = 0;\n"
"        for (int y2 = -R; y2 <= R; y2++) for (int x2 = -R; x2 <= R; x2++) {\n"
"            int2 t = clamp(int2(id) + int2(x2, y2), int2(0, 0), int2(ds) - 1);\n"
"            if (inD[t] * closeTol < nb) continue;\n"
"            cnt++;\n"
"            if (x2 > 0 && y2 > 0) side |= 1u; else if (x2 < 0 && y2 < 0) side |= 2u; else if (x2 > 0 && y2 < 0) side |= 4u; else if (x2 < 0 && y2 > 0) side |= 8u;\n"
"            else if (y2 == 0 && x2 > 0) side |= 16u; else if (y2 == 0 && x2 < 0) side |= 32u; else if (x2 == 0 && y2 > 0) side |= 64u; else if (x2 == 0 && y2 < 0) side |= 128u;\n"
"        }\n"
"        bool opp = (side & 3u) == 3u || (side & 12u) == 12u || (side & 48u) == 48u || (side & 192u) == 192u;\n"
"        if (cnt >= (closeMin & 0xffffu) && opp) { od = nb; om = inM[ni]; }\n"
"    }\n"
"    if (closeMin >> 16) {  // build 90: edge texels follow their colour (after the hair fill)\n"
"        float best = od * closeTol; int2 nn = int2(-1, -1);\n"
"        for (int y3 = -2; y3 <= 2; y3++) for (int x3 = -2; x3 <= 2; x3++) { int2 t = clamp(int2(id) + int2(x3, y3), int2(0, 0), int2(ds) - 1); float v = inD[t]; if (v > best) { best = v; nn = t; } }\n"
"        if (nn.x >= 0) {\n"
"            int2 f = clamp(2 * int2(id) - nn, int2(0, 0), int2(ds) - 1);\n"
"            if (inD[f] <= od * closeTol) {\n"
"                float2 sc = float2(os) / float2(ds);\n"
"                float3 c0 = inC.Load(int3(min(uint2((float2(id) + 0.5) * sc), os - 1), 0)).rgb;\n"
"                float3 cn = inC.Load(int3(min(uint2((float2(nn) + 0.5) * sc), os - 1), 0)).rgb;\n"
"                float3 cf = inC.Load(int3(min(uint2((float2(f) + 0.5) * sc), os - 1), 0)).rgb;\n"
"                if (dot(c0 - cn, c0 - cn) < dot(c0 - cf, c0 - cf)) { od = inD[nn]; om = inM[nn]; }\n"
"            }\n"
"        }\n"
"    }\n"
"    outD[id] = od; outM[id] = om;\n"
"}\n";
static std::atomic<int> g_rbEdgeCol{0}; static int g_rbEdgeColB = -1;  // build 90: edge colour rule (lab rbedgecol, paired B rbedgecolb; menu Rebuilt outline)
static std::atomic<int> g_rbCloseR{0}, g_rbCloseMin{3}, g_rbCloseRB{-1}, g_rbCloseMinB{3}; static std::atomic<float> g_rbCloseTol{1.07f};
static ID3D12PipelineState* g_rbPsoClose = nullptr; static ID3D12DescriptorHeap* g_rbHeapC = nullptr;
static ID3D12Resource *g_rbCD[2] = {}, *g_rbCM[2] = {};
static std::atomic<uint64_t> c_rbClose{0};
struct RbConst { float srcInv[16], dstVP[16], dstInv[16], srcVP[16]; uint32_t ds[2], os[2]; float heldInv[16], heldVP[16]; uint32_t own; float nearer; uint32_t pad[2]; float srcPrev[16], heldPrev[16]; float moveThr; float lumThr; float srcJit[2]; float heldJit[2]; float jitSign; float viz; uint32_t closeR, closeMin; float closeTol, closeFar; uint32_t gapR; uint32_t skySel; uint32_t look, lookPad[3]; };
static std::atomic<float> g_rbLumThr{0.35f};  // relative brightness change that counts as a moved shadow (lab `rblum`)
static std::atomic<float> g_rbMoveThr{0.0015f};  // uv a draw: moving by itself above this (lab `rbmove`)
static std::atomic<float> g_rbNearer{1.07f};  // drawn eye where it sees something this much nearer (reversed Z ratio); lab `rbnear`
static ID3D12Device* g_rbDev = nullptr;
static std::atomic<int> g_rbSky{2}; static int g_rbSkyB = -1;  // ghost 74g9 lab `rbsky N` / `rbskyb N` (paired B, -1 = same); default 2 (nearest): sky detail as the drawn eye (Steve 072253)
// ghost 74g8: how far Resolve2 walks for a spot neither picture saw. The widest such band is the stereo parallax of a near
// thing against the far background: focal length (depth texels) x distance between the two eyes' cameras / near depth.
// Cameras from the matrices (row vectors, reversed Z: the camera centre is row 2 of the inverse); focal from |column 0| /
// |column 3|. Near depth g_rbGapNear in game units (cm), the same at every World scale, so the reach follows the World scale.
static std::atomic<float> g_rbGapNear{100.f};  // lab `rbgap near max`
static std::atomic<int> g_rbGapMax{192}, g_rbGapFixed{0}, c_rbGapLast{0};  // lab `rbgapfix N`: a fixed reach (24 = build 75), 0 = geometry
static bool RbInv(const float* m, float* o);
static bool RbCamPos(const float* vp, float* c) {
    float inv[16]; if (!RbInv(vp, inv) || fabsf(inv[11]) < 1e-12f) return false;
    c[0] = inv[8] / inv[11]; c[1] = inv[9] / inv[11]; c[2] = inv[10] / inv[11]; return true;
}
static uint32_t RbGapReach(const float* srcVP, const float* dstVP, uint32_t dsW) {
    if (int f = g_rbGapFixed.load()) return (uint32_t)f;
    float a[3], b[3]; int r = 24;
    if (RbCamPos(srcVP, a) && RbCamPos(dstVP, b)) {
        float base = sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
        float c0 = sqrtf(dstVP[0] * dstVP[0] + dstVP[4] * dstVP[4] + dstVP[8] * dstVP[8]), c3 = sqrtf(dstVP[3] * dstVP[3] + dstVP[7] * dstVP[7] + dstVP[11] * dstVP[11]);
        float fpx = c3 > 0 ? c0 / c3 * dsW * 0.5f : 0;
        r = (int)(fpx * base / std::max(g_rbGapNear.load(), 1.f) * 1.25f) + 4;
        r = std::max(8, std::min(r, g_rbGapMax.load()));
        static ULONGLONG told = 0; int last = c_rbGapLast.load();
        if (abs(r - last) * 10 > last || GetTickCount64() - told > 30000) {
            told = GetTickCount64(); c_rbGapLast = r;
            Log("RBGAP reach %d texels (eyes %.2f units apart, focal %.0f texels, near %.0f)", r, base, fpx, g_rbGapNear.load());
        }
    }
    return (uint32_t)r;
}

static ID3D12RootSignature* g_rbRoot = nullptr;
static ID3D12PipelineState *g_rbPsoMvTile = nullptr, *g_rbPsoMvFix = nullptr, *g_rbPsoClear = nullptr, *g_rbPsoSplat = nullptr, *g_rbPsoResolve = nullptr, *g_rbPsoSplatOwn = nullptr;
static ID3D12PipelineState* g_rbPsoResolve2 = nullptr;  // build 75: outline bit 16
static ID3DBlob* g_lkCellBlob = nullptr; static ID3D12PipelineState* g_rbPsoLookCell = nullptr; static ID3D12Resource* g_lkMap = nullptr;  // build 92 look match
static std::atomic<int> g_lookMatch{0}; static int g_lookMatchB = -1;  // build 92: lab `lookmatch 0/1`, paired B `lookmatchb -1/0/1`
static ID3D12DescriptorHeap* g_rbHeap = nullptr; static UINT g_rbInc = 0;
static ID3D12Resource *g_rbOwnMap = nullptr, *g_rbMap = nullptr, *g_rbOut = nullptr, *g_rbCb = nullptr; static uint8_t* g_rbCbMem = nullptr;
static const int kRbRing = 16;  // build 51: 4 was too few for paired scoring (a busy slot skipped a readback)
static ID3D12CommandAllocator* g_rbAlloc[kRbRing] = {}; static ID3D12GraphicsCommandList* g_rbList = nullptr;
static ID3D12Fence* g_rbFence = nullptr; static uint64_t g_rbFenceVal = 0, g_rbAllocDone[kRbRing] = {}; static int g_rbAt = 0;
static bool g_rbGpuFailed = false;
static std::atomic<uint64_t> c_rbRebuilds{0}, c_rbBusy{0}, c_rbOwn{0};
static bool RbInv(const float* m, float* o) {  // 4x4 inverse (general)
    float inv[16];
    inv[0] = m[5]*m[10]*m[15]-m[5]*m[11]*m[14]-m[9]*m[6]*m[15]+m[9]*m[7]*m[14]+m[13]*m[6]*m[11]-m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15]+m[4]*m[11]*m[14]+m[8]*m[6]*m[15]-m[8]*m[7]*m[14]-m[12]*m[6]*m[11]+m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15]-m[4]*m[11]*m[13]-m[8]*m[5]*m[15]+m[8]*m[7]*m[13]+m[12]*m[5]*m[11]-m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]+m[4]*m[10]*m[13]+m[8]*m[5]*m[14]-m[8]*m[6]*m[13]-m[12]*m[5]*m[10]+m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15]+m[1]*m[11]*m[14]+m[9]*m[2]*m[15]-m[9]*m[3]*m[14]-m[13]*m[2]*m[11]+m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15]-m[0]*m[11]*m[14]-m[8]*m[2]*m[15]+m[8]*m[3]*m[14]+m[12]*m[2]*m[11]-m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15]+m[0]*m[11]*m[13]+m[8]*m[1]*m[15]-m[8]*m[3]*m[13]-m[12]*m[1]*m[11]+m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14]-m[0]*m[10]*m[13]-m[8]*m[1]*m[14]+m[8]*m[2]*m[13]+m[12]*m[1]*m[10]-m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15]-m[1]*m[7]*m[14]-m[5]*m[2]*m[15]+m[5]*m[3]*m[14]+m[13]*m[2]*m[7]-m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15]+m[0]*m[7]*m[14]+m[4]*m[2]*m[15]-m[4]*m[3]*m[14]-m[12]*m[2]*m[7]+m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15]-m[0]*m[7]*m[13]-m[4]*m[1]*m[15]+m[4]*m[3]*m[13]+m[12]*m[1]*m[7]-m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]+m[0]*m[6]*m[13]+m[4]*m[1]*m[14]-m[4]*m[2]*m[13]-m[12]*m[1]*m[6]+m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11]+m[1]*m[7]*m[10]+m[5]*m[2]*m[11]-m[5]*m[3]*m[10]-m[9]*m[2]*m[7]+m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11]-m[0]*m[7]*m[10]-m[4]*m[2]*m[11]+m[4]*m[3]*m[10]+m[8]*m[2]*m[7]-m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]+m[0]*m[7]*m[9]+m[4]*m[1]*m[11]-m[4]*m[3]*m[9]-m[8]*m[1]*m[7]+m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10]-m[0]*m[6]*m[9]-m[4]*m[1]*m[10]+m[4]*m[2]*m[9]+m[8]*m[1]*m[6]-m[8]*m[2]*m[5];
    float det = m[0]*inv[0]+m[1]*inv[4]+m[2]*inv[8]+m[3]*inv[12];
    if (std::fabs(det) < 1e-30f) return false;
    for (int i = 0; i < 16; i++) o[i] = inv[i] / det;
    return true;
}
typedef HRESULT(WINAPI* D3DCompileFn)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
static bool RbInitGpu(ID3D12Device* dev) {
    if (g_rbRoot) return true;
    if (g_rbGpuFailed || !dev) return false;
    g_rbGpuFailed = true;  // until everything below worked
    HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll");
    auto compile = dc ? (D3DCompileFn)GetProcAddress(dc, "D3DCompile") : nullptr;
    if (!compile) { Log("REBUILD d3dcompiler_47.dll missing"); return false; }
    {   // build 92: look match cell pass (optional)
        ID3DBlob *lcb = nullptr, *lce = nullptr;
        if (FAILED(compile(kRbHlsl, sizeof kRbHlsl - 1, "rebuild", nullptr, nullptr, "LookCell", "cs_5_0", 0, 0, &lcb, &lce))) Log("REBUILD shader LookCell: %s", lce ? (const char*)lce->GetBufferPointer() : "?");
        else g_lkCellBlob = lcb;
    }
    ID3DBlob* cs[5] = {}; const char* names[5] = {"Clear", "Splat", "Resolve", "SplatOwn", "Resolve2"};
    for (int i = 0; i < 5; i++) {
        ID3DBlob* err = nullptr;
        if (FAILED(compile(kRbHlsl, sizeof kRbHlsl - 1, "rebuild", nullptr, nullptr, names[i], "cs_5_0", 0, 0, &cs[i], &err))) {
            Log("REBUILD shader %s: %s", names[i], err ? (const char*)err->GetBufferPointer() : "?"); return false; }
    }
    D3D12_DESCRIPTOR_RANGE r[5] = {};  // build 91: + u3 at 9, t6 at 10, u4 at 11 (look probe)
    r[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[2].NumDescriptors = 1; r[2].BaseShaderRegister = 3; r[2].OffsetInDescriptorsFromTableStart = 9;
    r[3].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[3].NumDescriptors = 1; r[3].BaseShaderRegister = 6; r[3].OffsetInDescriptorsFromTableStart = 10;
    r[4].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[4].NumDescriptors = 1; r[4].BaseShaderRegister = 4; r[4].OffsetInDescriptorsFromTableStart = 11;
    r[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[0].NumDescriptors = 6; r[0].OffsetInDescriptorsFromTableStart = 0;
    r[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[1].NumDescriptors = 3; r[1].OffsetInDescriptorsFromTableStart = 6;
    D3D12_ROOT_PARAMETER p[2] = {};
    p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable.NumDescriptorRanges = 5; p[1].DescriptorTable.pDescriptorRanges = r;
    p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_STATIC_SAMPLER_DESC s{}; s.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    s.MaxLOD = D3D12_FLOAT32_MAX; s.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rd{}; rd.NumParameters = 2; rd.pParameters = p; rd.NumStaticSamplers = 1; rd.pStaticSamplers = &s;
    ID3DBlob *sig = nullptr, *err = nullptr;
    auto ser = (HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**))GetProcAddress(GetModuleHandleW(L"d3d12.dll"), "D3D12SerializeRootSignature");
    if (!ser || FAILED(ser(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err))) { Log("REBUILD root signature failed"); return false; }
    if (FAILED(dev->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(), __uuidof(ID3D12RootSignature), (void**)&g_rbRoot))) return false;
    ID3D12PipelineState** pso[5] = {&g_rbPsoClear, &g_rbPsoSplat, &g_rbPsoResolve, &g_rbPsoSplatOwn, &g_rbPsoResolve2};
    for (int i = 0; i < 5; i++) {
        D3D12_COMPUTE_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = g_rbRoot; pd.CS.pShaderBytecode = cs[i]->GetBufferPointer(); pd.CS.BytecodeLength = cs[i]->GetBufferSize();
        if (FAILED(dev->CreateComputePipelineState(&pd, __uuidof(ID3D12PipelineState), (void**)pso[i]))) { Log("REBUILD pipeline %s failed", names[i]); g_rbRoot = nullptr; return false; }
    }
    {   // guide step 10 (build 57): the motion vector fix, its own source so its output can be a float2 texture
        ID3DBlob *mb = nullptr, *me = nullptr;
        if (FAILED(compile(kRbMvHlsl, sizeof kRbMvHlsl - 1, "mvfix", nullptr, nullptr, "MvFix", "cs_5_0", 0, 0, &mb, &me))) {
            Log("REBUILD shader MvFix: %s", me ? (const char*)me->GetBufferPointer() : "?"); return false; }
        D3D12_COMPUTE_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = g_rbRoot; pd.CS.pShaderBytecode = mb->GetBufferPointer(); pd.CS.BytecodeLength = mb->GetBufferSize();
        if (FAILED(dev->CreateComputePipelineState(&pd, __uuidof(ID3D12PipelineState), (void**)&g_rbPsoMvFix))) { Log("REBUILD pipeline MvFix failed"); g_rbRoot = nullptr; return false; }
        ID3DBlob *tb = nullptr, *te = nullptr;
        if (FAILED(compile(kRbMvHlsl, sizeof kRbMvHlsl - 1, "mvtile", nullptr, nullptr, "MvTile", "cs_5_0", 0, 0, &tb, &te))) {
            Log("REBUILD shader MvTile: %s", te ? (const char*)te->GetBufferPointer() : "?"); return false; }
        D3D12_COMPUTE_PIPELINE_STATE_DESC td{}; td.pRootSignature = g_rbRoot; td.CS.pShaderBytecode = tb->GetBufferPointer(); td.CS.BytecodeLength = tb->GetBufferSize();
        if (FAILED(dev->CreateComputePipelineState(&td, __uuidof(ID3D12PipelineState), (void**)&g_rbPsoMvTile))) { Log("REBUILD pipeline MvTile failed"); g_rbRoot = nullptr; return false; }
    }
    D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = 12 * (kRbRing + 64); hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void**)&g_rbHeap))) { g_rbRoot = nullptr; return false; }
    g_rbInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_HEAP_PROPERTIES up{}; up.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = 768 * (kRbRing + 64); bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1;
    bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(dev->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, __uuidof(ID3D12Resource), (void**)&g_rbCb))) { g_rbRoot = nullptr; return false; }
    D3D12_RANGE none{0, 0}; g_rbCb->Map(0, &none, (void**)&g_rbCbMem);
    for (auto& a : g_rbAlloc) if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&a))) { g_rbRoot = nullptr; return false; }
    if (FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_rbAlloc[0], nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&g_rbList))) { g_rbRoot = nullptr; return false; }
    g_rbList->Close();
    {   // ghost 74g5: the close pass (optional: the rebuild runs without it if this fails)
        ID3DBlob *cb = nullptr, *ce = nullptr;
        if (FAILED(compile(kRbCloseHlsl, sizeof kRbCloseHlsl - 1, "close", nullptr, nullptr, "Close", "cs_5_0", 0, 0, &cb, &ce))) Log("REBUILD shader Close: %s", ce ? (const char*)ce->GetBufferPointer() : "?");
        else {
            D3D12_COMPUTE_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = g_rbRoot; pd.CS.pShaderBytecode = cb->GetBufferPointer(); pd.CS.BytecodeLength = cb->GetBufferSize();
            D3D12_DESCRIPTOR_HEAP_DESC hc{}; hc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hc.NumDescriptors = 12 * 2 * kRbRing; hc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            if (FAILED(dev->CreateComputePipelineState(&pd, __uuidof(ID3D12PipelineState), (void**)&g_rbPsoClose)) || FAILED(dev->CreateDescriptorHeap(&hc, __uuidof(ID3D12DescriptorHeap), (void**)&g_rbHeapC))) { g_rbPsoClose = nullptr; Log("REBUILD close pass unavailable"); }
        }
    }
    {   // build 91: look probe pass (optional)
        ID3DBlob *lb = nullptr, *le = nullptr;
        if (FAILED(compile(kRbLookHlsl, sizeof kRbLookHlsl - 1, "look", nullptr, nullptr, "LookProbe", "cs_5_0", 0, 0, &lb, &le))) Log("REBUILD shader LookProbe: %s", le ? (const char*)le->GetBufferPointer() : "?");
        else {
            D3D12_COMPUTE_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = g_rbRoot; pd.CS.pShaderBytecode = lb->GetBufferPointer(); pd.CS.BytecodeLength = lb->GetBufferSize();
            D3D12_DESCRIPTOR_HEAP_DESC hl{}; hl.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hl.NumDescriptors = 12 * kRbRing; hl.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            if (FAILED(dev->CreateComputePipelineState(&pd, __uuidof(ID3D12PipelineState), (void**)&g_rbPsoLook)) || FAILED(dev->CreateDescriptorHeap(&hl, __uuidof(ID3D12DescriptorHeap), (void**)&g_rbHeapL))) { g_rbPsoLook = nullptr; Log("REBUILD look probe unavailable"); }
        }
    }
    if (g_lkCellBlob) { D3D12_COMPUTE_PIPELINE_STATE_DESC pd{}; pd.pRootSignature = g_rbRoot; pd.CS.pShaderBytecode = g_lkCellBlob->GetBufferPointer(); pd.CS.BytecodeLength = g_lkCellBlob->GetBufferSize();
        if (FAILED(dev->CreateComputePipelineState(&pd, __uuidof(ID3D12PipelineState), (void**)&g_rbPsoLookCell))) { g_rbPsoLookCell = nullptr; Log("REBUILD look match unavailable"); } }
    if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void**)&g_rbFence))) { g_rbRoot = nullptr; return false; }
    g_rbDev = dev; g_rbDev->AddRef(); g_rbGpuFailed = false;
    Log("REBUILD compute ready (5 passes)");
    return true;
}
// Takes a free slot of the command ring, or -1.
// ghost 74g6: GPU time of each rebuild command list (timestamps at its start and end), summed per kind: 0 without the
// close pass, 1 with it, 2 paired second picture. Read back when the slot comes round again. Log RBTIME.
static ID3D12QueryHeap* g_rbQh = nullptr; static ID3D12Resource* g_rbQRead = nullptr; static uint64_t* g_rbQMem = nullptr;
static int g_rbQKind[kRbRing]; static double g_rbQSum[3] = {}; static uint32_t g_rbQN[3] = {}; static double g_rbQFreq = 0;
static void RbTimeRead(int a) {
    if (!g_rbQMem || g_rbQKind[a] < 0 || g_rbQFreq <= 0) return;
    uint64_t t0 = g_rbQMem[2 * a], t1 = g_rbQMem[2 * a + 1];
    if (t1 > t0) { g_rbQSum[g_rbQKind[a]] += (t1 - t0) * 1000.0 / g_rbQFreq; g_rbQN[g_rbQKind[a]]++; }
    g_rbQKind[a] = -1;
}
static std::atomic<int> g_rbTimeOn{0};  // build 78: lab `rbtime 1` only. Timestamp queries are not needed in play.
static void RbTimeBegin(ID3D12GraphicsCommandList* l, int a) {
    if (!g_rbTimeOn) return;
    if (!g_rbQh) {
        D3D12_QUERY_HEAP_DESC qd{}; qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP; qd.Count = 2 * kRbRing;
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = 16 * kRbRing; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        for (int& k : g_rbQKind) k = -1;
        if (FAILED(g_rbDev->CreateQueryHeap(&qd, __uuidof(ID3D12QueryHeap), (void**)&g_rbQh)) ||
            FAILED(g_rbDev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&g_rbQRead))) { g_rbQh = nullptr; return; }
        g_rbQRead->Map(0, nullptr, (void**)&g_rbQMem);
    }
    l->EndQuery(g_rbQh, D3D12_QUERY_TYPE_TIMESTAMP, 2 * a);
}
static void RbTimeEnd(ID3D12CommandQueue* q, ID3D12GraphicsCommandList* l, int a, int kind) {
    if (!g_rbQh || !g_rbTimeOn) return;
    l->EndQuery(g_rbQh, D3D12_QUERY_TYPE_TIMESTAMP, 2 * a + 1);
    l->ResolveQueryData(g_rbQh, D3D12_QUERY_TYPE_TIMESTAMP, 2 * a, 2, g_rbQRead, 16 * a);
    if (g_rbQFreq <= 0) { UINT64 f = 0; if (SUCCEEDED(q->GetTimestampFrequency(&f))) g_rbQFreq = (double)f; }
    g_rbQKind[a] = kind;
}
static int RbSlot() {
    int a = g_rbAt;
    if (g_rbFence->GetCompletedValue() < g_rbAllocDone[a]) { c_rbBusy++; return -1; }
    RbTimeRead(a); LookRead(a);
    g_rbAt = (a + 1) % kRbRing;
    g_rbAlloc[a]->Reset(); g_rbList->Reset(g_rbAlloc[a], nullptr);
    return a;
}
static void RbSubmit(ID3D12CommandQueue* q, int a) {
    g_rbList->Close(); ID3D12CommandList* ls[] = {g_rbList}; q->ExecuteCommandLists(1, ls);
    q->Signal(g_rbFence, ++g_rbFenceVal); g_rbAllocDone[a] = g_rbFenceVal;
}
// Rebuild eye `dst` from eye `src`'s saved picture and depth, on the game's queue, after that eye's frame was submitted.
static ID3D12Resource* g_rbOut2 = nullptr;  // lab: a second resolve of the same frame (paired scoring)
static bool RbRunAs(ID3D12CommandQueue* q, int src, int dst, int mode, bool second);
static bool RbRun(ID3D12CommandQueue* q, int src, int dst) { return RbRunAs(q, src, dst, g_rbMode.load(), false); }
static bool RbRunAs(ID3D12CommandQueue* q, int src, int dst, int mode, bool second) {
    if (!g_rbHaveVP || !g_rbValid[src] || !g_saveTex[src] || !g_rbDepth[src]) return false;
    ID3D12Device* dev = nullptr;
    if (FAILED(g_saveTex[src]->GetDevice(__uuidof(ID3D12Device), (void**)&dev))) return false;
    bool ok = RbInitGpu(dev);
    D3D12_RESOURCE_DESC cd = g_saveTex[src]->GetDesc();
    if (ok && (!g_rbOut || g_rbOut->GetDesc().Width != cd.Width || g_rbOut->GetDesc().Height != cd.Height || !g_rbMap || g_rbMap->GetDesc().Width != g_rbW)) {
        g_rbOut = RbTexture(dev, (UINT)cd.Width, cd.Height, cd.Format, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        g_rbOut2 = RbTexture(dev, (UINT)cd.Width, cd.Height, cd.Format, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        g_rbMap = RbTexture(dev, g_rbW, g_rbH, DXGI_FORMAT_R32_UINT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        g_rbOwnMap = RbTexture(dev, g_rbW, g_rbH, DXGI_FORMAT_R32_UINT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        Log("REBUILD output %llux%u format %u, map %ux%u", (unsigned long long)cd.Width, cd.Height, (unsigned)cd.Format, g_rbW, g_rbH);
    }
    dev->Release();
    ID3D12Resource* out = second ? g_rbOut2 : g_rbOut;
    if (!ok || !out || !g_rbMap || !g_rbOwnMap) return false;
    RbConst k{};
    // build 74g (H2): the matrices of the draw whose picture is rebuilt from, when the caller gave its number
    const float (*mVP)[16] = g_rbVP, (*mHeld)[16] = g_rbHeldVP, (*mPrev)[16] = g_rbPrevVP; const bool* mOk = g_rbHeldOk;
    if (g_rbRunNo) {
        const RbDrawMats& r = g_rbDrawRing[g_rbRunNo & 15];
        if (r.no == g_rbRunNo) {
            if (!second) { c_rbRingUse++; if (memcmp(r.vp, g_rbVP, sizeof r.vp) || memcmp(r.held, g_rbHeldVP, sizeof r.held) || memcmp(r.prev, g_rbPrevVP, sizeof r.prev)) c_rbRingDiff++; }
            if (g_rbRingOn) { mVP = r.vp; mHeld = r.held; mPrev = r.prev; mOk = r.heldOk; }
        } else if (!second) c_rbRingMiss++;
    }
    if (!RbInv(mVP[src], k.srcInv) || !RbInv(mVP[dst], k.dstInv)) return false;
    int a = RbSlot();
    if (a < 0) return false;
    memcpy(k.dstVP, mVP[dst], 64); memcpy(k.srcVP, mVP[src], 64);
    k.ds[0] = g_rbW; k.ds[1] = g_rbH; k.os[0] = (uint32_t)cd.Width; k.os[1] = cd.Height;
    // own held image of the target eye: its saved picture and depth, with the camera they were drawn with
    bool own = mode >= 3 && mOk[dst] && g_rbValid[dst] && g_saveTex[dst] && g_rbDepth[dst] && RbInv(mHeld[dst], k.heldInv);
    if (own) memcpy(k.heldVP, mHeld[dst], 64);
    k.own = own ? (mode == 7 ? 5 : mode >= 6 ? 4 : mode >= 5 ? 3 : mode >= 4 ? 2 : 1) : 0;
    memcpy(k.srcPrev, mPrev[src], 64); memcpy(k.heldPrev, mPrev[dst], 64); k.moveThr = second && g_rbMoveB > 0 ? g_rbMoveB : g_rbMoveThr.load(); k.lumThr = second && g_rbLumB > 0 ? g_rbLumB : g_rbLumThr.load();
    // build 61: the depth pictures were drawn with DLSS's sub-pixel jitter; without it every rebuilt texel was off by up to
    // half a scene pixel, a different way each tick (Steve: the whole screen jitters in Rebuilt Stereo)
    memcpy(k.srcJit, g_rbJitDepth[src], 8); memcpy(k.heldJit, g_rbJitDepth[dst], 8);
    k.jitSign = mode == 8 ? 1.f : mode == 9 ? -1.f : g_rbJitSign.load();
    if (second && g_rbJitBOn) {  // ghost H4: lab `rbjitb sx sy` gives the paired B its own jitter sign per axis (0 = no jitter correction)
        k.srcJit[0] *= g_rbJitBx; k.srcJit[1] *= g_rbJitBy; k.heldJit[0] *= g_rbJitBx; k.heldJit[1] *= g_rbJitBy; k.jitSign = 1.f;
    }
    k.closeR = (uint32_t)(second && g_rbCloseRB >= 0 ? g_rbCloseRB.load() : g_rbCloseR.load()); k.closeMin = (uint32_t)(second && g_rbCloseRB >= 0 ? g_rbCloseMinB.load() : g_rbCloseMin.load());
    k.closeTol = g_rbCloseTol; k.closeFar = second && g_rbNearB > 0 ? g_rbNearB : g_rbNearer.load();
    k.gapR = RbGapReach(mVP[src], mVP[dst], g_rbW); k.skySel = (uint32_t)(second && g_rbSkyB >= 0 ? g_rbSkyB : g_rbSky.load());
    const bool edgeCol = (second && g_rbEdgeColB >= 0 ? g_rbEdgeColB : g_rbEdgeCol.load()) != 0;
    if (edgeCol) k.closeMin |= 1u << 16;
    bool closeOn = (k.closeR > 0 || edgeCol) && g_rbPsoClose && g_rbHeapC;
    if (closeOn && (!g_rbCD[0] || g_rbCD[0]->GetDesc().Width != g_rbW || g_rbCD[0]->GetDesc().Height != g_rbH)) {
        for (int e = 0; e < 2; e++) {
            // build 78: the old ones are NOT released. A rebuild list that reads them may still be in flight on the GPU when the
            // eye size changes (Rebuilt Stereo at launch resizes about when the VR picture starts): releasing them there can
            // remove the device. Left to the process, as the depth copies and maps are (rebuild.inc).
            g_rbCD[e] = RbTexture(g_rbDev, g_rbW, g_rbH, DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            g_rbCM[e] = RbTexture(g_rbDev, g_rbW, g_rbH, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        }
        Log("REBUILD close textures %ux%u", g_rbW, g_rbH);
    }
    if (closeOn && (!g_rbCD[0] || !g_rbCD[1] || !g_rbCM[0] || !g_rbCM[1])) closeOn = false;
    k.nearer = second && g_rbNearB > 0 ? g_rbNearB : g_rbNearer.load(); k.viz = (second && g_rbVizB) || g_rbVizAll ? 1.f : 0.f; k.pad[0] = (uint32_t)(second && g_rbFiltB >= 0 ? g_rbFiltB : g_rbFilter.load()); k.pad[1] = (uint32_t)(second && g_rbEdgeB >= 0 ? g_rbEdgeB : g_rbEdge.load());
    // build 91: look probe resources (lab `lookprobe 1`): only in real Rebuilt Stereo with Resolve2
    const bool lookOn = g_lookProbe && !second && own && g_altEye && g_rbPsoLook && g_rbHeapL && g_rbPsoResolve2 && (k.pad[1] & 16);
    if (lookOn && (!g_lkTagNow || g_lkTagNow->GetDesc().Width != cd.Width || g_lkTagNow->GetDesc().Height != cd.Height)) {
        g_lkTagNow = RbTexture(g_rbDev, (UINT)cd.Width, cd.Height, DXGI_FORMAT_R32_UINT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        for (int e = 0; e < 2; e++) {
            g_lkOut[e] = RbTexture(g_rbDev, (UINT)cd.Width, cd.Height, cd.Format, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            g_lkTag[e] = RbTexture(g_rbDev, (UINT)cd.Width, cd.Height, DXGI_FORMAT_R32_UINT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            g_lkHave[e] = false;
        }
        if (!g_lkSum) {
            D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; bd.Width = 256; bd.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            if (FAILED(g_rbDev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&g_lkSum))) g_lkSum = nullptr;
            hp.Type = D3D12_HEAP_TYPE_UPLOAD; bd.Flags = D3D12_RESOURCE_FLAG_NONE;
            if (FAILED(g_rbDev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, __uuidof(ID3D12Resource), (void**)&g_lkZero))) g_lkZero = nullptr;
            else { void* z = nullptr; D3D12_RANGE none{0, 0}; if (SUCCEEDED(g_lkZero->Map(0, &none, &z))) { memset(z, 0, 256); g_lkZero->Unmap(0, nullptr); } }
            hp.Type = D3D12_HEAP_TYPE_READBACK; bd.Width = 256 * 64;
            if (FAILED(g_rbDev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&g_lkRead))) g_lkRead = nullptr;
            else g_lkRead->Map(0, nullptr, (void**)&g_lkReadMem);
        }
        Log("REBUILD look probe textures %llux%u", (unsigned long long)cd.Width, cd.Height);
    }
    k.look = lookOn && g_lkTagNow && g_lkOut[0] && g_lkOut[1] && g_lkTag[0] && g_lkTag[1] && g_lkSum && g_lkZero && g_lkReadMem ? 1u : 0u;
    if (!k.look && !second) g_lkHave[0] = g_lkHave[1] = false;
    {   // build 92: look match map (1/16 size), when on for this picture
        const bool lm = (second && g_lookMatchB >= 0 ? g_lookMatchB : g_lookMatch.load()) != 0 && own && g_rbPsoLookCell && (k.pad[1] & 16);
        const UINT cw = ((UINT)cd.Width + 15) / 16, ch = (cd.Height + 15) / 16;
        if (lm && (!g_lkMap || g_lkMap->GetDesc().Width != cw || g_lkMap->GetDesc().Height != ch)) {
            g_lkMap = RbTexture(g_rbDev, cw, ch, DXGI_FORMAT_R16G16B16A16_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            Log("REBUILD look match map %ux%u", cw, ch);
        }
        if (lm && g_lkMap) k.look |= 2u;
    }
    static_assert(sizeof(RbConst) <= 768, "constants"); memcpy(g_rbCbMem + 768 * a, &k, sizeof k);
    D3D12_CPU_DESCRIPTOR_HANDLE h = g_rbHeap->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)g_rbInc * 12 * a;
    D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
    sv.Format = cd.Format; g_rbDev->CreateShaderResourceView(g_saveTex[src], &sv, h); h.ptr += g_rbInc;
    int hEye = own ? dst : src;
    auto depthSrv = [&](int e) { if (closeOn) { sv.Format = DXGI_FORMAT_R32_FLOAT; g_rbDev->CreateShaderResourceView(g_rbCD[e], &sv, h); } else { sv.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; g_rbDev->CreateShaderResourceView(g_rbDepth[e], &sv, h); } h.ptr += g_rbInc; };
    auto mvSrv = [&](int e) { sv.Format = DXGI_FORMAT_R16G16_FLOAT; g_rbDev->CreateShaderResourceView(closeOn ? g_rbCM[e] : g_rbMv[e], &sv, h); h.ptr += g_rbInc; };
    depthSrv(src);
    sv.Format = cd.Format; g_rbDev->CreateShaderResourceView(own ? g_saveTex[dst] : g_saveTex[src], &sv, h); h.ptr += g_rbInc;
    depthSrv(hEye); mvSrv(src); mvSrv(hEye);
    D3D12_UNORDERED_ACCESS_VIEW_DESC uv{}; uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    uv.Format = DXGI_FORMAT_R32_UINT; g_rbDev->CreateUnorderedAccessView(g_rbMap, nullptr, &uv, h); h.ptr += g_rbInc;
    uv.Format = cd.Format; g_rbDev->CreateUnorderedAccessView(out, nullptr, &uv, h); h.ptr += g_rbInc;
    uv.Format = DXGI_FORMAT_R32_UINT; g_rbDev->CreateUnorderedAccessView(g_rbOwnMap, nullptr, &uv, h);
    if (k.look & 1) { D3D12_CPU_DESCRIPTOR_HANDLE h9 = h; h9.ptr += g_rbInc; g_rbDev->CreateUnorderedAccessView(g_lkTagNow, nullptr, &uv, h9); }  // build 91: u3 tag
    if (k.look & 2) {  // build 92: look map as t6 (slot 10) and u4 (slot 11)
        D3D12_CPU_DESCRIPTOR_HANDLE h10 = h, h11 = h; h10.ptr += g_rbInc * 2; h11.ptr += g_rbInc * 3;
        sv.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; g_rbDev->CreateShaderResourceView(g_lkMap, &sv, h10);
        uv.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; g_rbDev->CreateUnorderedAccessView(g_lkMap, nullptr, &uv, h11);
    }
    auto* l = g_rbList;
    RbTimeBegin(l, a);
    RbBarrier(l, g_saveTex[src], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    if (own) RbBarrier(l, g_saveTex[dst], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    RbBarrier(l, out, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    l->SetComputeRootSignature(g_rbRoot);
    l->SetComputeRootConstantBufferView(0, g_rbCb->GetGPUVirtualAddress() + 768 * a);
    if (closeOn) {  // ghost 74g5: closed depth and vectors of the drawn eye and of the held eye, for this rebuild only
        l->SetDescriptorHeaps(1, &g_rbHeapC); l->SetPipelineState(g_rbPsoClose);
        int eyes[2] = {src, hEye}; int ne = hEye == src ? 1 : 2;
        for (int i = 0; i < ne; i++) {
            int e = eyes[i];
            D3D12_CPU_DESCRIPTOR_HANDLE c = g_rbHeapC->GetCPUDescriptorHandleForHeapStart(); c.ptr += (SIZE_T)g_rbInc * (24 * a + 12 * i);
            D3D12_CPU_DESCRIPTOR_HANDLE c1 = c, c4 = c, u0 = c, u1 = c; c1.ptr += g_rbInc * 1; c4.ptr += g_rbInc * 4; u0.ptr += g_rbInc * 6; u1.ptr += g_rbInc * 7;
            sv.Format = cd.Format; g_rbDev->CreateShaderResourceView(g_saveTex[e], &sv, c);  // build 90: colour for the edge rule
            sv.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; g_rbDev->CreateShaderResourceView(g_rbDepth[e], &sv, c1);
            sv.Format = DXGI_FORMAT_R16G16_FLOAT; g_rbDev->CreateShaderResourceView(g_rbMv[e], &sv, c4);
            D3D12_UNORDERED_ACCESS_VIEW_DESC cu{}; cu.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
            cu.Format = DXGI_FORMAT_R32_FLOAT; g_rbDev->CreateUnorderedAccessView(g_rbCD[e], nullptr, &cu, u0);
            cu.Format = DXGI_FORMAT_R16G16_FLOAT; g_rbDev->CreateUnorderedAccessView(g_rbCM[e], nullptr, &cu, u1);
            RbBarrier(l, g_rbCD[e], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            RbBarrier(l, g_rbCM[e], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            D3D12_GPU_DESCRIPTOR_HANDLE cg = g_rbHeapC->GetGPUDescriptorHandleForHeapStart(); cg.ptr += (UINT64)g_rbInc * (24 * a + 12 * i);
            l->SetComputeRootDescriptorTable(1, cg);
            l->Dispatch((g_rbW + 15) / 16, (g_rbH + 15) / 16, 1);
            RbBarrier(l, g_rbCD[e], D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            RbBarrier(l, g_rbCM[e], D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        }
        c_rbClose++;
    }
    if ((k.look & 1) && g_lkHave[src]) {  // build 91: the drawn eye's new picture against its own rebuilt frame of the last tick
        D3D12_CPU_DESCRIPTOR_HANDLE c = g_rbHeapL->GetCPUDescriptorHandleForHeapStart(); c.ptr += (SIZE_T)g_rbInc * 12 * a;
        D3D12_CPU_DESCRIPTOR_HANDLE c2 = c, c10 = c, c11 = c; c2.ptr += g_rbInc * 2; c10.ptr += g_rbInc * 10; c11.ptr += g_rbInc * 11;
        sv.Format = cd.Format; g_rbDev->CreateShaderResourceView(g_saveTex[src], &sv, c); g_rbDev->CreateShaderResourceView(g_lkOut[src], &sv, c2);
        sv.Format = DXGI_FORMAT_R32_UINT; g_rbDev->CreateShaderResourceView(g_lkTag[src], &sv, c10);
        D3D12_UNORDERED_ACCESS_VIEW_DESC bu{}; bu.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; bu.Format = DXGI_FORMAT_R32_TYPELESS; bu.Buffer.NumElements = 64; bu.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
        g_rbDev->CreateUnorderedAccessView(g_lkSum, nullptr, &bu, c11);
        l->CopyBufferRegion(g_lkSum, 0, g_lkZero, 0, 256);
        RbBarrier(l, g_lkSum, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        l->SetDescriptorHeaps(1, &g_rbHeapL); l->SetPipelineState(g_rbPsoLook);
        D3D12_GPU_DESCRIPTOR_HANDLE lg = g_rbHeapL->GetGPUDescriptorHandleForHeapStart(); lg.ptr += (UINT64)g_rbInc * 12 * a;
        l->SetComputeRootDescriptorTable(1, lg);
        l->Dispatch(((UINT)cd.Width + 15) / 16, (cd.Height + 15) / 16, 1);
        RbBarrier(l, g_lkSum, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        l->CopyBufferRegion(g_lkRead, 256 * (UINT64)a, g_lkSum, 0, 256);
        RbBarrier(l, g_lkSum, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        g_lkSlot[a] = true; g_lkHave[src] = false;
    }
    l->SetDescriptorHeaps(1, &g_rbHeap);
    D3D12_GPU_DESCRIPTOR_HANDLE gh = g_rbHeap->GetGPUDescriptorHandleForHeapStart(); gh.ptr += (UINT64)g_rbInc * 12 * a;
    l->SetComputeRootDescriptorTable(1, gh);
    D3D12_RESOURCE_BARRIER ub{}; ub.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; ub.UAV.pResource = g_rbMap;
    D3D12_RESOURCE_BARRIER ub2[2] = {ub, ub}; ub2[1].UAV.pResource = g_rbOwnMap;
    l->SetPipelineState(g_rbPsoClear); l->Dispatch((g_rbW + 15) / 16, (g_rbH + 15) / 16, 1); l->ResourceBarrier(2, ub2);
    l->SetPipelineState(g_rbPsoSplat); l->Dispatch((g_rbW + 15) / 16, (g_rbH + 15) / 16, 1);
    if (own) { l->SetPipelineState(g_rbPsoSplatOwn); l->Dispatch((g_rbW + 15) / 16, (g_rbH + 15) / 16, 1); }
    l->ResourceBarrier(2, ub2);
    if (k.look & 2) {  // build 92: look match cells
        RbBarrier(l, g_lkMap, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        l->SetPipelineState(g_rbPsoLookCell); l->Dispatch((((UINT)cd.Width + 15) / 16 + 7) / 8, ((cd.Height + 15) / 16 + 7) / 8, 1);
        RbBarrier(l, g_lkMap, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    }
    l->SetPipelineState((k.pad[1] & 16) && g_rbPsoResolve2 ? g_rbPsoResolve2 : g_rbPsoResolve); l->Dispatch(((UINT)cd.Width + 15) / 16, (cd.Height + 15) / 16, 1);  // build 75: outline bit 16 = Resolve2
    RbBarrier(l, out, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
    if (k.look & 1) {  // build 91: keep this rebuilt frame and where its pixels came from, for the eye's next drawn frame
        RbBarrier(l, g_lkTagNow, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        RbBarrier(l, g_lkOut[dst], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        RbBarrier(l, g_lkTag[dst], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        l->CopyResource(g_lkOut[dst], out); l->CopyResource(g_lkTag[dst], g_lkTagNow);
        RbBarrier(l, g_lkOut[dst], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        RbBarrier(l, g_lkTag[dst], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        RbBarrier(l, g_lkTagNow, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        g_lkHave[dst] = true;
    }
    RbBarrier(l, g_saveTex[src], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    if (own) RbBarrier(l, g_saveTex[dst], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    RbTimeEnd(q, l, a, second ? 2 : closeOn ? 1 : 0);
    RbSubmit(q, a);
    if (own) c_rbOwn++;
    c_rbRebuilds++;
    return true;
}
// Lab scoring (`rbscore <path>`): in native stereo, the right eye rebuilt from the left of the same tick, against the real
// right eye and the unmoved left: raw files with a .txt (width height pitch format).
static std::string g_rbScorePath; static int g_rbScoreStep = 0; static ULONGLONG g_rbScoreAt = 0;
static ID3D12Resource* g_rbScoreRead[4] = {};
static int g_rbPairA = -1, g_rbPairB = -1;  // lab `rbpair <path> <mode A> <mode B>`
static D3D12_PLACED_SUBRESOURCE_FOOTPRINT g_rbScoreFp;
static void RbReadback(ID3D12CommandQueue* q, ID3D12Resource* src, uint32_t srcState, int slot) {
    if (!g_rbDev || !src) return;
    D3D12_RESOURCE_DESC d = src->GetDesc(); UINT64 total = 0;
    g_rbDev->GetCopyableFootprints(&d, 0, 1, 0, &g_rbScoreFp, nullptr, nullptr, &total);
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC bd{}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = total; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1;
    bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (!g_rbScoreRead[slot]) g_rbDev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), (void**)&g_rbScoreRead[slot]);
    if (!g_rbScoreRead[slot]) return;
    int a = RbSlot();
    if (a < 0) return;
    RbBarrier(g_rbList, src, srcState, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION x{}, y{};
    x.pResource = g_rbScoreRead[slot]; x.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; x.PlacedFootprint = g_rbScoreFp;
    y.pResource = src; y.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; y.SubresourceIndex = 0;
    g_rbList->CopyTextureRegion(&x, 0, 0, 0, &y, nullptr);
    RbBarrier(g_rbList, src, D3D12_RESOURCE_STATE_COPY_SOURCE, srcState);
    RbSubmit(q, a);
}
static void RbScoreWrite() {
    if (!g_rbScoreAt || GetTickCount64() < g_rbScoreAt) return;
    g_rbScoreAt = 0;
    const char* nm[4] = {"_rebuilt", "_real", "_src", "_rebuiltB"};
    for (int s = 0; s < 4; s++) {
        ID3D12Resource* r = g_rbScoreRead[s]; if (!r) continue;
        void* p = nullptr; D3D12_RANGE rg{0, (SIZE_T)r->GetDesc().Width};
        if (FAILED(r->Map(0, &rg, &p))) continue;
        FILE* o = nullptr; std::string f = g_rbScorePath + nm[s];
        if (!fopen_s(&o, (f + ".raw").c_str(), "wb") && o) { fwrite(p, 1, (size_t)r->GetDesc().Width, o); fclose(o); }
        if (!fopen_s(&o, (f + ".txt").c_str(), "w") && o) { fprintf(o, "%u %u %u %u\n", g_rbScoreFp.Footprint.Width, g_rbScoreFp.Footprint.Height, g_rbScoreFp.Footprint.RowPitch, (unsigned)g_rbScoreFp.Footprint.Format); fclose(o); }
        D3D12_RANGE none{0, 0}; r->Unmap(0, &none);
    }
    Log("REBUILD score pictures written: %s_*", g_rbScorePath.c_str());
}
// After an eye's picture reached the saved texture and the game submitted its frame (Present hook, window thread).
static void RbAfterEye(ID3D12CommandQueue* q, int eye) {
    if (g_rbMode < 2 || !q || g_altEye) return;  // native lab: the right eye rebuilt from the left, for scoring
    if (eye == 0) {
        bool pair = g_rbScoreStep == 1 && g_rbPairA >= 0;
        bool ok = pair ? RbRunAs(q, 0, 1, g_rbPairA, false) && RbRunAs(q, 0, 1, g_rbPairB, true) : RbRun(q, 0, 1);
        if (ok && g_rbScoreStep == 1) {
            Log("RBPAIR %s packet +0x256 now %d, held picture's pair %d", g_rbScorePath.c_str(), g_pktNow, g_pktPrev);
            RbReadback(q, g_rbOut, D3D12_RESOURCE_STATE_COPY_SOURCE, 0); RbReadback(q, g_saveTex[0], D3D12_RESOURCE_STATE_COPY_DEST, 2);
            if (pair) RbReadback(q, g_rbOut2, D3D12_RESOURCE_STATE_COPY_SOURCE, 3);
            g_rbScoreStep = 2;
        }
    } else if (eye == 1 && g_rbScoreStep == 2) {
        RbReadback(q, g_saveTex[1], D3D12_RESOURCE_STATE_COPY_DEST, 1);
        g_rbScoreStep = 0; g_rbScoreAt = GetTickCount64() + 1500;
    }
}

// At an eye's DLSS call in Rebuilt Stereo, after RbCopyAtDlss made this eye's depth and vector copies (game's list).
static void RbMvFixAtDlss(int vp, void* cmd) {
    if (!g_rbMvFixOn || (!g_altEye && g_rbMvFixOn.load() != 5) || g_rbMode < 2 || vp < 1 || vp > 2 || !cmd || !g_rbDev || !g_rbRoot) return;
    int eye = vp - 1;
    RbTagged mt; { std::lock_guard<std::mutex> lk(g_rbMx); mt = g_rbTag[1]; }
    if (!mt.res || !g_rbMv[eye] || !g_rbDepth[eye] || !g_rbValid[eye]) return;
    D3D12_RESOURCE_DESC md = mt.res->GetDesc();
    if (!g_rbMvFixTex || g_rbMvFixTex->GetDesc().Width != md.Width || g_rbMvFixTex->GetDesc().Height != md.Height)
        g_rbMvFixTex = RbTexture(g_rbDev, (UINT)md.Width, md.Height, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
    if (!g_rbMvFixTex) return;
    UINT tw = ((UINT)md.Width + 15) / 16, th = (md.Height + 15) / 16;
    if (!g_rbMvTileTex || g_rbMvTileTex->GetDesc().Width != tw || g_rbMvTileTex->GetDesc().Height != th)
        g_rbMvTileTex = RbTexture(g_rbDev, tw, th, DXGI_FORMAT_R32G32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    if (!g_rbMvTileTex || !g_rbPsoMvTile) return;
    auto* l = (ID3D12GraphicsCommandList*)cmd;
    int a = kRbRing + (g_rbMvAt = (g_rbMvAt + 1) & 63);  // build 67: 64 slots (the game records lists well ahead of the GPU)
    RbConst k{};
    if (!RbInv(RbCmdVP(eye, false), k.srcInv)) return;
    float* f = (float*)&k;
    k.ds[0] = (uint32_t)md.Width; k.ds[1] = md.Height;
    *(float*)((uint8_t*)&k + offsetof(RbConst, nearer)) = g_rbObjScale.load();  // objScale sits where "nearer" is
    memcpy(k.srcPrev, RbCmdVP(eye, true), 64);  // prevVP sits where srcPrev is (build 67: this draw's own, from the ring)
    memcpy(k.srcJit, g_rbJitDepth[eye], 8); k.jitSign = g_rbJitSign.load();
    const bool rebuildOnly = g_rbMvFixOn.load() == 5;  // build 69: Matched for the rebuild only, DLSS keeps the game's vectors
    k.own = rebuildOnly ? 4u : (uint32_t)g_rbMvFixOn.load();  // 1 object part doubled, 2 camera motion only, 3 the game's vectors scaled by objScale
    (void)f;
    memcpy(g_rbCbMem + 768 * a, &k, sizeof k);
    D3D12_CPU_DESCRIPTOR_HANDLE h = g_rbHeap->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)g_rbInc * 12 * a;
    D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE t1 = h; t1.ptr += g_rbInc * 1; D3D12_CPU_DESCRIPTOR_HANDLE t4 = h; t4.ptr += g_rbInc * 4; D3D12_CPU_DESCRIPTOR_HANDLE u1 = h; u1.ptr += g_rbInc * 7;
    D3D12_CPU_DESCRIPTOR_HANDLE t0 = h, t2 = h, t3 = h, t5 = h, u0 = h, u2 = h; t2.ptr += g_rbInc * 2; t3.ptr += g_rbInc * 3; t5.ptr += g_rbInc * 5; u0.ptr += g_rbInc * 6; u2.ptr += g_rbInc * 8;
    sv.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; g_rbDev->CreateShaderResourceView(g_rbDepth[eye], &sv, t1);
    g_rbDev->CreateShaderResourceView(g_rbDepth[eye], &sv, t0); g_rbDev->CreateShaderResourceView(g_rbDepth[eye], &sv, t2); g_rbDev->CreateShaderResourceView(g_rbDepth[eye], &sv, t3);
    sv.Format = DXGI_FORMAT_R16G16_FLOAT; g_rbDev->CreateShaderResourceView(g_rbMv[eye], &sv, t4);
    sv.Format = DXGI_FORMAT_R32G32_FLOAT; g_rbDev->CreateShaderResourceView(g_rbMvTileTex, &sv, t5);
    D3D12_UNORDERED_ACCESS_VIEW_DESC uv{}; uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; uv.Format = DXGI_FORMAT_R16G16_FLOAT;
    g_rbDev->CreateUnorderedAccessView(g_rbMvFixTex, nullptr, &uv, u1); g_rbDev->CreateUnorderedAccessView(g_rbMvFixTex, nullptr, &uv, u2);
    uv.Format = DXGI_FORMAT_R32G32_FLOAT; g_rbDev->CreateUnorderedAccessView(g_rbMvTileTex, nullptr, &uv, u0);
    RbBarrier(l, g_rbMvFixTex, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    l->SetComputeRootSignature(g_rbRoot); l->SetDescriptorHeaps(1, &g_rbHeap);
    l->SetComputeRootConstantBufferView(0, g_rbCb->GetGPUVirtualAddress() + 768 * a);
    D3D12_GPU_DESCRIPTOR_HANDLE gh = g_rbHeap->GetGPUDescriptorHandleForHeapStart(); gh.ptr += (UINT64)g_rbInc * 12 * a;
    l->SetComputeRootDescriptorTable(1, gh);
    RbBarrier(l, g_rbMvTileTex, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    l->SetPipelineState(g_rbPsoMvTile); l->Dispatch(tw, th, 1);
    RbBarrier(l, g_rbMvTileTex, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    l->SetPipelineState(g_rbPsoMvFix); l->Dispatch(tw, th, 1);
    RbBarrier(l, g_rbMvFixTex, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
    if (!rebuildOnly) {
        RbBarrier(l, mt.res, mt.state, D3D12_RESOURCE_STATE_COPY_DEST);
        l->CopyResource(mt.res, g_rbMvFixTex);
        RbBarrier(l, mt.res, D3D12_RESOURCE_STATE_COPY_DEST, mt.state);
    }

    if (k.own >= 2 && g_rbMvCopyFlag) {  // lab `rbmvcopy`  // build 67: the rebuild (and `rbdump`) use the corrected vectors too
        RbBarrier(l, g_rbMv[eye], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        l->CopyResource(g_rbMv[eye], g_rbMvFixTex);
        RbBarrier(l, g_rbMv[eye], D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        RbDumpAtDlss(eye, l);
    }
    c_rbMvFix++;
}
