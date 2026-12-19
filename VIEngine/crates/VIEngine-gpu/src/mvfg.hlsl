// mvfg.hlsl - vi-sp's own frame generation from the title's motion vectors and depth (crate::mvfg). Ported from the
// PS5 frame generator of the same title (ps5-mvfg fork, native/m3b3/mvfg.comp); the rules and their numbers were tuned
// there against real frames. One source, compiled once per pass with PASS defined.
//
// Convention: motion vectors in render pixels after the title's scale, pointing from frame B (the newer, t = 1) to
// frame A (the older, t = 0): A(p + m(p)) = B(p). Depth is kept as rz, 1 at the near plane and 0 at the far one
// (the title's own depth where it is inverted, else 1 - depth), so "farther" is "smaller" in every comparison.
//
// passes: 1 prep (B's motion dilated by nearest depth), 0 clear (keys and level 0, before each generated frame),
// 2 scatter keys (B's texels to time t, 2x2 footprint, the nearest wins), 3 gather motion (one writer per texel),
// 4 pyramid down (farthest valid child), 5 pyramid up (holes take the parent), 6 resolve at the picture's size;
// 7 the title's interface put back over a frame generated from pictures without it (crate::mvfg::interface).

cbuffer Constants : register(b0)
{
    uint2 rsz;      // the size of B's motion and depth in use (render pixels)
    uint2 rszA;     // A's
    uint2 osz;      // the picture's size
    float2 vscale;  // B's motion vectors to render pixels
    float2 vscaleA; // A's
    float t;        // this generated frame's time, 0 (A) to 1 (B)
    uint level;     // passes 4 and 5: the finer level of the two
    uint flags;
    float nearp;    // the near and far plane distances
    float farp;
    uint pad0;
};

// flags
#define F_DEPTH_INVERTED 1u
#define F_HDR 2u       // the picture is linear scRGB (half float), not display-encoded
#define F_SHOW_B 4u    // no history (first frame, reset): the generated frame is B
#define F_NOGAP 8u
#define F_NOEDGE 16u
#define F_NOSHADE 32u
#define F_NOCORE 64u
#define F_NOBOTH 128u
#define F_MVFLIP 256u  // the title's vectors point the other way
#define F_NOFRINGE 0x80000000u

Texture2D<float4> frameA : register(t0);
Texture2D<float4> frameB : register(t1);
Texture2D<float4> depthB : register(t2);
Texture2D<float4> mvB : register(t3);
Texture2D<float4> depthA : register(t4);
Texture2D<float4> mvA : register(t5);
RWTexture2D<float4> dil : register(u0);
RWBuffer<uint> keys : register(u1);
RWTexture2D<float4> lvl[7] : register(u2);
RWTexture2D<float4> outImg : register(u9);
SamplerState linearClamp : register(s0);

float rz_of(float d) { return (flags & F_DEPTH_INVERTED) != 0u ? d : 1.0 - d; }
float meters(float rz)
{
    const float n = min(nearp, farp), f = max(nearp, farp);
    const float far_inf = n / max(rz, 1e-9);
    const float finite = n * f / (n + max(rz, 0.0) * (f - n));
    return rz <= 0.0 ? 1e5 : ((f > 1e6 || f <= n) ? far_inf : finite);
}
float2 mv_of(Texture2D<float4> tex, int2 q, float2 s)
{
    const float2 m = tex.Load(int3(q, 0)).xy * s;
    return (flags & F_MVFLIP) != 0u ? -m : m;
}
float rzB(int2 q) { return rz_of(depthB.Load(int3(clamp(q, int2(0, 0), int2(rsz) - 1), 0)).x); }
float rzA(int2 q) { return rz_of(depthA.Load(int3(clamp(q, int2(0, 0), int2(rszA) - 1), 0)).x); }
float2 mB(int2 q) { return mv_of(mvB, clamp(q, int2(0, 0), int2(rsz) - 1), vscale); }
float2 mA(int2 q) { return mv_of(mvA, clamp(q, int2(0, 0), int2(rszA) - 1), vscaleA); }

