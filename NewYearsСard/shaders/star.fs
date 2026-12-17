#version 330

in vec3 fragWorldPos;
in vec3 fragNormal;

uniform vec3 uViewPos;
uniform vec3 uChampagneColor;
uniform vec3 uWarmLightColor;
uniform float uStarIntensity;
uniform float uTime;

out vec4 finalColor;

void main()
{
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(uViewPos - fragWorldPos);
    float nDotV = max(dot(N, V), 0.0);

    vec3 keyDir = normalize(vec3(0.45, 0.75, 0.55));
    vec3 H = normalize(keyDir + V);
    float spec = pow(max(dot(N, H), 0.0), 56.0);
    float rim = pow(1.0 - nDotV, 2.2);
    float facetShade = 0.35 + 0.65 * max(dot(N, keyDir), 0.0);

    float pulse = 0.90 + 0.10 * sin(uTime * 2.1);
    vec3 goldFacet = mix(vec3(0.85, 0.52, 0.12), uChampagneColor, facetShade);
    vec3 emissive = mix(uWarmLightColor, vec3(1.0, 0.88, 0.55), 0.45 * nDotV) * (1.25 * uStarIntensity * pulse);

    vec3 col = goldFacet * 0.45 + emissive + vec3(1.0, 0.90, 0.62) * (spec * 1.45 + rim * 0.70) * uStarIntensity;
    finalColor = vec4(col, 1.0);
}
