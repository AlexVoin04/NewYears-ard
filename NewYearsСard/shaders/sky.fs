#version 330

in vec3 fragWorldPos;

uniform vec3 uViewPos;
uniform vec3 uSkyZenith;
uniform vec3 uSkyMid;
uniform vec3 uSkyHorizonGlow;
uniform float uTime;

out vec4 finalColor;

float Hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main()
{
    vec3 dir = normalize(fragWorldPos - uViewPos);
    vec3 treeDir = normalize(vec3(0.0, 2.25, 0.0) - uViewPos);

    float up = clamp(dir.y, -0.3, 1.0);
    float horizonBand = exp(-abs(dir.y - 0.02) * 5.2);
    float zenithMix = smoothstep(-0.02, 0.56, max(up, 0.0));

    vec3 col = mix(uSkyMid, uSkyZenith, zenithMix);

    /* Deep midnight-sapphire atmospheric aura centered softly behind the tree */
    float behindTree = max(dot(dir, treeDir), 0.0);
    float aura = pow(behindTree, 6.5) * (0.50 + 0.50 * horizonBand);
    col += uSkyHorizonGlow * aura * 0.95;
    col += uSkyHorizonGlow * horizonBand * 0.16;

    /* Subtle distant winter bokeh & tiny star glints in upper midnight sky */
    float lon = atan(dir.z, dir.x);
    float lat = asin(clamp(dir.y, -0.99, 0.99));
    if (lat > -0.02 && lat < 0.65)
    {
        vec2 gridUv = vec2(lon * 5.8, lat * 10.0);
        vec2 cell = floor(gridUv);
        vec2 f = fract(gridUv) - 0.5;
        float rnd = Hash12(cell);
        if (rnd > 0.76)
        {
            vec2 offset = vec2(Hash12(cell + 17.3) - 0.5, Hash12(cell + 41.7) - 0.5) * 0.45;
            float d = length(f - offset);
            float rad = 0.04 + 0.09 * Hash12(cell + 9.1);
            float bokeh = smoothstep(rad, rad * 0.25, d);
            float tw = 0.50 + 0.50 * sin(uTime * (0.7 + rnd * 1.4) + rnd * 25.0);
            float warmPick = step(0.84, rnd);
            vec3 bCol = mix(vec3(0.18, 0.40, 0.85), vec3(0.95, 0.68, 0.28), warmPick);
            float fade = smoothstep(0.0, 0.18, lat) * (1.0 - smoothstep(0.45, 0.65, lat));
            col += bCol * bokeh * tw * fade * 0.022;
        }
    }

    finalColor = vec4(col, 1.0);
}
