#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform float uAlpha;

out vec4 finalColor;

void main()
{
    vec4 tex = texture(texture0, fragTexCoord);
    /* Subtle top-ivory to warm-champagne-gold gradient across the greeting script */
    vec3 topTint = vec3(1.00, 0.985, 0.93);
    vec3 botTint = vec3(0.98, 0.88, 0.62);
    vec3 grad = mix(botTint, topTint, clamp(fragTexCoord.y, 0.0, 1.0));
    finalColor = vec4(tex.rgb * grad * fragColor.rgb, tex.a * fragColor.a * uAlpha);
}
