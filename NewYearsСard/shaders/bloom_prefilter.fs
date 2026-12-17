#version 330

in vec2 fragTexCoord;

uniform sampler2D texture0;
uniform vec2 uTexelSize;
uniform float uThreshold;
uniform float uSoftKnee;

out vec4 finalColor;

vec3 SoftThreshold(vec3 col)
{
    float br = max(col.r, max(col.g, col.b));
    float knee = uThreshold * uSoftKnee + 1e-5;
    float soft = clamp(br - uThreshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee);
    float contrib = max(soft, br - uThreshold) / max(br, 1e-4);
    return col * max(contrib, 0.0);
}

void main()
{
    /* 4-tap anti-firefly Karis average downsample */
    vec2 d = uTexelSize * 0.5;
    vec3 c0 = texture(texture0, fragTexCoord + vec2(-d.x, -d.y)).rgb;
    vec3 c1 = texture(texture0, fragTexCoord + vec2( d.x, -d.y)).rgb;
    vec3 c2 = texture(texture0, fragTexCoord + vec2(-d.x,  d.y)).rgb;
    vec3 c3 = texture(texture0, fragTexCoord + vec2( d.x,  d.y)).rgb;

    vec3 s0 = SoftThreshold(c0);
    vec3 s1 = SoftThreshold(c1);
    vec3 s2 = SoftThreshold(c2);
    vec3 s3 = SoftThreshold(c3);

    float w0 = 1.0 / (1.0 + max(s0.r, max(s0.g, s0.b)));
    float w1 = 1.0 / (1.0 + max(s1.r, max(s1.g, s1.b)));
    float w2 = 1.0 / (1.0 + max(s2.r, max(s2.g, s2.b)));
    float w3 = 1.0 / (1.0 + max(s3.r, max(s3.g, s3.b)));

    vec3 avg = (s0 * w0 + s1 * w1 + s2 * w2 + s3 * w3) / max(w0 + w1 + w2 + w3, 1e-4);
    finalColor = vec4(avg, 1.0);
}
