#version 330

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform float uTime;
uniform int uIsFoliage;

out vec3 fragWorldPos;
out vec3 fragNormal;
out vec2 fragTexCoord;
out vec4 fragColor;

void main()
{
    vec3 pos = vertexPosition;

    /* Gentle organic winter breeze on outer foliage sprays */
    if (uIsFoliage == 1)
    {
        float radialFrac = vertexColor.r;
        float swayWeight = radialFrac * radialFrac;
        float wave1 = sin(uTime * 1.15 + pos.y * 1.45 + pos.x * 1.9 + pos.z * 1.6);
        float wave2 = cos(uTime * 0.82 + pos.y * 2.1 - pos.z * 1.7);
        pos.x += (wave1 * 0.016 + wave2 * 0.008) * swayWeight;
        pos.z += (wave2 * 0.014 - wave1 * 0.006) * swayWeight;
        pos.y += wave1 * 0.006 * swayWeight;
    }

    vec4 worldPos = matModel * vec4(pos, 1.0);
    fragWorldPos = worldPos.xyz;
    fragNormal = normalize(mat3(matModel) * vertexNormal);
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(pos, 1.0);
}
