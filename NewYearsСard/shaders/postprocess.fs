#version 330

in vec2 fragTexCoord;

uniform sampler2D texture0;      /* HDR scene */
uniform sampler2D uBloomHalf;
uniform sampler2D uBloomQuarter;
uniform sampler2D uBloomEighth;

uniform float uBloomIntensity;
uniform float uExposure;
uniform float uVignetteStrength;
uniform float uIntroFade;
uniform vec2 uResolution;

out vec4 finalColor;

vec3 ACESFilmicToneMap(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float InterleavedGradientNoise(vec2 p)
{
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(p, magic.xy)));
}

void main()
{
    vec3 hdrScene = texture(texture0, fragTexCoord).rgb;

    vec3 bHalf = texture(uBloomHalf, fragTexCoord).rgb;
    vec3 bQuarter = texture(uBloomQuarter, fragTexCoord).rgb;
    vec3 bEighth = texture(uBloomEighth, fragTexCoord).rgb;
    vec3 bloom = bHalf * 0.36 + bQuarter * 0.34 + bEighth * 0.30;

    vec3 hdr = hdrScene + bloom * uBloomIntensity;
    vec3 mapped = ACESFilmicToneMap(hdr * uExposure);

    /* Subtle cinematic vignette framing the midnight card */
    vec2 centered = (fragTexCoord - 0.5) * vec2(uResolution.x / max(uResolution.y, 1.0), 1.0);
    float r2 = dot(centered, centered);
    float vignette = 1.0 - smoothstep(0.28, 1.15, r2) * uVignetteStrength;
    mapped *= vignette;

    /* Gamma encode to sRGB + intro fade + tiny IGN anti-banding dither */
    vec3 srgb = pow(max(mapped, vec3(0.0)), vec3(1.0 / 2.2));
    srgb *= clamp(uIntroFade, 0.0, 1.0);

    float dither = (InterleavedGradientNoise(gl_FragCoord.xy) - 0.5) / 255.0;
    srgb = clamp(srgb + dither, 0.0, 1.0);

    finalColor = vec4(srgb, 1.0);
}
