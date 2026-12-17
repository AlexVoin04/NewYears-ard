#version 330

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexTangent; /* (halfSize, spinAngleRad, hdrBoost, bokehSoftness) */
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matView;

out vec2 fragTexCoord;
out vec4 fragColor;
out float fragHdrBoost;
out float fragBokehSoftness;
out float fragNearFade;

void main()
{
    float halfSize = vertexTangent.x;
    float spin = vertexTangent.y;
    fragHdrBoost = vertexTangent.z;
    fragBokehSoftness = vertexTangent.w;

    vec3 camRight = vec3(matView[0][0], matView[1][0], matView[2][0]);
    vec3 camUp    = vec3(matView[0][1], matView[1][1], matView[2][1]);

    vec2 local = (vertexTexCoord - 0.5) * 2.0;
    float cs = cos(spin);
    float sn = sin(spin);
    vec2 rot = vec2(local.x * cs - local.y * sn, local.x * sn + local.y * cs) * halfSize;

    vec3 worldPos = vertexPosition + camRight * rot.x + camUp * rot.y;

    /* Smoothly fade large foreground particles as they approach the camera near plane */
    vec4 viewCenter = matView * vec4(vertexPosition, 1.0);
    float viewDist = -viewCenter.z;
    fragNearFade = smoothstep(0.65, 1.65, viewDist);

    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(worldPos, 1.0);
}
