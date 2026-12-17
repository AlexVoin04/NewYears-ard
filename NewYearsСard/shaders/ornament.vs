#version 330

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in mat4 instanceTransform;

uniform mat4 mvp;

out vec3 fragWorldPos;
out vec3 fragNormal;
out vec2 fragTexCoord;
out vec4 fragColor;
out float fragInstanceSeed;

float Hash13(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

void main()
{
    vec4 worldPos = instanceTransform * vec4(vertexPosition, 1.0);
    mat3 normalMat = transpose(inverse(mat3(instanceTransform)));

    fragWorldPos = worldPos.xyz;
    fragNormal = normalize(normalMat * vertexNormal);
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragInstanceSeed = Hash13(floor(instanceTransform[3].xyz * 120.0));

    gl_Position = mvp * worldPos;
}