void clear_cell(int2 o)
{
    keys[uint(o.y) * rsz.x + uint(o.x)] = 0u;
    lvl[0][o] = float4(0.0, 0.0, 0.0, 0.0);
}
#if PASS == 1 // ---------------- prep: dilate B's motion by nearest depth ----------------
// One 8x8 group shares the two-texel halo used by both motion searches.
groupshared float3 neighborhood[144];
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID, uint3 local : SV_GroupThreadID, uint lane : SV_GroupIndex)
{
    const int2 origin = int2(id.xy - local.xy) - 2;
    for (uint slot = lane; slot < 144u; slot += 64u)
    {
        const int2 q = origin + int2(slot % 12u, slot / 12u);
        neighborhood[slot] = float3(mB(q), rzB(q));
    }
    // Partial groups must finish loading the halo before out-of-bounds lanes leave.
    GroupMemoryBarrierWithGroupSync();
    const int center = int(local.y) * 12 + int(local.x) + 26;
    const int2 o = int2(id.xy);
    if (o.x >= int(rsz.x) || o.y >= int(rsz.y))
        return;
    // The first generated frame uses this same grid and descriptor table.
    clear_cell(o);
    // On flat surfaces an equal-depth neighbour must not shift the motion field.
    float bd = neighborhood[center].z;
    float2 bm = neighborhood[center].xy;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
        {
            const float3 sampleData = neighborhood[center + dy * 12 + dx];
            const float d = sampleData.z;
            if (d > bd)
            {
                bd = d;
                bm = sampleData.xy;
            }
        }
    // An object's edge texels carry a mix of its motion and the background's; they scattered half-way into the gap
    // beside it as a streak in the object's color. Where something clearly farther is within 2 texels, take, of the
    // texels about as near as the nearest, the one whose motion differs most from that farther thing's.
    if (bd > 0.0 && (flags & F_NOEDGE) == 0u)
    {
        // Same clockwise visit order at radii one and two, preserving tie breaks.
        const int offsets[17] = { 0, 1, 13, 12, 11, -1, -13, -12, -11, 2, 26, 24, 22, -2, -26, -24, -22 };
        float fd = 1e30;
        float2 fm = float2(0.0, 0.0);
        for (int i = 1; i < 17; ++i)
        {
            const float3 candidate = neighborhood[center + offsets[i]];
            if (max(candidate.z, 0.0) < fd)
            {
                fd = max(candidate.z, 0.0);
                fm = candidate.xy;
            }
        }
        const float zn = meters(bd), zf = meters(fd);
        if (zf > zn * 1.2 + 0.1)
        {
            float best = -1.0;
            for (int j = 0; j < 17; ++j)
            {
                const float3 candidate = neighborhood[center + offsets[j]];
                if (candidate.z > bd * 0.9)
                {
                    const float e = length(candidate.xy - fm);
                    if (e > best)
                    {
                        best = e;
                        bm = candidate.xy;
                    }
                }
            }
        }
    }
    dil[o] = float4(bm, max(bd, 0.0), 1.0);
}
#elif PASS == 0 // ---------------- clear: keys and level 0 ----------------
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID)
{
    const int2 o = int2(id.xy);
    if (o.x >= int(rsz.x) || o.y >= int(rsz.y))
        return;
    clear_cell(o);
}
#elif PASS == 2 || PASS == 3 // ---------------- project B to time t ----------------
// Reserve enough low bits for the full source index. The old second scatter
// raced when several source texels shared both quantized depth and speed.
uint source_bits()
{
    return uint(firstbithigh(max(1u, rsz.x * rsz.y - 1u))) + 1u;
}
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= rsz))
        return;
    const uint bits = source_bits();
    const uint index = id.y * rsz.x + id.x;
