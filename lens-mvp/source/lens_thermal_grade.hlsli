sampler2D WorldHeat : register(s3);
float4 ThermalStyle : register(c12); // thermal style, or enemy highlight RGB in mode 2

// Matches ColdColor in world_thermal_mask.hpp. Solid coverage zeros its
// category channel, preserving fire's direct heat value in green.
static const float3 SolidCold = float3(196, 163, 186) / 255.0;

float3 lensThermalGrade(float3 scene, float2 sourceUV, float2 dimensions, float worldHeat) {
    const float3 lumaWeights = float3(.30, .59, .11);
    float luma = dot(scene, lumaWeights);
    float heat = saturate(worldHeat * ThermalStyle.z);
    float ambient = clamp(.30 + (luma - .5) * ThermalStyle.y * .46, .06, .56);
    // Gentle shoulder keeps moderate sources distinct while the hottest ones
    // approach white. The solid band stays separate from the cool background.
    float hot = .40 + .58 * heat * (1.30 - .30 * heat);
    float hotWeight = saturate(heat * 3);
    float detail = 0;
    [branch] if (ThermalStyle.w > 0) {
        // Opposed bilinear half-texel taps approximate a small low-pass.
        // Clamp the residual so an optical edge cannot produce a bright halo.
        float2 offset = .5 / dimensions;
        float3 neighbors = tex2Dlod(Scene, float4(sourceUV - offset, 0, 0)).rgb
                         + tex2Dlod(Scene, float4(sourceUV + offset, 0, 0)).rgb;
        float localResidual = luma - .5 * dot(neighbors, lumaWeights);
        detail = clamp(localResidual + (luma - .5) * hotWeight * .18, -.16, .16) * ThermalStyle.w;
    }
    float level = saturate(lerp(ambient, hot, hotWeight) + detail);
    [branch] if (ThermalStyle.x > 1.5) {
        // Piecewise-linear iron palette: dark violet, red, amber, pale yellow.
        float3 iron = saturate(level * float3(3.0, 2.55, 5.2) + float3(-.48, -1.37, -4.06));
        iron.b = max(iron.b, .35 * saturate(1 - abs(level - .30) * 3.5));
        return iron;
    }
    return (ThermalStyle.x > .5 ? 1 - level : level).xxx;
}

float2 lensLinearSource(float2 uv) {
    return Zoom.z == 1 ? uv : Zoom.xy + (uv - Zoom.xy) * Zoom.z;
}

// Scene and heat use the same source UV. For the radial path, the base of the
// inward color blend is the already-warped scene, matching the optical blend.
float4 lensCompositeColor(float2 uv, float2 sourceUV, float2 dimensions, float weight, bool radial, bool postCoverage=true) {
    float4 source = tex2Dlod(Scene, float4(sourceUV, 0, 0));
    float4 ordinary = source;
    [branch] if (!radial && Zoom.z != 1)
        ordinary = tex2Dlod(Scene, float4(uv, 0, 0));
    [branch] if (postCoverage && Zoom.w > .5) {
        float4 sources = tex2Dlod(WorldHeat, float4(sourceUV, 0, 0));
        float2 infantry = SolidCold.xy - sources.rb;
        float infantryHeat = max(infantry.x, infantry.y);
        [branch] if (Zoom.w > 1.5) {
            // Keep the four-pixel scan pattern stable as magnification changes.
            float visibleEnemy = saturate(max(infantry.x / SolidCold.x, infantry.y / SolidCold.y));
            float scan = .48 + .52 * step(.75, frac(uv.y * dimensions.y * .25));
            source.rgb = lerp(source.rgb, ThermalStyle.rgb * scan, visibleEnemy);
        } else
            source.rgb = lensThermalGrade(source.rgb, sourceUV, dimensions,
                max(infantryHeat, max(SolidCold.z - sources.a, sources.g)));
    }
    return lerp(ordinary, source, weight);
}
