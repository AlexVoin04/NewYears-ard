#version 330

in vec3 fragWorldPos;
in vec3 fragNormal;
in vec2 fragTexCoord;
in vec4 fragColor;
in float fragInstanceSeed;

uniform vec3 uViewPos;
uniform vec3 uChampagneColor;
uniform vec3 uBurgundyColor;
uniform vec3 uWarmLightColor;
uniform vec4 uClusterLights[24];
uniform int uStyle; /* 0=gold, 1=burgundy filigree, 2=champagne pearl, 3=gold quilted, 4=burgundy finial */

out vec4 finalColor;

float Hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 EvalNightEnv(vec3 R, float roughness, float lightActivity)
{
    float up = clamp(R.y, -1.0, 1.0);
    vec3 sky = mix(vec3(0.012, 0.032, 0.095), vec3(0.003, 0.008, 0.028), smoothstep(0.0, 0.8, max(up, 0.0)));
    vec3 snowBounce = vec3(0.028, 0.055, 0.125);
    vec3 env = mix(snowBounce, sky, smoothstep(-0.22, 0.25, up));

    /* Broad warm ambient golden garland reflection band around the horizon/mid-elevation */
    float midBand = exp(-abs(R.y) * 2.6);
    env += uWarmLightColor * (midBand * 0.18 * lightActivity);

    /* Analytic warm golden fairy-light bokeh dots in the reflection environment */
    float phi = atan(R.z, R.x);
    float theta = asin(clamp(R.y, -0.99, 0.99));
    vec2 cellUv = vec2(phi * 4.5, theta * 4.5);
    vec2 id = floor(cellUv);
    vec2 gv = fract(cellUv) - 0.5;
    float r = Hash12(id);
    if (r > 0.44)
    {
        vec2 off = vec2(Hash12(id + 3.1), Hash12(id + 7.7)) - 0.5;
        float d = length(gv - off * 0.45);
        float spotRad = 0.12 + roughness * 0.22;
        float spot = smoothstep(spotRad, spotRad * 0.12, d);
        env += uWarmLightColor * spot * (1.55 - roughness * 0.6) * lightActivity;
    }

    return env;
}

