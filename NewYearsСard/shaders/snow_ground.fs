#version 330

in vec3 fragWorldPos;
in vec3 fragNormal;
in vec2 fragTexCoord;

uniform vec3 uViewPos;
uniform vec3 uSkyZenith;
uniform vec3 uSkyMid;
uniform vec3 uSkyHorizonGlow;
uniform vec3 uSnowShadowColor;
uniform vec3 uSnowLitColor;
uniform vec3 uWarmLightColor;
uniform vec4 uClusterLights[24];
uniform float uTime;

out vec4 finalColor;

float Hash13(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

void main()
{
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(uViewPos - fragWorldPos);
    float distCenter = length(fragWorldPos.xz);

    /* Cool moonlit silver-blue winter snow shading */
    vec3 moonDir = normalize(vec3(-0.42, 0.80, -0.44));
    float diffMoon = max(dot(N, moonDir), 0.0) * 0.65 + 0.35;
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 3.0);

    float micro = Hash13(floor(fragWorldPos * 85.0));
    vec3 snowBase = mix(uSnowShadowColor, uSnowLitColor, diffMoon * 0.72 + fresnel * 0.24);
    snowBase *= (0.95 + 0.08 * micro);

    /* Soft organic tree contact shadow beneath lowest boughs */
    float angle = atan(fragWorldPos.z, fragWorldPos.x);
    float boughEdge = 1.82 + 0.18 * sin(angle * 7.0 + 0.4) + 0.09 * cos(angle * 13.0);
    float shadowMask = 1.0 - 0.90 * exp(-(distCenter * distCenter) / (boughEdge * boughEdge * 0.56));
    shadowMask = clamp(shadowMask, 0.08, 1.0);
    snowBase *= shadowMask;

    /* Delicate localized warm golden light pools near lower garlands, respecting tree core shadow */
    vec3 warmAccum = vec3(0.0);
    for (int i = 0; i < 24; i++)
    {
        vec3 lp = uClusterLights[i].xyz;
        float li = uClusterLights[i].w;
        if (li <= 0.001 || lp.y > 1.45) continue;
        vec3 toL = lp - fragWorldPos;
        float d2 = dot(toL, toL) + 0.28;
        float d = sqrt(d2);
        vec3 L = toL / d;
        float nDotL = max(dot(N, L), 0.0) * 0.78 + 0.22;
        float atten = 1.0 / (1.0 + d2 * 2.8 + d2 * d2 * 0.45);
        warmAccum += uWarmLightColor * (li * nDotL * atten * 0.11);
    }

    /* Soft outer golden rim kiss around the snow shadow edge */
    float ringFade = smoothstep(1.30, 2.05, distCenter) * exp(-max(distCenter - 2.05, 0.0) * 0.95);
    float activeGlow = uClusterLights[0].w * 0.5 + uClusterLights[2].w * 0.5;
    warmAccum += uWarmLightColor * (ringFade * activeGlow * 0.028);
    warmAccum *= (0.30 + 0.70 * shadowMask);

    vec3 col = snowBase + warmAccum;

    /* Fine subtle micro-crystalline snow shimmer (no blocky rectangles) */
    vec3 cell = floor(fragWorldPos * 96.0);
    float rSpark = Hash13(cell);
    if (rSpark > 0.985)
    {
        vec3 facetN = normalize(vec3(
            Hash13(cell + 1.7) - 0.5,
            0.55 + Hash13(cell + 3.1) * 0.45,
            Hash13(cell + 5.9) - 0.5
        ));
        vec3 H = normalize(V + normalize(vec3(0.15, 0.85, 0.25)));
        float glint = pow(max(dot(facetN, H), 0.0), 64.0);
        float nearFade = exp(-distCenter * 0.22);
        col += mix(vec3(0.65, 0.80, 1.0), uWarmLightColor, smoothstep(2.8, 1.1, distCenter)) * glint * nearFade * 0.35;
    }

    /* Seamless atmospheric winter mist matching sky.fs identically at horizon */
    vec3 viewDir = normalize(fragWorldPos - uViewPos);
    vec3 treeDir = normalize(vec3(0.0, 2.25, 0.0) - uViewPos);
    float behindTree = max(dot(viewDir, treeDir), 0.0);
    float horizonBand = exp(-abs(viewDir.y - 0.02) * 5.2);
    vec3 skyMatch = mix(uSkyMid, uSkyZenith, smoothstep(-0.02, 0.56, max(viewDir.y, 0.0)));
    skyMatch += uSkyHorizonGlow * pow(behindTree, 6.5) * (0.50 + 0.50 * horizonBand) * 0.95;
    skyMatch += uSkyHorizonGlow * horizonBand * 0.16;

    float fogAmt = smoothstep(3.8, 15.5, distCenter);
    col = mix(col, skyMatch, fogAmt);

    finalColor = vec4(col, 1.0);
}