#if PASS == 2
    const float4 v = dil[id.xy];
    if (v.w < 0.5)
        return;
    const float2 pos = float2(id.xy) + (1.0 - t) * v.xy;
    if (any(pos <= -1.0) || any(pos >= float2(rsz)))
        return;
    const int2 f = int2(floor(pos));
    // Keep the 20% depth bands over the near and middle range. Use remaining
    // bits for speed, then subpixel proximity and a unique final tie break.
    const uint zbits = min(6u, 32u - bits);
    const uint zmax = (1u << zbits) - 1u;
    const uint z = v.z > 0.0 ? uint(clamp(floor(log2(max(v.z, 1e-12)) * 3.8018) + float(zmax), 2.0, float(zmax))) : 1u;
    const uint detail = 32u - bits - zbits;
    const uint weightBits = min(2u, detail / 2u);
    const uint speeds = 1u << (detail - weightBits);
    const uint speed = uint(saturate(1.0 - length(v.xy) / 64.0) * float(speeds - 1u));
    const uint base = (z << (32u - zbits)) | (speed << (weightBits + bits)) | index;
    for (int j = 0; j < 4; ++j)
    {
        const int2 q = f + int2(j & 1, j >> 1);
        if (any(uint2(q) >= rsz))
            continue;
        const float2 w = saturate(1.0 - abs(pos - float2(q)));
        const uint weight = uint(w.x * w.y * float((1u << weightBits) - 1u) + 0.5);
        InterlockedMax(keys[uint(q.y) * rsz.x + uint(q.x)], base | (weight << bits));
    }
#else
    const uint key = keys[index];
    if (key != 0u)
    {
        const uint src = key & ((1u << bits) - 1u);
        lvl[0][id.xy] = dil[uint2(src % rsz.x, src / rsz.x)];
    }
