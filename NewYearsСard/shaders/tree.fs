#version 330

in vec3 fragWorldPos;
in vec3 fragNormal;
in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform vec3 uViewPos;
uniform vec3 uFoliageDark;
uniform vec3 uFoliageMid;
uniform vec3 uFoliageTip;
uniform vec3 uWarmLightColor;
uniform vec3 uStarPos;
uniform float uStarIntensity;
uniform vec4 uClusterLights[24];
uniform int uIsFoliage;

out vec4 finalColor;

void main()
{
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(uViewPos - fragWorldPos);
    if (!gl_FrontFacing) N = mix(N, -N, 0.35);

    if (uIsFoliage == 0)
    {
        /* Deep dark warm-umber bark tucked in branch shadow */
        vec3 barkBase = vec3(0.018, 0.009, 0.005) * (0.85 + 0.3 * sin(fragWorldPos.y * 26.0 + fragTexCoord.x * 18.0));
        vec3 moonDir = normalize(vec3(-0.4, 0.8, -0.4));
        float amb = 0.22 + 0.32 * max(dot(N, moonDir), 0.0);
        vec3 col = barkBase * vec3(0.35, 0.48, 0.80) * amb;

        for (int i = 0; i < 24; i++)
        {
            vec3 lp = uClusterLights[i].xyz;
            float li = uClusterLights[i].w;
            if (li <= 0.001) continue;
            vec3 toL = lp - fragWorldPos;
            float d2 = dot(toL, toL) + 0.08;
            float atten = 1.0 / (1.0 + d2 * 4.5);
            col += barkBase * uWarmLightColor * li * atten * 0.90;
        }
        finalColor = vec4(col, 1.0);
        return;
    }

    vec4 tex = texture(texture0, fragTexCoord);
    if (tex.a < 0.34) discard;

    float radialFrac = fragColor.r;
    float heightFrac = fragColor.g;
    float seedVal = fragColor.b;
    float bakedAO = fragColor.a;

    /* Deep forest-emerald spruce palette with fine needle contrast */
    vec3 pineTint = mix(uFoliageDark, uFoliageMid, smoothstep(0.12, 0.74, radialFrac));
    pineTint = mix(pineTint, uFoliageTip, smoothstep(0.58, 1.0, radialFrac) * (0.52 + 0.48 * seedVal));
    vec3 albedo = pineTint * (0.45 + 1.25 * tex.rgb);

    /* Subtle silver-blue winter frost whisper on upper outer tips */
    float frostMask = smoothstep(0.42, 0.90, N.y) * smoothstep(0.66, 0.98, radialFrac) * smoothstep(0.40, 0.88, tex.g);
    albedo = mix(albedo, vec3(0.06, 0.10, 0.18), frostMask * 0.28);

    /* Cool midnight ambient + silhouette rim lighting against dark blue sky */
    vec3 moonDir = normalize(vec3(-0.38, 0.76, -0.52));
    float moonWrap = clamp(dot(N, moonDir) * 0.5 + 0.5, 0.0, 1.0);
    float skyFill = 0.5 + 0.5 * N.y;
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0) * (0.30 + 0.70 * radialFrac);

    vec3 ambient = albedo * (vec3(0.14, 0.26, 0.52) * skyFill * 0.42 + vec3(0.24, 0.40, 0.76) * moonWrap * 0.38);
    ambient += vec3(0.028, 0.075, 0.165) * rim * (0.28 + 0.45 * tex.g);
    ambient *= (0.20 + 0.80 * bakedAO);

    /* Warm golden illumination & subsurface needle glow from nearby fairy lights */
    vec3 warmContrib = vec3(0.0);
    for (int i = 0; i < 24; i++)
    {
        vec3 lp = uClusterLights[i].xyz;
        float li = uClusterLights[i].w;
        if (li <= 0.001) continue;

        vec3 toL = lp - fragWorldPos;
        float d2 = dot(toL, toL) + 0.04;
        float d = sqrt(d2);
        vec3 L = toL / d;

        float wrapDiff = clamp(dot(N, L) * 0.5 + 0.5, 0.0, 1.0);
        float scatter = pow(clamp(dot(-V, L), 0.0, 1.0), 2.2) * 0.55 + 0.45;
        float atten = 1.0 / (1.0 + d2 * 2.8 + d2 * d2 * 1.15);

        vec3 warmGlow = mix(albedo * 1.85, vec3(0.08, 0.055, 0.015), 0.32) * uWarmLightColor;
        warmContrib += warmGlow * (li * atten * (wrapDiff * 0.78 + scatter * 0.48));
    }

    /* Warm golden light spilling from the star topper onto apex boughs */
    vec3 toStar = uStarPos - fragWorldPos;
    float dStar2 = dot(toStar, toStar) + 0.08;
    float starAtten = (1.0 / (1.0 + dStar2 * 2.2)) * smoothstep(0.65, 1.0, heightFrac) * uStarIntensity;
    warmContrib += albedo * uWarmLightColor * starAtten * 1.65;

    vec3 col = ambient + warmContrib;
    finalColor = vec4(col, 1.0);
}
