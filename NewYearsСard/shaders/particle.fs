#version 330

in vec2 fragTexCoord;
in vec4 fragColor;
in float fragHdrBoost;
in float fragBokehSoftness;
in float fragNearFade;

uniform sampler2D texture0;
uniform int uIsAdditive;

out vec4 finalColor;

void main()
{
    vec4 tex = texture(texture0, fragTexCoord);
    vec2 p = fragTexCoord * 2.0 - 1.0;
    float r = length(p);

    if (uIsAdditive == 1)
    {
        vec3 rgb = fragColor.rgb * tex.rgb * fragColor.a * fragHdrBoost * fragNearFade;
        float energy = max(rgb.r, max(rgb.g, rgb.b));
        if (energy < 0.002) discard;
        finalColor = vec4(rgb, 1.0);
        return;
    }

    /* Smooth bokeh feathering for near-camera snowflakes */
    float softFalloff = 1.0 - smoothstep(0.25, 0.98, r);
    float alphaTex = mix(tex.a, softFalloff * (0.65 + 0.35 * tex.a), fragBokehSoftness);
    float alpha = fragColor.a * alphaTex * fragNearFade;
    if (alpha < 0.003) discard;

    finalColor = vec4(fragColor.rgb * fragHdrBoost, alpha);
}
