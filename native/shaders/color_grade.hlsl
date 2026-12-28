// Direct3D 11 HLSL Compute Shader — ScamScaler Color Grading, LUT & HUD Exclusion Pass
// Pascal SM 5.0 compatible (no Tensor Cores, no SM 6.6 requirement).

cbuffer ColorGradeCB : register(b0) {
    float4 exposureBrightnessContrastGamma; // x=expMul, y=brightness, z=contrast, w=invGamma
    float4 satVibTempTint;                  // x=saturation, y=vibrance, z=temperature, w=tint
    float4 levelsShadowsHighlights;         // x=black, y=white, z=shadows, w=highlights
    float4 rgbGainAndHue;                   // xyz=rgbGain, w=hueRad
    float4 wheelLift;                       // xyz=lift
    float4 wheelGamma;                      // xyz=midtone
    float4 wheelGain;                       // xyz=highlight
    float4 hudExcludeRect;                  // x=minX, y=minY, z=maxX, w=maxY (normalized 0..1)
    float4 options;                         // x=splitPos, y=acesToneMap, z=hudExcludeOn, w=sharpness
};

Texture2D<float4> SrcTex : register(t0);
Texture3D<float4> LutTex : register(t1);
SamplerState LinearClamp : register(s0);
RWTexture2D<float4> DstTex : register(u0);

float3 ApplyAcesFilmic(float3 x) {
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

[numthreads(8, 8, 1)]
void CSMain(uint3 tid : SV_DispatchThreadID) {
    uint w, h;
    DstTex.GetDimensions(w, h);
    if (tid.x >= w || tid.y >= h) return;

    float2 uv = (float2(tid.xy) + 0.5) / float2(w, h);
    float3 orig = SrcTex[tid.xy].rgb;

    // Split-screen comparison or HUD exclusion zone keeps original pixels untouched.
    if (uv.x < options.x) {
        DstTex[tid.xy] = float4(orig, 1.0);
        return;
    }
    if (options.z > 0.5 && uv.x >= hudExcludeRect.x && uv.x <= hudExcludeRect.z &&
        uv.y >= hudExcludeRect.y && uv.y <= hudExcludeRect.w) {
        DstTex[tid.xy] = float4(orig, 1.0);
        return;
    }

    float3 c = orig * exposureBrightnessContrastGamma.x * rgbGainAndHue.xyz + exposureBrightnessContrastGamma.y;

    float temp = satVibTempTint.z;
    float tint = satVibTempTint.w;
    c.r *= 1.0 + temp * 0.14 + tint * 0.06;
    c.g *= 1.0 - tint * 0.08;
    c.b *= 1.0 - temp * 0.14 + tint * 0.06;

    float range = max(0.05, levelsShadowsHighlights.y - levelsShadowsHighlights.x);
    c = (c - levelsShadowsHighlights.x) / range;
    c = (c - 0.5) * exposureBrightnessContrastGamma.z + 0.5;

    float luma = dot(c, float3(0.2126, 0.7152, 0.0722));
    float sMask = pow(1.0 - saturate(luma), 2.0);
    float hMask = pow(saturate(luma), 2.0);
    c += levelsShadowsHighlights.z * 0.18 * sMask + levelsShadowsHighlights.w * 0.18 * hMask;
    c += wheelLift.xyz * sMask + wheelGain.xyz * hMask;

    if (options.y > 0.5) {
        c = ApplyAcesFilmic(max(0.0, c));
    }

    float l2 = dot(c, float3(0.2126, 0.7152, 0.0722));
    float curSat = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
    float effSat = satVibTempTint.x + satVibTempTint.y * (1.0 - saturate(curSat));
    c = lerp(float3(l2, l2, l2), c, effSat);

    c = pow(saturate(c + wheelGamma.xyz * 0.25), exposureBrightnessContrastGamma.w);

    DstTex[tid.xy] = float4(c, 1.0);
}
