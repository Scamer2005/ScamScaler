// Direct3D 11 HLSL Compute Shader — Contrast Adaptive Sharpening / Softening Pass
// Compatible with Pascal SM 5.0 (GTX 1060 3 GB / 6 GB).
// Note: When official AMD FidelityFX FSR 1.0 headers are fetched via scripts/fetch-third-party.ps1,
// native/third_party/fsr1/ provides AMD's upstream ffx_a.h and ffx_fsr1.h (MIT).

cbuffer RcasCB : register(b0) {
    float4 params; // x = sharpness (0..1), y = mode (0=sharp, 1=crisp, 2=soft), z = splitPos (0..1), w = splitEnabled (0/1)
};

Texture2D<float4> SrcTex : register(t0);
RWTexture2D<float4> DstTex : register(u0);

float Luma(float3 c) {
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

[numthreads(8, 8, 1)]
void CSMain(uint3 tid : SV_DispatchThreadID) {
    uint w, h;
    DstTex.GetDimensions(w, h);
    if (tid.x >= w || tid.y >= h) return;

    float2 uv = (float2(tid.xy) + 0.5) / float2(w, h);
    int2 p = int2(tid.xy);
    int2 maxP = int2(int(w) - 1, int(h) - 1);

    float3 e = SrcTex.Load(int3(p, 0)).rgb;

    // Split-screen comparison: keep left side untouched, draw crisp divider line
    if (params.w > 0.5) {
        float splitPx = params.z * float(w);
        if (abs(float(tid.x) - splitPx) < 1.5) {
            DstTex[tid.xy] = float4(0.0627, 0.7255, 0.5059, 1.0); // Emerald #10B981
            return;
        }
        if (uv.x < params.z) {
            DstTex[tid.xy] = float4(e, 1.0);
            return;
        }
    }

    float3 b = SrcTex.Load(int3(clamp(p + int2( 0, -1), int2(0, 0), maxP), 0)).rgb;
    float3 d = SrcTex.Load(int3(clamp(p + int2(-1,  0), int2(0, 0), maxP), 0)).rgb;
    float3 f = SrcTex.Load(int3(clamp(p + int2( 1,  0), int2(0, 0), maxP), 0)).rgb;
    float3 hN = SrcTex.Load(int3(clamp(p + int2( 0,  1), int2(0, 0), maxP), 0)).rgb;

    float mode = params.y;
    float amount = saturate(params.x);

    if (mode > 1.5) {
        // Soft anti-ringing blur blend
        float3 avg = (b + d + f + hN) * 0.25;
        float blend = 0.12 + amount * 0.36;
        DstTex[tid.xy] = float4(saturate(lerp(e, avg, blend)), 1.0);
        return;
    }

    // RCAS-style adaptive cross-tap sharpening with local min/max halo protection
    float mnL = min(min(Luma(b), Luma(d)), min(min(Luma(f), Luma(hN)), Luma(e)));
    float mxL = max(max(Luma(b), Luma(d)), max(max(Luma(f), Luma(hN)), Luma(e)));
    float hitMin = min(mnL, 1.0 - mxL);
    float amp = saturate(hitMin / max(mxL, 0.0001));
    amp = sqrt(amp);

    float peak = mode > 0.5 ? (-1.0 / lerp(7.0, 4.5, amount)) : (-1.0 / lerp(10.0, 6.2, amount));
    float wL = amp * peak;
    float invSum = 1.0 / (1.0 + 4.0 * wL);
    float3 sharpened = (wL * (b + d + f + hN) + e) * invSum;

    // Strict local clamping prevents ringing halos around text & HUD edges
    float3 localMin = min(min(b, d), min(min(f, hN), e));
    float3 localMax = max(max(b, d), max(max(f, hN), e));
    sharpened = clamp(sharpened, localMin, localMax);

    DstTex[tid.xy] = float4(saturate(sharpened), 1.0);
}
