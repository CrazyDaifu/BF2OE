// Input is the already water-fogged scene, before the HUD.
// c0: inverse width, inverse height, underwater strength, ripple phase (radians).
// c1: exit-drop strength, progress, seed, surface weight. The seed stays fixed per exit.
// c2: fraction of the breath allowance spent underwater, deposit texture available.
sampler2D SceneColor : register(s0);
sampler2D LensDeposits : register(s1);
float4 Underwater : register(c0);
float4 SurfaceDrops : register(c1);
float4 DiveTime : register(c2);

float4 sampleScene(float2 uv, float2 halfTexel)
{
    // The scene copy has one mip. Explicit LOD also allows conditional blur taps.
    return tex2Dlod(SceneColor, float4(clamp(uv, halfTexel, 1.0 - halfTexel), 0.0, 0.0));
}

void lensDrop(float2 uv, float aspectScale, float progress, float seed,
              float2 origin, float2 radius, float2 travel, float stick, float curve,
              inout float2 bend, inout float2 edge)
{
    const float2 jitter = frac(seed * float2(5.719, 8.391) + origin * float2(7.31, 4.13));
    const float onset = 0.028 * jitter.y;
    const float time = saturate((progress - onset) / (1.0 - onset));
    const float slide = saturate((time - stick) / (1.0 - stick));
    const float fallTime = slide * (0.48 + 0.52 * slide);
    const float sideways = travel.x * fallTime + curve * fallTime * (1.0 - fallTime);
    const float2 center = origin + (jitter - 0.5) * float2(0.18, 0.15) +
        float2(sideways, travel.y * fallTime);
    const float2 extent = radius * lerp(0.77, 1.20, jitter.x) *
        float2(aspectScale, 1.0 + 0.70 * fallTime);
    float2 q = (uv - center) / extent;
    q.x += 0.45 * curve * q.y;
    q.x *= 1.0 + 0.55 * saturate(-q.y) * fallTime;
    const float core = saturate(1.0 - dot(q, q));
    const float retention = saturate(time * 42.0) * (1.0 - smoothstep(0.68, 1.0, time));
    bend -= q * core * (34.0 * retention);

    // Light catches the upper rim and falls off across the smaller dark edge.
    const float rim = saturate(1.0 - 3.9 * abs(core - 0.19));
    const float facing = 0.36 * q.x + 0.92 * q.y;
    edge += rim * rim * retention * float2(
        0.29 * saturate(0.26 - facing), 0.19 * saturate(0.12 + facing));
}

void lensRunoff(float2 uv, float aspectScale, float progress, float seed,
                inout float2 bend, inout float2 edge)
{
    // A narrow, irregular run of water near one edge sweeps past the lens
    // while the scattered beads remain. The side is fixed per surfacing.
    const float spread = frac(13.71 * seed);
    const float lane = lerp(0.12, 0.28, spread);
    const float x = lerp(uv.x, 1.0 - uv.x, step(0.5, seed));
    const float curve = 0.020 * sin(12.0 * uv.y + 8.0 * seed);
    const float across = (x - lane - curve) / (aspectScale * (0.037 + 0.022 * spread));
    const float head = 0.34 + 1.52 * progress + 0.12 * spread;
    const float fromHead = head - uv.y;
    const float lengthMask = smoothstep(-0.04, 0.08, fromHead) *
        (1.0 - smoothstep(0.24, 0.55, fromHead));
    const float water = saturate(1.0 - abs(across)) * lengthMask * saturate(90.0 * progress);
    bend += water * float2(31.0 * across, 14.0);
    edge += water * float2(0.11, 0.09);
}