#endif
}
#elif PASS == 4 // ---------------- pyramid down: each cell = its farthest valid child ----------------
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID)
{
    // The textures can exceed the current render area. Never propagate old edge cells.
    const uint2 src = ((rsz - 1u) >> level) + 1u;
    const uint2 dst = (src + 1u) >> 1u;
    const int2 o = int2(id.xy);
    if (any(id.xy >= dst))
        return;
    float4 best = float4(0.0, 0.0, 0.0, 0.0);
    float bd = 1e30;
    for (int j = 0; j < 4; ++j)
    {
        const int2 q = o * 2 + int2(j & 1, j >> 1);
        if (any(uint2(q) >= src))
            continue;
        const float4 v = lvl[level][q];
        if (v.w > 0.5 && v.z < bd)
        {
            bd = v.z;
            best = v;
        }
    }
    lvl[level + 1][o] = best;
}
#elif PASS == 5 // ---------------- pyramid up: a hole takes its parent ----------------
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID)
{
    const uint2 fine = ((rsz - 1u) >> level) + 1u;
    const int2 o = int2(id.xy);
    if (any(id.xy >= fine))
        return;
    if (lvl[level][o].w > 0.5)
        return;
    const float4 p = lvl[level + 1][id.xy >> 1u];
    if (p.w > 0.5)
        lvl[level][o] = float4(p.xyz, 1.0);
}
#elif PASS == 6 // ---------------- resolve: the generated frame at time t ----------------
// Colors are worked on in "8-bit units", 0..255 of a display encoding (as stored for the title's 8-bit pictures, PQ
// for a linear HDR one), so every threshold means what it meant on the PS5.
float3 pq_encode(float3 lin)
{
    const float3 y = pow(max(lin * (80.0 / 10000.0), 0.0), 0.1593017578);
    return pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), 78.84375);
}
float3 pq_decode(float3 e)
{
    const float3 p = pow(max(e, 0.0), 1.0 / 78.84375);
    return pow(max((p - 0.8359375) / (18.8515625 - 18.6875 * p), 0.0), 1.0 / 0.1593017578) * (10000.0 / 80.0);
}
float4 enc(float4 c) { return (flags & F_HDR) != 0u ? float4(pq_encode(c.rgb) * 255.0, c.a) : c * 255.0; }
float4 fetch(Texture2D<float4> s, int2 q) { return enc(s.Load(int3(clamp(q, int2(0, 0), int2(osz) - 1), 0))); }
float4 bilinear(Texture2D<float4> s, float2 q) { return enc(s.SampleLevel(linearClamp, q / float2(osz), 0.0)); }
float3 lp5(Texture2D<float4> s, float2 q, float3 center, bool reuse)
{
    const int2 c = int2(q);
    float3 a = center;
    for (int k = reuse ? 1 : 0; k < 5; ++k)
    {
        const int2 off = !reuse && k == 0 ? int2(0, 0) : int2((k & 1) != 0 ? 8 : -8, k > 2 ? 8 : -8);
        a += fetch(s, c + off).rgb;
    }
    return a / 5.0;
}
float4 out_of(float3 c, float a)
{
    float4 result = float4(saturate(c / 255.0), a / 255.0);
    if ((flags & F_HDR) != 0u)
        result = float4(pq_decode(c / 255.0), a);
    return result;
}
// is a texel next to this one clearly nearer than zP? (a background sample taken right beside something nearer
// carries its color: soft edges)
bool near_edge(bool inA_, int2 q, float zP)
{
    for (int k = 0; k < 4; ++k)
    {
        const int2 n = q + (k == 0 ? int2(1, 0) : k == 1 ? int2(-1, 0) : k == 2 ? int2(0, 1) : int2(0, -1));
        if (meters(inA_ ? rzA(n) : rzB(n)) < zP * 0.8 - 0.1)
            return true;
    }
    return false;
}
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID)
{
    const int2 p = int2(id.xy);
    if (p.x >= int(osz.x) || p.y >= int(osz.y))
        return;
    if ((flags & F_SHOW_B) != 0u)
    {
        outImg[p] = frameB.Load(int3(p, 0));
        return;
    }
    const float2 sc = float2(osz) / float2(rsz);
    const float2 scA = float2(osz) / float2(rszA);
    const int2 r = clamp(int2((float2(p) + 0.5) / sc), int2(0, 0), int2(rsz) - 1);
    float4 v = lvl[0][r];
    // no motion found at any pyramid level (a band wider than the coarsest cell where the scene enters the frame while
    // turning): B's own motion here
    if (v.w < 0.5)
        v = float4(mB(r), rzB(r), 1.0);
    const bool hole = keys[uint(r.y) * rsz.x + uint(r.x)] == 0u;
    // A gap because B's part has left the frame, not because something covers it (at speed: a line and a box along the
    // bottom and right): B's own motion continued past the frame edge, followed back to the last place inside the frame.
    bool offB = false;
    if (hole && (flags & F_NOCORE) == 0u)
    {
        float2 M = mB(r);
        const float2 pr = (float2(p) + 0.5) / sc, rlim = float2(rsz);
        for (int it = 0; it < 4 && !offB; ++it)
        {
            const float2 d = (1.0 - t) * M;
            float2 q = pr - d;
            const bool out_ = !(all(q >= float2(0.0, 0.0)) && all(q < rlim));
            if (out_)
            {
                float s = 1.0;
                if (q.x < 0.5)
                    s = min(s, (pr.x - 0.5) / max(d.x, 1e-3));
                if (q.x > rlim.x - 0.5)
                    s = min(s, (pr.x - (rlim.x - 0.5)) / min(d.x, -1e-3));
                if (q.y < 0.5)
                    s = min(s, (pr.y - 0.5) / max(d.y, 1e-3));
                if (q.y > rlim.y - 0.5)
                    s = min(s, (pr.y - (rlim.y - 0.5)) / min(d.y, -1e-3));
                q = pr - max(s, 0.0) * d;
            }
            const int2 iq = clamp(int2(q), int2(0, 0), int2(rsz) - 1);
            const float2 n = mB(iq);
            if (out_ && length(n - M) < 0.25 * length(M) + 2.0)
            {
                offB = true;
                v.xyz = float3(n, rzB(iq));
            }
            M = n;
        }
    }
    // A gap (nothing of B lands here: it was hidden in B, so it is background). The pyramid's fill often hands it the
    // motion of the object that left, a block-shaped ghost beside the character on camera turns. Candidates: that fill,
    // refined with A's own motion followed to this place; a candidate is valid when A, where it lands, moves the way it
    // assumes; of the valid ones the farthest wins.
    if (hole && !offB && (flags & F_NOGAP) == 0u)
    {
        // Start at the pixel in A, not at a motion shared by a 64x64 parent.
        // Convert A motion into B render units before testing convergence.
        const float2 localA = mA(int2((float2(p) + 0.5) / scA)) * (scA / sc);
        float2 cm = localA;
        float3 best = v.xyz;
        float best_z = -1.0;
        for (int it = 0; it < 5; ++it)
        {
            const float2 q = ((float2(p) + 0.5) / sc + t * cm) * (sc / scA);
            const bool in_ = all(q >= float2(0.0, 0.0)) && all(q < float2(rszA));
            const int2 iq = clamp(int2(q), int2(0, 0), int2(rszA) - 1);
            const float2 am = mA(iq) * (scA / sc);
            const float ad = rzA(iq);
            const float rr = length(am - cm);
            if (in_ && rr < max(2.0, 0.25 * length(cm)) && meters(ad) > best_z)
            {
                best_z = meters(ad);
                best = float3(am, ad);
            }
            // Only try the parent if the local search failed.
            if (it == 2 && best_z >= 0.0) break;
            cm = it == 2 ? v.xy : am;
        }
        // A coarse cell can span 64 render pixels. If none of its projections
        // agree with A, use motion at this pixel instead of moving the whole cell.
        if (best_z >= 0.0)
            v.xyz = best;
        else
            v.xyz = float3(mB(r), rzB(r));
    }
    const float2 m = v.xy * sc;
    const float2 c = float2(p) + 0.5;
    const float2 qA = c + t * m;
    const float2 qB = c - (1.0 - t) * m;
    const float4 cA = bilinear(frameA, qA);
    const float4 cB = bilinear(frameB, qB);
    const float2 lim = float2(osz);
    const bool inA = all(qA >= float2(0.0, 0.0)) && all(qA < lim);
    const bool inB = all(qB >= float2(0.0, 0.0)) && all(qB < lim);
    bool visA = inA;
    float softA = 1.0; // A's share, lowered step by step as A's own motion disagrees (a hard switch showed as outlines)
    float2 mA_land = float2(1e4, 1e4); // A's own motion where the A sample lands (unknown: huge)
    const bool visB0 = !hole && inB;
    if (visA)
    {
        // is the point hidden in A by something nearer, or did A show something much farther there?
        const int2 ra = clamp(int2(qA / scA), int2(0, 0), int2(rszA) - 1);
        mA_land = mA(ra) * (scA / sc);
        const float zA = meters(rzA(ra)), zP = meters(v.z);
        // the far limit grows with the motion: a road rushing at the camera is 2-3 m farther in A than in B
        const float far_k = (flags & F_NOCORE) == 0u ? length(m) / 150.0 : 0.0;
        visA = zA > zP * 0.97 - 0.05 && zA < zP * (1.3 + far_k) + 1.0;
        // a car's bumper and the road under it are almost equally far: compare A's own motion there too
        if (visA && visB0)
        {
            const float lim_m = max(4.0, 0.6 * length(v.xy));
            softA = 1.0 - saturate((length(mA_land - v.xy) - lim_m) / (0.5 * lim_m));
        }
    }
    const float dA0 = rzA(int2((float2(p) + 0.5) / scA));
    bool visB = visB0;
    // the character's outline as a hairline in the sky on both sides on camera turns: one sample lands right beside
    // the character in its frame and carries the soft edge; the other frame has a clean sample: use that one alone
    if (visA && visB && (flags & F_NOFRINGE) == 0u)
    {
        const float zE = meters(v.z);
        const bool eA = near_edge(true, int2(qA / scA), zE);
        const bool eB = near_edge(false, int2(qB / sc), zE);
        if (eA && !eB)
            visA = false;
        else if (eB && !eA)
            visB = false;
    }
    // Weight each projection by its own bilinear footprint. No screen-space
    // border band: identical motion and colors must get identical weights.
    // Fade a projection as its footprint leaves the source, not at a fixed
    // screen coordinate. The transition grows only along the moving axis.
    const float2 footprint = 1.0 + min(abs(m) * 0.25, 16.0);
    const float2 coverageA = smoothstep(0.0, footprint, min(qA, lim - qA));
    const float2 coverageB = smoothstep(0.0, footprint, min(qB, lim - qB));
    const float shA = visA ? (1.0 - t) * softA * coverageA.x * coverageA.y : 0.0;
    const float shB = visB ? t * coverageB.x * coverageB.y : 0.0;
    // neither usable: if only one of the two samples is inside the frame, take that one
    const float wNone = inA != inB ? (inA ? 1.0 : 0.0) : 1.0 - t;
    const float wA = (shA + shB) > 0.0 ? shA / (shA + shB) : wNone;
    float4 o = cA * wA + cB * (1.0 - wA);
    const float4 a0 = fetch(frameA, p), b0 = fetch(frameB, p);
    const float3 dd = abs(a0.rgb - b0.rgb);
    const float du = max(dd.r, max(dd.g, dd.b));
    // Shading that stays in place on screen while the ground under it moves (the car's shadow, its contact strip): the
    // title's motion is the ground's, so the warp carries lit road into the shadow and the dark strip down the road.
    // Where only one frame gives the sample, or the two disagree, and the same place is about equally bright in both
    // real frames, take that place itself.
    if ((flags & F_NOSHADE) == 0u)
    {
        bool want = false;
        float kdis = 1.0;
        if (visA && visB && (flags & (F_NOCORE | F_NOBOTH)) == 0u)
        {
            const float3 dw3 = abs(cA.rgb - cB.rgb);
            kdis = saturate((max(dw3.r, max(dw3.g, dw3.b)) - 10.0) / 10.0);
            // Both projections can land on road while a stationary car shadow
            // covers this pixel in both real frames. Require local agreement
            // before preferring that shadow, even if the projections agree.
            const float3 residual = abs(o.rgb - lerp(a0.rgb, b0.rgb, t));
            const float error = max(residual.r, max(residual.g, residual.b));
            const float stable = 1.0 - smoothstep(2.0, 10.0, du);
            kdis = max(kdis, stable * smoothstep(12.0, 36.0, error));
            want = kdis > 0.0;
        }
        else if (wA <= 0.05 && !hole && inA && inB)
            want = length(mA_land) * sc.x < 16.0;
        else if (wA >= 0.95 && hole && inA)
        {
            want = !inB;
            if (inB)
            {
                const float2 mBq = mB(int2(qB / sc));
                want = length(mBq - v.xy) < 0.35 * length(v.xy) + 2.0;
                // B moves faster there than the guess: followed with B's own motion, this place is past the frame edge
                if (!want && (flags & F_NOCORE) == 0u)
                {
                    const float2 u = c - (1.0 - t) * mBq * sc;
                    want = !(all(u >= float2(0.0, 0.0)) && all(u < lim));
                }
            }
        }
        if (want)
        {
            const float3 A0 = lp5(frameA, float2(p), a0.rgb, true), B0 = lp5(frameB, float2(p), b0.rgb, true);
            const float3 d0 = abs(A0 - B0);
            const float kst = kdis * (1.0 - saturate((max(d0.r, max(d0.g, d0.b)) - 6.0) / 6.0));
            if (kst > 0.0 && (flags & F_NOCORE) == 0u)
                o.rgb = lerp(o.rgb, a0.rgb * (1.0 - t) + b0.rgb * t, kst);
            else if (kst > 0.0)
            {
                const float3 Aw = lp5(frameA, qA, 0.0, false);
                const float3 Bw = lp5(frameB, qB, 0.0, false);
                o.rgb = clamp(o.rgb + kst * ((A0 * (1.0 - t) + B0 * t) - (Aw * wA + Bw * (1.0 - wA))), 0.0, 255.0);
            }
        }
    }
    // B's part is past the frame edge and A, where the sample lands, shows something that stands still on screen (the
    // car): neither frame has this place, so the same place in both
    // When both projections miss, clamping stretches unrelated edge pixels into a streak.
    if ((!inA && !inB) || (hole && !visA && !inB) ||
        (offB && inA && length(mA_land) * sc.x < 24.0 && length(mA_land - v.xy) > 0.6 * length(v.xy)))
        o = a0 * (1.0 - t) + b0 * t;
    // a thin near thing (a pole, a wire) passing between its places in A and B: both frames show the far background
    const float z0 = min(meters(dA0), meters(rzB(r)));
    const bool thin = visA && visB && z0 > 15.0 && meters(v.z) < z0 * 0.9;
    // text that is not in the title's interface plane (subtitles): the place and at least three of its four neighbors
    // 2 px away unchanged between A and B
    bool text_here = false;
    if (du < 2.5 && length(m) > 2.0 && !thin)
    {
        int ns = 0;
        for (int k = 0; k < 4; ++k)
        {
            const int2 n = p + (k == 0 ? int2(2, 0) : k == 1 ? int2(-2, 0) : k == 2 ? int2(0, 2) : int2(0, -2));
            const float3 dn = abs(fetch(frameA, n).rgb - fetch(frameB, n).rgb);
            ns += max(dn.r, max(dn.g, dn.b)) < 2.5 ? 1 : 0;
        }
        text_here = ns >= 3;
    }
    if (text_here)
        o = (a0 + b0) * 0.5;
    // overlays the vectors do not describe: both warped samples valid but clearly disagreeing while the same place
    // barely changed -> the same place
    else if (visA && visB && !thin)
    {
        const float3 dwv = abs(cA.rgb - cB.rgb);
        const float dw = max(dwv.r, max(dwv.g, dwv.b));
        if (du < 0.25 * dw && du < 24.0 && dw > 48.0)
            o = a0 * (1.0 - t) + b0 * t;
    }
    // Normalizing a lone sample cancels its coverage. Restore confidence
    // at a disocclusion so the last valid row cannot snap to a clamped row.
    // Coverage alone does not make a rejected motion vector reliable.
    const float validA = visA ? softA * coverageA.x * coverageA.y : 0.0;
    const float validB = visB ? coverageB.x * coverageB.y : 0.0;
    // Road motion can cross a camera-relative bumper. Only prefer the
    // unwarped sample when both real frames agree here and both local
    // velocities are small in output pixels. Never lock a moving silhouette.
    if (visA && visB && softA < 1.0 && du < 12.0 && !thin && (flags & F_NOCORE) == 0u)
    {
        const float2 localB = mB(r) * sc;
        const float2 localA = mA(int2(c / scA)) * scA;
        const float speed2 = max(dot(localA, localA), dot(localB, localB));
        const float still = (1.0 - smoothstep(0.25, 4.0, speed2)) * (1.0 - smoothstep(3.0, 12.0, du));
        const float mismatch = (1.0 - softA) * smoothstep(16.0, 144.0, dot(m, m));
        o.rgb = lerp(o.rgb, lerp(a0.rgb, b0.rgb, t), still * mismatch);
    }
    const float trust = max(validA, validB);
    if (hole || !inA || !inB || (visA != visB && trust < 1.0))
        o.rgb = lerp(lerp(a0.rgb, b0.rgb, t), o.rgb, trust);
    // A fast road can pull the contact shadow under the car down into the
    // uncovered strip. Suppress unsupported darkening only where a second
    // projection is missing or disagrees. Do not mask a fixed screen band.
    if ((flags & F_NOSHADE) == 0u && !thin)
    {
        const float3 lum = float3(0.2126, 0.7152, 0.0722);
        const float lA = dot(a0.rgb, lum), lB = dot(b0.rgb, lum);
        const float lo = min(lA, lB);
        const float excess = lo - dot(o.rgb, lum);
        const float unsupported = smoothstep(4.0, 20.0, excess - lo * 0.12);
        const float disagree = smoothstep(4.0, 24.0, abs(dot(cA.rgb - cB.rgb, lum)));
        const float evidence = min(validA, validB) * (1.0 - disagree);
        const float stable = 1.0 - smoothstep(0.20, 0.55, abs(lA - lB) / max(32.0, lo));
        const float restore = unsupported * (1.0 - evidence) * stable;
        o.rgb = lerp(o.rgb, lerp(a0.rgb, b0.rgb, t), restore);
    }
    outImg[p] = out_of(o.rgb, b0.a);
}
#elif PASS == 7 // ---------------- interface: the title's interface over a generated frame ----------------
// (crate::mvfg::interface) frameA the title's picture, frameB the same without its interface (crate::hudless): the
// generated frame was made from pictures without it, so where the two differ the interface is put back from the
// picture, unmoved, in proportion to the difference (its edges and translucent parts partly).
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID)
{
    const int2 p = int2(id.xy);
    if (p.x >= int(osz.x) || p.y >= int(osz.y))
        return;
    const float4 shown = frameA.Load(int3(p, 0));
    const float3 bare = frameB.Load(int3(p, 0)).rgb;
    const float3 d = abs(shown.rgb - bare);
    float w = max(d.r, max(d.g, d.b));
    if ((flags & F_HDR) != 0u)
        w /= max(1.0, max(max(shown.r, max(shown.g, shown.b)), max(bare.r, max(bare.g, bare.b))));
    w = saturate(w * 64.0);
    if (w > 0.0)
        outImg[p] = lerp(outImg[p], shown, w);
}
#endif
