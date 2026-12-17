#include "environment.h"
#include "raymath.h"
#include <math.h>
#include <string.h>

static float Clamp01(float x)
{
    if (x < 0.0f) return 0.0f;
    if (x > 1.0f) return 1.0f;
    return x;
}

static float SmoothStep(float e0, float e1, float x)
{
    float t = Clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

float EnvironmentEvalSnowHeight(float x, float z)
{
    float r = sqrtf(x * x + z * z);

    /* Gently packed snow mound right under the trunk, flat clearing beneath outer skirt, soft drifts beyond */
    float centerMound = 0.045f * expf(-r * r * 2.5f);
    float driftMask = SmoothStep(1.45f, 3.6f, r) * (1.0f - SmoothStep(15.0f, 24.0f, r));

    float w1 = sinf(x * 0.42f + 0.7f) * cosf(z * 0.36f - 0.4f);
    float w2 = sinf(x * 0.85f - z * 0.65f + 1.3f) * 0.45f;
    float w3 = cosf(x * 1.65f + z * 1.35f - 0.8f) * 0.18f;
    float drift = (w1 + w2 + w3) * 0.14f + 0.07f;
    if (drift < -0.04f) drift = -0.04f;

    return centerMound + drift * driftMask;
}

static Mesh BuildSnowGroundMesh(float maxRadius)
{
    const int rings = 84;
    const int slices = 120;
    const int vertCount = (rings + 1) * (slices + 1);
    const int idxCount = rings * slices * 6;

    Mesh mesh = { 0 };
    mesh.vertexCount = vertCount;
    mesh.triangleCount = idxCount / 3;
    mesh.vertices = (float *)MemAlloc((unsigned int)(vertCount * 3 * sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(vertCount * 3 * sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(vertCount * 2 * sizeof(float)));
    mesh.indices = (unsigned short *)MemAlloc((unsigned int)(idxCount * sizeof(unsigned short)));

    int v = 0;
    for (int r = 0; r <= rings; r++)
    {
        float t = (float)r / (float)rings;
        /* Concentrate radial rings near tree & mid foreground for smooth snowdrift detail */
        float rad = maxRadius * powf(t, 1.55f);

        for (int s = 0; s <= slices; s++)
        {
            float u = (float)s / (float)slices;
            float phi = u * 2.0f * PI;
            float x = cosf(phi) * rad;
            float z = sinf(phi) * rad;
            float y = EnvironmentEvalSnowHeight(x, z);

            const float eps = 0.08f;
            float hx0 = EnvironmentEvalSnowHeight(x - eps, z);
            float hx1 = EnvironmentEvalSnowHeight(x + eps, z);
            float hz0 = EnvironmentEvalSnowHeight(x, z - eps);
            float hz1 = EnvironmentEvalSnowHeight(x, z + eps);
            Vector3 n = Vector3Normalize((Vector3){ hx0 - hx1, 2.0f * eps, hz0 - hz1 });

            mesh.vertices[v * 3 + 0] = x;
            mesh.vertices[v * 3 + 1] = y;
            mesh.vertices[v * 3 + 2] = z;

            mesh.normals[v * 3 + 0] = n.x;
            mesh.normals[v * 3 + 1] = n.y;
            mesh.normals[v * 3 + 2] = n.z;

            mesh.texcoords[v * 2 + 0] = x * 0.25f;
            mesh.texcoords[v * 2 + 1] = z * 0.25f;
            v++;
        }
    }

    int k = 0;
    int stride = slices + 1;
    for (int r = 0; r < rings; r++)
    {
        for (int s = 0; s < slices; s++)
        {
            int a = r * stride + s;
            int b = (r + 1) * stride + s;
            int c = (r + 1) * stride + (s + 1);
            int d = r * stride + (s + 1);

            mesh.indices[k++] = (unsigned short)a;
            mesh.indices[k++] = (unsigned short)c;
            mesh.indices[k++] = (unsigned short)b;

            mesh.indices[k++] = (unsigned short)a;
            mesh.indices[k++] = (unsigned short)d;
            mesh.indices[k++] = (unsigned short)c;
        }
    }

    UploadMesh(&mesh, false);
    return mesh;
}

static Mesh BuildSkyDomeMesh(float radius)
{
    const int rings = 24;
    const int slices = 36;
    const int vertCount = (rings + 1) * (slices + 1);
    const int idxCount = rings * slices * 6;

    Mesh mesh = { 0 };
    mesh.vertexCount = vertCount;
    mesh.triangleCount = idxCount / 3;
    mesh.vertices = (float *)MemAlloc((unsigned int)(vertCount * 3 * sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(vertCount * 3 * sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(vertCount * 2 * sizeof(float)));
    mesh.indices = (unsigned short *)MemAlloc((unsigned int)(idxCount * sizeof(unsigned short)));

    int v = 0;
    for (int r = 0; r <= rings; r++)
    {
        float vCoord = (float)r / (float)rings;
        float theta = vCoord * PI;
        float st = sinf(theta);
        float ct = cosf(theta);

        for (int s = 0; s <= slices; s++)
        {
            float uCoord = (float)s / (float)slices;
            float phi = uCoord * 2.0f * PI;
            Vector3 dir = { st * cosf(phi), ct, st * sinf(phi) };

            mesh.vertices[v * 3 + 0] = dir.x * radius;
            mesh.vertices[v * 3 + 1] = dir.y * radius;
            mesh.vertices[v * 3 + 2] = dir.z * radius;

            mesh.normals[v * 3 + 0] = -dir.x;
            mesh.normals[v * 3 + 1] = -dir.y;
            mesh.normals[v * 3 + 2] = -dir.z;

            mesh.texcoords[v * 2 + 0] = uCoord;
            mesh.texcoords[v * 2 + 1] = vCoord;
            v++;
        }
    }

    int k = 0;
    int stride = slices + 1;
    for (int r = 0; r < rings; r++)
    {
        for (int s = 0; s < slices; s++)
        {
            int a = r * stride + s;
            int b = (r + 1) * stride + s;
            int c = (r + 1) * stride + (s + 1);
            int d = r * stride + (s + 1);

            /* Inside-facing winding */
            mesh.indices[k++] = (unsigned short)a;
            mesh.indices[k++] = (unsigned short)b;
            mesh.indices[k++] = (unsigned short)c;

            mesh.indices[k++] = (unsigned short)a;
            mesh.indices[k++] = (unsigned short)c;
            mesh.indices[k++] = (unsigned short)d;
        }
    }

    UploadMesh(&mesh, false);
    return mesh;
}

CardEnvironment CardEnvironmentBuild(const CardConfig *cfg)
{
    (void)cfg;
    CardEnvironment env = { 0 };
    env.snowGroundMesh = BuildSnowGroundMesh(26.0f);
    env.skyDomeMesh = BuildSkyDomeMesh(48.0f);
    return env;
}

void CardEnvironmentUnload(CardEnvironment *env)
{
    if (!env) return;
    if (env->snowGroundMesh.vaoId > 0) UnloadMesh(env->snowGroundMesh);
    if (env->skyDomeMesh.vaoId > 0) UnloadMesh(env->skyDomeMesh);
    memset(env, 0, sizeof(*env));
}