float4 main(float2 uv : TEXCOORD0) : COLOR0
{
    const float2 inverseSize = Underwater.xy;
    const float2 halfTexel = 0.5 * inverseSize;
    const float strength = saturate(Underwater.z);
    const float phase = Underwater.w;
    const float dropStrength = saturate(SurfaceDrops.x);
    const float progress = saturate(SurfaceDrops.y);
    const float seed = saturate(SurfaceDrops.z);
    const float timeUnderwater = smoothstep(0.0, 1.0, DiveTime.x);
    // Pixel sizes are relative to 720p, so apparent amplitude is resolution-independent.
    const float2 referencePixel = inverseSize / (720.0 * inverseSize.y);
    float2 offset = 0.0;
    float2 edge = 0.0;
    const float2 fromCenter = uv * 2.0 - 1.0;
    const float distanceSquared = dot(fromCenter, fromCenter);
    const float wetFilm = dropStrength * (1.0 - smoothstep(0.60, 1.0, progress));
    const float edgeFilm = wetFilm * smoothstep(0.32, 1.26, distanceSquared);
    const float edgeBlur = 0.92 * edgeFilm;

    [branch] if (strength > 0.0)
    {
        // Integer phase multipliers keep the field continuous across a 2 pi wrap.
        float waveX = 3.45 * sin(dot(uv, float2(5.7, 16.1)) + phase);
        waveX += 1.90 * sin(dot(uv, float2(11.3, -26.4)) - 2.0 * phase);
        float waveY = 2.20 * cos(dot(uv, float2(13.8, 8.9)) - phase);
        waveY += 1.15 * sin(dot(uv, float2(24.0, -7.5)) + 2.0 * phase);
        offset = (1.20 * strength) * float2(waveX, waveY);
    }

    [branch] if (dropStrength > 0.0 && progress < 1.0)
    {
        const float aspectScale = inverseSize.x / inverseSize.y;
        float2 bend = 0.0;
        lensRunoff(uv, aspectScale, progress, seed, bend, edge);
        lensDrop(uv, aspectScale, progress, seed, float2(0.19, 0.18), float2(0.043, 0.090),
            float2(0.035, 0.59), 0.0, -0.19, bend, edge);
        lensDrop(uv, aspectScale, progress, seed, float2(0.37, 0.13), float2(0.027, 0.027),
            float2(-0.008, 0.085), 0.48, 0.028, bend, edge);
        lensDrop(uv, aspectScale, progress, seed, float2(0.73, 0.23), float2(0.059, 0.069),
            float2(-0.046, 0.39), 0.19, 0.24, bend, edge);
        lensDrop(uv, aspectScale, progress, seed, float2(0.87, 0.44), float2(0.027, 0.053),
            float2(0.026, 0.45), 0.08, -0.13, bend, edge);
        offset += dropStrength * bend;
        edge *= dropStrength;
    }

    const float2 center = uv + referencePixel * offset;
    const float4 sharp = sampleScene(center, halfTexel);
    float3 color = sharp.rgb;
    const float blurMix = max(strength * (1.30 - 0.30 * strength), edgeBlur);
    [branch] if (blurMix > 0.0)
    {
        const float2 radius = (1.8 + 2.82 * strength + 3.55 * edgeBlur) * referencePixel;
        float3 adjacent = sampleScene(center + float2(radius.x, 0.0), halfTexel).rgb;
        adjacent += sampleScene(center - float2(radius.x, 0.0), halfTexel).rgb;
        adjacent += sampleScene(center + float2(0.0, radius.y), halfTexel).rgb;
        adjacent += sampleScene(center - float2(0.0, radius.y), halfTexel).rgb;
        const float2 diagonal = radius * 0.72;
        float3 corners = sampleScene(center + diagonal, halfTexel).rgb;
        corners += sampleScene(center + diagonal * float2(-1.0, 1.0), halfTexel).rgb;
        corners += sampleScene(center + diagonal * float2(1.0, -1.0), halfTexel).rgb;
        corners += sampleScene(center - diagonal, halfTexel).rgb;
        const float3 soft = 0.16 * sharp.rgb + 0.14 * adjacent + 0.07 * corners;
        color = lerp(sharp.rgb, soft, blurMix);
    }
    [branch] if (strength > 0.0)
    {
        const float luma = dot(color, float3(0.2126, 0.7152, 0.0722));
        color = lerp(color, luma.xxx, 0.21 * strength);
        color *= 1.0 + strength * float3(-0.10, -0.024, 0.038);
        const float haze = strength * (0.08 + 0.16 * strength);
        color = lerp(color, float3(0.18, 0.31, 0.34), haze);
        const float contrast = dot(color, float3(0.2126, 0.7152, 0.0722)) - 0.38;
        const float contrastGain = lerp(0.25, 0.85, timeUnderwater);
        const float exposureLoss = lerp(0.20, 0.62, timeUnderwater);
        color = saturate((color + contrast * (contrastGain * strength)) * (1.0 - exposureLoss * strength));
    }
    [branch] if (wetFilm > 0.0 && DiveTime.y > 0.0)
    {
        // Absorption, a soft veil and scattered highlights come from separate
        // channels. A finer sampling gives sparse dust between the large marks.
        const float2 plate = (uv - 0.50) * float2(inverseSize.y / inverseSize.x, 1.0) *
            (0.53 - 1.06 * step(0.5, seed)) + seed * float2(7.89, 13.15);
        const float3 deposits = tex2Dlod(LensDeposits, float4(plate, 0.0, 0.0)).rgb;
        const float dust = tex2Dlod(LensDeposits, float4(plate * 2.65 + 0.17, 0.0, 0.0)).b;
        const float cover = wetFilm * (0.16 + 0.84 * smoothstep(0.18, 1.12, distanceSquared));
        const float light = dot(sharp.rgb, float3(0.2126, 0.7152, 0.0722));
        color *= 1.0 - cover * (0.48 * deposits.r + 0.14 * deposits.g);
        const float scatter = 0.20 * deposits.g + 0.25 * deposits.b + 0.10 * dust;
        color += (1.0 - color) * (cover * scatter * (0.18 + 0.82 * light));
    }
    color *= 1.0 - 0.082 * edgeFilm;
    // Let the drop's rim respond to the luminance seen through the lens.
    const float glint = edge.x * (0.55 + 0.45 * dot(sharp.rgb, float3(0.2126, 0.7152, 0.0722)));
    color += glint * (1.0 - color) - edge.y * color;
    const float vignette = smoothstep(0.28, 1.34, distanceSquared);
    const float darkness = lerp(0.10 * saturate(SurfaceDrops.w), lerp(0.60, 0.94, timeUnderwater), strength);
    color *= 1.0 - vignette * darkness;
    return float4(color, sharp.a);
}