void main()
{
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(uViewPos - fragWorldPos);
    float lightActivity = clamp(uClusterLights[4].w + uClusterLights[12].w, 0.0, 1.5);

    /* Vertex alpha < 0.5 denotes the top metallic brass crown cap & hanging ring */
    bool isBrassCap = (fragColor.a < 0.5);

    vec3 baseColor = uChampagneColor;
    float metallic = 0.88;
    float roughness = 0.22;
    float clearcoat = 0.45;
    float sparkle = 0.0;

    if (isBrassCap)
    {
        baseColor = vec3(0.76, 0.58, 0.24);
        metallic = 0.92;
        roughness = 0.28;
        clearcoat = 0.20;
    }
    else
    {
        float u = fragTexCoord.x;
        float v = fragTexCoord.y;

        if (uStyle == 0) /* Classic Glossy 24k Gold */
        {
            baseColor = mix(vec3(0.92, 0.66, 0.18), uChampagneColor, 0.35 + 0.35 * fragInstanceSeed);
            metallic = 0.72;
            roughness = 0.22;
            clearcoat = 0.70;
            float gCell = Hash12(floor(vec2(u * 120.0, v * 65.0)));
            if (gCell > 0.94) sparkle = 0.65;
        }
        else if (uStyle == 1) /* Burgundy Glass with Gold Filigree Stripes */
        {
            baseColor = mix(uBurgundyColor, vec3(0.46, 0.03, 0.07), fragInstanceSeed * 0.5);
            metallic = 0.15;
            roughness = 0.11;
            clearcoat = 0.95;

            /* Vertical gold beaded stripes like classic glass ornaments */
            float stripeWave = cos(u * 16.0 * 6.2831853);
            float stripeMask = smoothstep(0.90, 0.985, stripeWave) * smoothstep(0.08, 0.22, v) * smoothstep(0.92, 0.78, v);
            float collarBand = smoothstep(0.86, 0.92, v) * (1.0 - smoothstep(0.93, 0.98, v));
            float goldMask = clamp(stripeMask + collarBand * 0.75, 0.0, 1.0);
            baseColor = mix(baseColor, vec3(0.92, 0.72, 0.30), goldMask);
            metallic = mix(metallic, 0.88, goldMask);
            sparkle = goldMask * 0.75;
        }
        else if (uStyle == 2) /* Satin Champagne Pearl & Silver Cluster */
        {
            vec3 silverTone = vec3(0.76, 0.80, 0.88);
            vec3 warmPearl = vec3(0.92, 0.83, 0.68);
            baseColor = mix(warmPearl, silverTone, step(0.55, fragInstanceSeed));
            metallic = 0.52;
            roughness = 0.26;
            clearcoat = 0.55;
        }
        else if (uStyle == 3) /* Diamond-Quilted Textured Gold */
        {
            float d1 = sin((u * 14.0 + v * 7.0) * 6.2831853);
            float d2 = sin((u * 14.0 - v * 7.0) * 6.2831853);
            float diamondRidge = smoothstep(0.75, 0.97, abs(d1 * d2));
            /* Subtle procedural normal perturbation for embossed quilted look */
            vec3 tangent = normalize(cross(vec3(0.0, 1.0, 0.001), N));
            vec3 bitan = cross(N, tangent);
            N = normalize(N + (tangent * d1 + bitan * d2) * 0.16);

            baseColor = mix(vec3(0.86, 0.58, 0.15), vec3(1.0, 0.86, 0.44), diamondRidge * 0.70);
            metallic = 0.68;
            roughness = mix(0.32, 0.18, diamondRidge);
            clearcoat = 0.55;
            sparkle = diamondRidge * 0.55;
        }
        else /* 4: Glossy Burgundy Finial / Teardrop */
        {
            baseColor = vec3(0.32, 0.018, 0.045);
            metallic = 0.12;
            roughness = 0.09;
            clearcoat = 1.0;

            float crownFiligree = smoothstep(0.62, 0.88, v) * smoothstep(0.78, 0.96, cos(u * 18.0 * 6.2831853));
            baseColor = mix(baseColor, vec3(0.92, 0.75, 0.34), crownFiligree * 0.85);
            metallic = mix(metallic, 0.85, crownFiligree);
            sparkle = crownFiligree * 0.7;
        }
    }

    vec3 R = reflect(-V, N);
    float nDotV = max(dot(N, V), 0.0);
    vec3 F0 = mix(vec3(0.04), baseColor, metallic);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - nDotV, 5.0);

    /* Cool midnight ambient + environment reflection */
    vec3 envRefl = EvalNightEnv(R, roughness, max(lightActivity, 0.25));
    vec3 moonDir = normalize(vec3(-0.38, 0.78, -0.50));
    float moonDiff = max(dot(N, moonDir), 0.0);
    vec3 Hmoon = normalize(moonDir + V);
    float moonSpec = pow(max(dot(N, Hmoon), 0.0), mix(96.0, 18.0, roughness));

    vec3 diffContrib = baseColor * (1.0 - metallic) * (vec3(0.06, 0.10, 0.22) * 0.42 + vec3(0.16, 0.26, 0.48) * moonDiff * 0.48);
    vec3 specContrib = envRefl * mix(F, vec3(1.0), clearcoat * pow(1.0 - nDotV, 4.0) * 0.72)
                     + vec3(0.45, 0.62, 0.95) * moonSpec * 0.30 * F;

    /* Direct warm specular & diffuse illumination from nearby tree fairy lights */
    for (int i = 0; i < 24; i++)
    {
        vec3 lp = uClusterLights[i].xyz;
        float li = uClusterLights[i].w;
        if (li <= 0.001) continue;

        vec3 toL = lp - fragWorldPos;
        float d2 = dot(toL, toL) + 0.05;
        vec3 L = toL / sqrt(d2);
        vec3 H = normalize(L + V);

        float atten = 1.0 / (1.0 + d2 * 1.9 + d2 * d2 * 0.55);
        float diff = max(dot(N, L), 0.0) * 0.75 + 0.25;
        float specPow = mix(92.0, 18.0, roughness);
        float spec = pow(max(dot(N, H), 0.0), specPow);

        diffContrib += baseColor * mix(1.0 - metallic, 0.48, metallic) * uWarmLightColor * (diff * li * atten * 0.85);
        specContrib += mix(F, vec3(1.0), clearcoat * 0.55) * uWarmLightColor * (spec * li * atten * 2.15);
    }

    vec3 col = diffContrib + specContrib;
    if (sparkle > 0.01)
    {
        float glint = pow(max(dot(N, normalize(V + vec3(0.2, 0.7, 0.3))), 0.0), 16.0);
        col += uWarmLightColor * sparkle * (0.25 + 1.4 * glint) * max(lightActivity, 0.2);
    }

    finalColor = vec4(col, 1.0);
}
