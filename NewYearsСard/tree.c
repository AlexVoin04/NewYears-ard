#include "tree.h"
#include "raymath.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAX_VERTICES_PER_MESH 64500

/* -------------------------------------------------------------------------- */
/* Deterministic RNG                                                          */
/* -------------------------------------------------------------------------- */
typedef struct RngState {
    unsigned int state;
} RngState;

static unsigned int RngNextU32(RngState *rng)
{
    unsigned int x = rng->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x ? x : 0x9E3779B9u;
    return rng->state;
}

static float RngRange(RngState *rng, float minVal, float maxVal)
{
    float u = (float)(RngNextU32(rng) & 0x00FFFFFFu) / (float)0x01000000u;
    return minVal + (maxVal - minVal) * u;
}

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

/* -------------------------------------------------------------------------- */
/* Dynamic Mesh Builder (allocates final arrays via raylib MemAlloc)          */
/* -------------------------------------------------------------------------- */
typedef struct MeshBuilder {
    float *vertices;
    float *normals;
    float *texcoords;
    unsigned char *colors;
    unsigned short *indices;
    int vertCount;
    int vertCap;
    int idxCount;
    int idxCap;
} MeshBuilder;

static void MbInit(MeshBuilder *mb, int vertCap, int idxCap)
{
    memset(mb, 0, sizeof(*mb));
    mb->vertCap = vertCap;
    mb->idxCap = idxCap;
    mb->vertices = (float *)MemAlloc((unsigned int)(vertCap * 3 * sizeof(float)));
    mb->normals = (float *)MemAlloc((unsigned int)(vertCap * 3 * sizeof(float)));
    mb->texcoords = (float *)MemAlloc((unsigned int)(vertCap * 2 * sizeof(float)));
    mb->colors = (unsigned char *)MemAlloc((unsigned int)(vertCap * 4 * sizeof(unsigned char)));
    mb->indices = (unsigned short *)MemAlloc((unsigned int)(idxCap * sizeof(unsigned short)));
}

static bool MbEnsureCapacity(MeshBuilder *mb, int addVerts, int addIndices)
{
    if (mb->vertCount + addVerts > MAX_VERTICES_PER_MESH) return false;

    if (mb->vertCount + addVerts > mb->vertCap)
    {
        int newCap = mb->vertCap * 2;
        if (newCap < mb->vertCount + addVerts) newCap = mb->vertCount + addVerts + 256;
        if (newCap > MAX_VERTICES_PER_MESH) newCap = MAX_VERTICES_PER_MESH;
        mb->vertices = (float *)MemRealloc(mb->vertices, (unsigned int)(newCap * 3 * sizeof(float)));
        mb->normals = (float *)MemRealloc(mb->normals, (unsigned int)(newCap * 3 * sizeof(float)));
        mb->texcoords = (float *)MemRealloc(mb->texcoords, (unsigned int)(newCap * 2 * sizeof(float)));
        mb->colors = (unsigned char *)MemRealloc(mb->colors, (unsigned int)(newCap * 4 * sizeof(unsigned char)));
        mb->vertCap = newCap;
    }

    if (mb->idxCount + addIndices > mb->idxCap)
    {
        int newCap = mb->idxCap * 2;
        if (newCap < mb->idxCount + addIndices) newCap = mb->idxCount + addIndices + 512;
        mb->indices = (unsigned short *)MemRealloc(mb->indices, (unsigned int)(newCap * sizeof(unsigned short)));
        mb->idxCap = newCap;
    }

    return true;
}

static int MbAddVertex(MeshBuilder *mb, Vector3 pos, Vector3 norm, Vector2 uv, Color col)
{
    int i = mb->vertCount++;
    mb->vertices[i * 3 + 0] = pos.x;
    mb->vertices[i * 3 + 1] = pos.y;
    mb->vertices[i * 3 + 2] = pos.z;

    mb->normals[i * 3 + 0] = norm.x;
    mb->normals[i * 3 + 1] = norm.y;
    mb->normals[i * 3 + 2] = norm.z;

    mb->texcoords[i * 2 + 0] = uv.x;
    mb->texcoords[i * 2 + 1] = uv.y;

    mb->colors[i * 4 + 0] = col.r;
    mb->colors[i * 4 + 1] = col.g;
    mb->colors[i * 4 + 2] = col.b;
    mb->colors[i * 4 + 3] = col.a;
    return i;
}

static void MbAddTri(MeshBuilder *mb, int a, int b, int c)
{
    mb->indices[mb->idxCount++] = (unsigned short)a;
    mb->indices[mb->idxCount++] = (unsigned short)b;
    mb->indices[mb->idxCount++] = (unsigned short)c;
}

static void MbAddFlatTri(MeshBuilder *mb, Vector3 p0, Vector3 p1, Vector3 p2, Vector2 uv0, Vector2 uv1, Vector2 uv2, Color col)
{
    if (!MbEnsureCapacity(mb, 3, 3)) return;
    Vector3 e1 = Vector3Subtract(p1, p0);
    Vector3 e2 = Vector3Subtract(p2, p0);
    Vector3 n = Vector3CrossProduct(e1, e2);
    float len = Vector3Length(n);
    n = (len > 1e-6f) ? Vector3Scale(n, 1.0f / len) : (Vector3){ 0.0f, 1.0f, 0.0f };

    int i0 = MbAddVertex(mb, p0, n, uv0, col);
    int i1 = MbAddVertex(mb, p1, n, uv1, col);
    int i2 = MbAddVertex(mb, p2, n, uv2, col);
    MbAddTri(mb, i0, i1, i2);
}

static Mesh MbBuildAndUpload(MeshBuilder *mb)
{
    Mesh mesh = { 0 };
    mesh.vertexCount = mb->vertCount;
    mesh.triangleCount = mb->idxCount / 3;
    mesh.vertices = mb->vertices;
    mesh.normals = mb->normals;
    mesh.texcoords = mb->texcoords;
    mesh.colors = mb->colors;
    mesh.indices = mb->indices;
    UploadMesh(&mesh, false);
    return mesh;
}

/* -------------------------------------------------------------------------- */
/* Tapered Cylinder Tube Along 3D Spine                                       */
/* -------------------------------------------------------------------------- */
static void AddTaperedTube(
    MeshBuilder *mb,
    const Vector3 *pts,
    const float *radii,
    int pointCount,
    int radialSegs,
    Color baseColor)
{
    if (pointCount < 2 || radialSegs < 3) return;
    int needVerts = pointCount * (radialSegs + 1);
    int needIdx = (pointCount - 1) * radialSegs * 6;
    if (!MbEnsureCapacity(mb, needVerts, needIdx)) return;

    int baseVert = mb->vertCount;
    Vector3 prevTangent = { 0, 1, 0 };
    Vector3 prevNormal = { 1, 0, 0 };

    for (int i = 0; i < pointCount; i++)
    {
        Vector3 tangent;
        if (i == 0) tangent = Vector3Subtract(pts[1], pts[0]);
        else if (i == pointCount - 1) tangent = Vector3Subtract(pts[i], pts[i - 1]);
        else tangent = Vector3Subtract(pts[i + 1], pts[i - 1]);

        float tLen = Vector3Length(tangent);
        tangent = (tLen > 1e-6f) ? Vector3Scale(tangent, 1.0f / tLen) : prevTangent;

        Vector3 refUp = (fabsf(tangent.y) < 0.92f) ? (Vector3){ 0.0f, 1.0f, 0.0f } : (Vector3){ 1.0f, 0.0f, 0.0f };
        Vector3 binormal = Vector3CrossProduct(tangent, refUp);
        if (Vector3Length(binormal) < 1e-5f) binormal = Vector3CrossProduct(tangent, prevNormal);
        binormal = Vector3Normalize(binormal);
        Vector3 normal = Vector3Normalize(Vector3CrossProduct(binormal, tangent));

        prevTangent = tangent;
        prevNormal = normal;

        float vCoord = (float)i / (float)(pointCount - 1);
        for (int s = 0; s <= radialSegs; s++)
        {
            float uCoord = (float)s / (float)radialSegs;
            float ang = uCoord * 2.0f * PI;
            float ca = cosf(ang);
            float sa = sinf(ang);

            Vector3 radialDir = Vector3Add(Vector3Scale(normal, ca), Vector3Scale(binormal, sa));
            Vector3 pos = Vector3Add(pts[i], Vector3Scale(radialDir, radii[i]));
            MbAddVertex(mb, pos, radialDir, (Vector2){ uCoord, vCoord }, baseColor);
        }
    }

    int stride = radialSegs + 1;
    for (int i = 0; i < pointCount - 1; i++)
    {
        for (int s = 0; s < radialSegs; s++)
        {
            int a = baseVert + i * stride + s;
            int b = baseVert + (i + 1) * stride + s;
            int c = baseVert + (i + 1) * stride + (s + 1);
            int d = baseVert + i * stride + (s + 1);
            MbAddTri(mb, a, b, c);
            MbAddTri(mb, a, c, d);
        }
    }
}

/* -------------------------------------------------------------------------- */
/* Pine Frond Cluster Geometry                                                */
/* -------------------------------------------------------------------------- */
static void AddFrondCluster(
    MeshBuilder *mb,
    Vector3 origin,
    Vector3 dir,
    Vector3 crownUpRef,
    float length,
    float width,
    float radialFrac,
    float heightFrac,
    float seedVal,
    float aoVal)
{
    /* 3 intersecting angled quads at 0, +52, -52 deg roll around branch axis */
    const float rollAngles[3] = { 0.0f, 0.90f, -0.90f };
    const float pitchOffsets[3] = { 0.16f, 0.24f, 0.24f };

    if (!MbEnsureCapacity(mb, 12, 12)) return;

    Vector3 fwd = Vector3Normalize(dir);
    Vector3 right = Vector3CrossProduct(fwd, crownUpRef);
    if (Vector3Length(right) < 1e-4f) right = Vector3CrossProduct(fwd, (Vector3){ 1.0f, 0.0f, 0.0f });
    right = Vector3Normalize(right);
    Vector3 up = Vector3Normalize(Vector3CrossProduct(right, fwd));

    /* Smooth volumetric foliage normal pointing outward + upward from tree center */
    Vector3 radialOut = (Vector3){ origin.x, 0.0f, origin.z };
    float radLen = Vector3Length(radialOut);
    radialOut = (radLen > 1e-4f) ? Vector3Scale(radialOut, 1.0f / radLen) : (Vector3){ 0.0f, 1.0f, 0.0f };
    Vector3 volumeNorm = Vector3Normalize(Vector3Add(Vector3Scale(radialOut, 0.72f), (Vector3){ 0.0f, 0.45f, 0.0f }));

    Color vertMeta = {
        (unsigned char)(Clamp01(radialFrac) * 255.0f),
        (unsigned char)(Clamp01(heightFrac) * 255.0f),
        (unsigned char)(Clamp01(seedVal) * 255.0f),
        (unsigned char)(Clamp01(aoVal) * 255.0f)
    };

    for (int q = 0; q < 3; q++)
    {
        float roll = rollAngles[q];
        float cr = cosf(roll);
        float sr = sinf(roll);

        Vector3 qRight = Vector3Add(Vector3Scale(right, cr), Vector3Scale(up, sr));
        Vector3 qUp = Vector3Subtract(Vector3Scale(up, cr), Vector3Scale(right, sr));
        Vector3 qFwd = Vector3Normalize(Vector3Add(fwd, Vector3Scale(qUp, pitchOffsets[q])));

        /* Subtle droop/arch at tip so sprays feel natural rather than stiff */
        Vector3 tip = Vector3Add(origin, Vector3Scale(qFwd, length));
        tip.y += length * 0.06f;

        Vector3 baseL = Vector3Subtract(origin, Vector3Scale(qRight, width * 0.48f));
        Vector3 baseR = Vector3Add(origin, Vector3Scale(qRight, width * 0.48f));
        Vector3 tipL = Vector3Subtract(tip, Vector3Scale(qRight, width * 0.56f));
        Vector3 tipR = Vector3Add(tip, Vector3Scale(qRight, width * 0.56f));

        Vector3 n = Vector3Normalize(Vector3Add(Vector3Scale(volumeNorm, 0.72f), Vector3Scale(qUp, 0.28f)));

        int v0 = MbAddVertex(mb, baseL, n, (Vector2){ 0.0f, 1.0f }, vertMeta);
        int v1 = MbAddVertex(mb, baseR, n, (Vector2){ 1.0f, 1.0f }, vertMeta);
        int v2 = MbAddVertex(mb, tipR, n, (Vector2){ 1.0f, 0.0f }, vertMeta);
        int v3 = MbAddVertex(mb, tipL, n, (Vector2){ 0.0f, 0.0f }, vertMeta);

        MbAddTri(mb, v0, v1, v2);
        MbAddTri(mb, v0, v2, v3);
    }
}

/* -------------------------------------------------------------------------- */
/* Procedural Ornament Meshes (with Top Brass Crown Cap)                      */
/* -------------------------------------------------------------------------- */
static void AddLatheProfile(
    MeshBuilder *mb,
    const float *profileR,
    const float *profileY,
    int profileCount,
    int slices,
    float ridgeFreq,
    float ridgeAmp,
    Color vertColor)
{
    int needVerts = profileCount * (slices + 1);
    int needIdx = (profileCount - 1) * slices * 6;
    if (!MbEnsureCapacity(mb, needVerts, needIdx)) return;

    int baseV = mb->vertCount;
    for (int i = 0; i < profileCount; i++)
    {
        float vCoord = (float)i / (float)(profileCount - 1);
        float dy = (i == 0) ? (profileY[1] - profileY[0])
                 : (i == profileCount - 1) ? (profileY[i] - profileY[i - 1])
                 : (profileY[i + 1] - profileY[i - 1]);
        float dr = (i == 0) ? (profileR[1] - profileR[0])
                 : (i == profileCount - 1) ? (profileR[i] - profileR[i - 1])
                 : (profileR[i + 1] - profileR[i - 1]);

        for (int s = 0; s <= slices; s++)
        {
            float uCoord = (float)s / (float)slices;
            float phi = uCoord * 2.0f * PI;
            float flute = 1.0f;
            if (ridgeFreq > 0.0f && profileR[i] > 0.02f)
            {
                float latFade = sinf(vCoord * PI);
                flute = 1.0f + ridgeAmp * latFade * cosf(phi * ridgeFreq);
            }

            float rad = profileR[i] * flute;
            float cp = cosf(phi);
            float sp = sinf(phi);

            Vector3 pos = { rad * cp, profileY[i], rad * sp };
            Vector3 norm = { dy * cp, -dr, dy * sp };
            float nLen = Vector3Length(norm);
            norm = (nLen > 1e-6f) ? Vector3Scale(norm, 1.0f / nLen)
                                  : ((profileY[i] >= 0.0f) ? (Vector3){ 0.0f, 1.0f, 0.0f } : (Vector3){ 0.0f, -1.0f, 0.0f });

            MbAddVertex(mb, pos, norm, (Vector2){ uCoord, vCoord }, vertColor);
        }
    }

    int stride = slices + 1;
    for (int i = 0; i < profileCount - 1; i++)
    {
        for (int s = 0; s < slices; s++)
        {
            int a = baseV + i * stride + s;
            int b = baseV + (i + 1) * stride + s;
            int c = baseV + (i + 1) * stride + (s + 1);
            int d = baseV + i * stride + (s + 1);
            MbAddTri(mb, a, c, b);
            MbAddTri(mb, a, d, c);
        }
    }
}

static void AddOrnamentCap(MeshBuilder *mb, float topY)
{
    /* Small brass collar + cap + ring at top of bauble */
    /* Vertex alpha < 128 marks cap brass material in ornament shader! */
    Color brassMeta = { 235, 200, 120, 64 };
    float rProf[5] = { 0.24f, 0.25f, 0.22f, 0.14f, 0.0f };
    float yProf[5] = { topY - 0.06f, topY + 0.06f, topY + 0.14f, topY + 0.18f, topY + 0.19f };
    AddLatheProfile(mb, rProf, yProf, 5, 16, 12.0f, 0.05f, brassMeta);

    /* Tiny hanging wire ring above cap */
    const int ringSegs = 12;
    const int tubeSegs = 6;
    float ringR = 0.09f;
    float tubeR = 0.018f;
    float ringCY = topY + 0.25f;

    int needV = (ringSegs + 1) * (tubeSegs + 1);
    int needI = ringSegs * tubeSegs * 6;
    if (!MbEnsureCapacity(mb, needV, needI)) return;

    int baseV = mb->vertCount;
    for (int i = 0; i <= ringSegs; i++)
    {
        float theta = ((float)i / (float)ringSegs) * 2.0f * PI;
        float ct = cosf(theta), st = sinf(theta);
        for (int j = 0; j <= tubeSegs; j++)
        {
            float psi = ((float)j / (float)tubeSegs) * 2.0f * PI;
            float cp = cosf(psi), sp = sinf(psi);

            float r = ringR + tubeR * cp;
            Vector3 pos = { r * ct, ringCY + r * st, tubeR * sp };
            Vector3 n = Vector3Normalize((Vector3){ cp * ct, cp * st, sp });
            MbAddVertex(mb, pos, n, (Vector2){ 0.5f, 0.5f }, brassMeta);
        }
    }

    int stride = tubeSegs + 1;
    for (int i = 0; i < ringSegs; i++)
    {
        for (int j = 0; j < tubeSegs; j++)
        {
            int a = baseV + i * stride + j;
            int b = baseV + (i + 1) * stride + j;
            int c = baseV + (i + 1) * stride + (j + 1);
            int d = baseV + i * stride + (j + 1);
            MbAddTri(mb, a, b, c);
            MbAddTri(mb, a, c, d);
        }
    }
}

static Mesh BuildSphereBaubleMesh(bool fluted)
{
    MeshBuilder mb;
    MbInit(&mb, 1024, 4096);

    const int rings = 18;
    float rProf[19];
    float yProf[19];
    for (int i = 0; i <= rings; i++)
    {
        float t = (float)i / (float)rings;
        float ang = -PI * 0.5f + t * PI;
        rProf[i] = cosf(ang);
        yProf[i] = sinf(ang);
    }

    Color bodyMeta = { 255, 255, 255, 255 };
    AddLatheProfile(&mb, rProf, yProf, rings + 1, fluted ? 32 : 24, fluted ? 16.0f : 0.0f, fluted ? 0.055f : 0.0f, bodyMeta);
    AddOrnamentCap(&mb, 0.98f);
    return MbBuildAndUpload(&mb);
}

static Mesh BuildFinialBaubleMesh(void)
{
    MeshBuilder mb;
    MbInit(&mb, 1024, 4096);

    /* Elegant onion/teardrop finial profile from bottom point y=-1.35 to cap y=+0.82 */
    const float rProf[13] = { 0.0f, 0.07f, 0.19f, 0.44f, 0.84f, 1.08f, 1.12f, 0.96f, 0.66f, 0.40f, 0.25f, 0.22f, 0.0f };
    const float yProf[13] = { -1.38f, -1.15f, -0.88f, -0.58f, -0.32f, -0.10f, 0.12f, 0.34f, 0.54f, 0.68f, 0.78f, 0.83f, 0.85f };

    Color bodyMeta = { 255, 255, 255, 255 };
    AddLatheProfile(&mb, rProf, yProf, 13, 28, 0.0f, 0.0f, bodyMeta);
    AddOrnamentCap(&mb, 0.82f);
    return MbBuildAndUpload(&mb);
}

/* -------------------------------------------------------------------------- */
/* Faceted 3D Sculpted Star Topper                                            */
/* -------------------------------------------------------------------------- */
static Mesh BuildStarTopperMesh(float outerR)
{
    MeshBuilder mb;
    MbInit(&mb, 512, 1024);

    float innerR = outerR * 0.39f;
    float depthZ = outerR * 0.25f;
    Color starGold = { 255, 232, 155, 255 };

    /* Primary 5-pointed faceted star */
    Vector3 centerFront = { 0.0f, 0.0f, depthZ };
    Vector3 centerBack = { 0.0f, 0.0f, -depthZ };
    Vector3 ring[10];

    for (int i = 0; i < 10; i++)
    {
        float ang = PI * 0.5f + (float)i * (PI / 5.0f);
        float r = (i % 2 == 0) ? outerR : innerR;
        if (i == 0) r *= 1.12f; /* Tall majestic top point */
        ring[i] = (Vector3){ cosf(ang) * r, sinf(ang) * r, 0.0f };
    }

    for (int i = 0; i < 10; i++)
    {
        int next = (i + 1) % 10;
        MbAddFlatTri(&mb, centerFront, ring[i], ring[next], (Vector2){ 0.5f, 0.5f }, (Vector2){ 1, 0 }, (Vector2){ 0, 1 }, starGold);
        MbAddFlatTri(&mb, centerBack, ring[next], ring[i], (Vector2){ 0.5f, 0.5f }, (Vector2){ 0, 1 }, (Vector2){ 1, 0 }, starGold);
    }

    /* Secondary delicate 5-ray starburst rotated 36 degrees for richness */
    float secOuter = outerR * 0.56f;
    float secInner = outerR * 0.24f;
    float secZ = depthZ * 0.62f;
    Vector3 secFront = { 0.0f, 0.0f, secZ };
    Vector3 secBack = { 0.0f, 0.0f, -secZ };
    Vector3 secRing[10];

    for (int i = 0; i < 10; i++)
    {
        float ang = PI * 0.5f + PI / 5.0f + (float)i * (PI / 5.0f);
        float r = (i % 2 == 0) ? secOuter : secInner;
        secRing[i] = (Vector3){ cosf(ang) * r, sinf(ang) * r, 0.0f };
    }

    for (int i = 0; i < 10; i++)
    {
        int next = (i + 1) % 10;
        MbAddFlatTri(&mb, secFront, secRing[i], secRing[next], (Vector2){ 0.5f, 0.5f }, (Vector2){ 1, 0 }, (Vector2){ 0, 1 }, starGold);
        MbAddFlatTri(&mb, secBack, secRing[next], secRing[i], (Vector2){ 0.5f, 0.5f }, (Vector2){ 0, 1 }, (Vector2){ 1, 0 }, starGold);
    }

    /* Slender golden mounting spire descending into treetop */
    Vector3 spirePts[4] = {
        { 0.0f, -outerR * 1.45f, 0.0f },
        { 0.0f, -outerR * 0.90f, 0.0f },
        { 0.0f, -outerR * 0.50f, 0.0f },
        { 0.0f, -outerR * 0.20f, 0.0f }
    };
    float spireR[4] = { 0.022f, 0.028f, 0.016f, 0.012f };
    AddTaperedTube(&mb, spirePts, spireR, 4, 12, starGold);

    return MbBuildAndUpload(&mb);
}

/* -------------------------------------------------------------------------- */
/* Crown Profile & Placement Candidates                                       */
/* -------------------------------------------------------------------------- */
float TreeEvalCrownRadius(const CardConfig *cfg, float h)
{
    h = Clamp01(h);
    float taper = powf(1.0f - h * 0.955f, 0.82f);
    float skirtBoost = 1.0f + 0.06f * expf(-h * 12.0f);
    return cfg->treeBaseRadius * taper * skirtBoost;
}

typedef struct OrnamentAnchor {
    Vector3 position;
    float radialFrac;
    float heightFrac;
    float yaw;
} OrnamentAnchor;

TreeScene TreeSceneBuild(const CardConfig *cfg)
{
    TreeScene scene = { 0 };
    scene.treeHeight = cfg->treeHeight;
    scene.treeBaseRadius = cfg->treeBaseRadius;
    scene.starPosition = (Vector3){ 0.0f, cfg->starHeightY, 0.0f };

    RngState rng = { cfg->randomSeed };

    MeshBuilder woodMb;
    MeshBuilder foliageMb;
    MbInit(&woodMb, 8192, 24576);
    MbInit(&foliageMb, 48000, 32768);

    /* 1. Build Central Trunk with subtle organic curvature */
    {
        const int trunkRings = 18;
        Vector3 trunkPts[18];
        float trunkRadii[18];
        for (int i = 0; i < trunkRings; i++)
        {
            float t = (float)i / (float)(trunkRings - 1);
            float y = cfg->treeBaseY + t * (cfg->treeHeight * 0.98f);
            float swayX = sinf(t * 4.5f) * 0.022f * (1.0f - t);
            float swayZ = cosf(t * 3.8f) * 0.018f * (1.0f - t);
            trunkPts[i] = (Vector3){ swayX, y, swayZ };
            trunkRadii[i] = 0.145f * (1.0f - t * 0.84f) + 0.012f;
        }
        AddTaperedTube(&woodMb, trunkPts, trunkRadii, trunkRings, 14, (Color){ 68, 44, 28, 255 });
    }

    /* Candidate anchors for ornaments and interior branch lights */
    const int maxAnchors = 2048;
    OrnamentAnchor *anchors = (OrnamentAnchor *)malloc((size_t)maxAnchors * sizeof(OrnamentAnchor));
    int anchorCount = 0;

    const int maxBranchLights = 1200;
    TreeLight *interiorCandidates = (TreeLight *)malloc((size_t)maxBranchLights * sizeof(TreeLight));
    int interiorCount = 0;

    /* 2. Build Tiered Spruce Boughs, Lateral Twigs, and Pine Fronds */
    const float lowestTierY = 0.44f;
    const float highestTierY = cfg->treeHeight - 0.14f;
    const float goldenAngle = 2.39996323f; /* ~137.508 deg */
    float tierPhase = 0.0f;

    for (int tier = 0; tier < cfg->treeTierCount; tier++)
    {
        float h = (float)tier / (float)(cfg->treeTierCount - 1);
        float tierY = lowestTierY + (highestTierY - lowestTierY) * powf(h, 0.96f);
        float envRadius = TreeEvalCrownRadius(cfg, h);

        int branchCount = (int)roundf(11.0f * (1.0f - h * 0.52f) + 0.5f);
        if (branchCount < 5) branchCount = 5;

        tierPhase += goldenAngle + RngRange(&rng, -0.25f, 0.25f);

        for (int b = 0; b < branchCount; b++)
        {
            float baseYaw = tierPhase + ((float)b / (float)branchCount) * 2.0f * PI + RngRange(&rng, -0.18f, 0.18f);
            float bLen = envRadius * RngRange(&rng, 0.88f, 1.12f);
            float yOffset = RngRange(&rng, -0.06f, 0.06f) * (1.0f - h * 0.6f);
            float startY = tierY + yOffset;

            Vector3 dirXZ = { cosf(baseYaw), 0.0f, sinf(baseYaw) };
            Vector3 sideXZ = { -dirXZ.z, 0.0f, dirXZ.x };

            /* Primary bough curve: lower boughs sweep cleanly above the snow then upturn at tip */
            float droopAmt = (0.14f * (1.0f - h) + 0.02f) * bLen;
            float liftAmt = (-0.03f + 0.44f * h) * bLen;

            const int segs = 6;
            Vector3 spine[6];
            float spineR[6];
            for (int s = 0; s < segs; s++)
            {
                float u = (float)s / (float)(segs - 1);
                float r = 0.03f + bLen * u;
                float curveY = startY
                             + liftAmt * u
                             - droopAmt * sinf(u * PI * 0.85f)
                             + 0.085f * bLen * u * u * u;
                if (curveY < 0.14f) curveY = 0.14f + 0.04f * u;
                float curveSide = sinf(u * 3.2f + (float)b) * 0.035f * bLen * u;
                spine[s] = (Vector3){
                    dirXZ.x * r + sideXZ.x * curveSide,
                    curveY,
                    dirXZ.z * r + sideXZ.z * curveSide
                };
                spineR[s] = (0.030f * (1.0f - h * 0.60f)) * (1.0f - u * 0.82f) + 0.004f;
            }
            AddTaperedTube(&woodMb, spine, spineR, segs, 6, (Color){ 48, 30, 18, 255 });

            /* Primary bough needle frond sprays (including inner trunk-concealing sprays) */
            int primaryFronds = (h < 0.72f) ? 8 : 5;
            for (int f = 0; f < primaryFronds; f++)
            {
                float fu = 0.12f + 0.88f * ((float)f / (float)(primaryFronds - 1));
                int idx = (int)(fu * (segs - 1));
                if (idx >= segs - 1) idx = segs - 2;
                float localT = fu * (segs - 1) - (float)idx;

                Vector3 pos = Vector3Lerp(spine[idx], spine[idx + 1], localT);
                Vector3 segDir = Vector3Subtract(spine[idx + 1], spine[idx]);
                float fLen = (0.38f - 0.16f * h) * (0.88f + 0.28f * (1.0f - fu)) * RngRange(&rng, 0.86f, 1.15f);
                float fWid = fLen * 0.86f;
                float ao = 0.24f + 0.76f * SmoothStep(0.10f, 0.92f, fu);

                AddFrondCluster(&foliageMb, pos, segDir, (Vector3){ 0, 1, 0 }, fLen, fWid, fu, h, RngRange(&rng, 0.0f, 1.0f), ao);

                /* Record interior branch lights on mid-depth boughs */
                if (fu > 0.35f && fu < 0.82f && interiorCount < maxBranchLights && RngRange(&rng, 0.0f, 1.0f) > 0.52f)
                {
                    TreeLight *tl = &interiorCandidates[interiorCount++];
                    tl->position = Vector3Add(pos, (Vector3){ 0.0f, 0.04f, 0.0f });
                    tl->heightFrac = h;
                    tl->isInterior = true;
                    tl->phase = RngRange(&rng, 0.0f, 2.0f * PI);
                    tl->twinkleSpeed = RngRange(&rng, 1.3f, 2.8f);
                    tl->radius = RngRange(&rng, 0.046f, 0.076f);
                    tl->color = (Color){ 255, (unsigned char)RngRange(&rng, 175.0f, 215.0f), (unsigned char)RngRange(&rng, 68.0f, 118.0f), 255 };
                }
            }

            /* Tip spray fanning slightly upward at the very end of the primary branch */
            Vector3 tipDir = Vector3Subtract(spine[segs - 1], spine[segs - 2]);
            AddFrondCluster(&foliageMb, spine[segs - 1], tipDir, (Vector3){ 0, 1, 0 },
                            0.28f - 0.10f * h, 0.23f - 0.07f * h, 1.0f, h, RngRange(&rng, 0.0f, 1.0f), 1.0f);

            /* Secondary lateral spruce twigs branching left & right off the primary bough */
            int lateralPairs = (bLen > 0.95f) ? 3 : ((bLen > 0.50f) ? 2 : 1);
            for (int lp = 0; lp < lateralPairs; lp++)
            {
                float attachU = 0.36f + 0.42f * ((float)lp / (float)(lateralPairs));
                int idx = (int)(attachU * (segs - 1));
                if (idx >= segs - 1) idx = segs - 2;
                float localT = attachU * (segs - 1) - (float)idx;
                Vector3 attachPos = Vector3Lerp(spine[idx], spine[idx + 1], localT);
                Vector3 mainDir = Vector3Normalize(Vector3Subtract(spine[idx + 1], spine[idx]));

                for (int sideSign = -1; sideSign <= 1; sideSign += 2)
                {
                    float splay = (float)sideSign * RngRange(&rng, 0.58f, 0.90f);
                    float cs = cosf(splay), ss = sinf(splay);
                    Vector3 twigDir = {
                        mainDir.x * cs - mainDir.z * ss,
                        mainDir.y + RngRange(&rng, -0.06f, 0.12f),
                        mainDir.x * ss + mainDir.z * cs
                    };
                    twigDir = Vector3Normalize(twigDir);

                    float twigLen = bLen * (0.42f - 0.14f * attachU) * RngRange(&rng, 0.80f, 1.15f);
                    if (twigLen < 0.14f) twigLen = 0.14f;

                    Vector3 twigPts[3] = {
                        attachPos,
                        Vector3Add(attachPos, Vector3Scale(twigDir, twigLen * 0.52f)),
                        Vector3Add(attachPos, Vector3Scale(twigDir, twigLen))
                    };
                    twigPts[1].y -= twigLen * 0.04f;
                    twigPts[2].y += twigLen * 0.03f;
                    float twigR[3] = { 0.015f, 0.010f, 0.004f };
                    AddTaperedTube(&woodMb, twigPts, twigR, 3, 5, (Color){ 64, 42, 26, 255 });

                    /* Lateral twig needle sprays */
                    float radialApprox = Clamp01(attachU + (twigLen / fmaxf(bLen, 0.2f)) * 0.45f);
                    float ao = 0.42f + 0.58f * radialApprox;
                    float sprayLen = (0.28f - 0.10f * h) * RngRange(&rng, 0.85f, 1.15f);

                    AddFrondCluster(&foliageMb, twigPts[0], twigDir, (Vector3){ 0, 1, 0 },
                                    sprayLen, sprayLen * 0.84f, radialApprox * 0.85f, h, RngRange(&rng, 0.0f, 1.0f), ao * 0.85f);
                    AddFrondCluster(&foliageMb, twigPts[1], twigDir, (Vector3){ 0, 1, 0 },
                                    sprayLen * 0.90f, sprayLen * 0.78f, radialApprox, h, RngRange(&rng, 0.0f, 1.0f), ao);

                    /* Save outer twig tip as ornament anchor */
                    if (anchorCount < maxAnchors && h > 0.04f && h < 0.91f)
                    {
                        OrnamentAnchor *anc = &anchors[anchorCount++];
                        anc->position = Vector3Lerp(twigPts[1], twigPts[2], RngRange(&rng, 0.35f, 0.85f));
                        anc->radialFrac = radialApprox;
                        anc->heightFrac = h;
                        anc->yaw = baseYaw + splay;
                    }
                }
            }

            /* Also add primary branch outer tip as ornament anchor */
            if (anchorCount < maxAnchors && h > 0.05f && h < 0.90f)
            {
                OrnamentAnchor *anc = &anchors[anchorCount++];
                anc->position = Vector3Lerp(spine[segs - 2], spine[segs - 1], 0.55f);
                anc->radialFrac = 0.94f;
                anc->heightFrac = h;
                anc->yaw = baseYaw;
            }
        }
    }

    /* 3. Apical Leader Shoot Cluster at Crown Peak (y = 4.45 .. 4.78) */
    for (int i = 0; i < 16; i++)
    {
        float t = (float)i / 15.0f;
        float ang = (float)i * goldenAngle;
        float r = 0.11f * (1.0f - t * 0.85f);
        float y = cfg->treeHeight - 0.25f + t * 0.32f;
        Vector3 pos = { cosf(ang) * r, y, sinf(ang) * r };
        Vector3 dir = Vector3Normalize((Vector3){ cosf(ang) * 0.55f, 0.85f, sinf(ang) * 0.55f });
        AddFrondCluster(&foliageMb, pos, dir, (Vector3){ 0, 1, 0 }, 0.17f * (1.0f - t * 0.45f), 0.14f * (1.0f - t * 0.40f), 0.95f, 0.98f, RngRange(&rng, 0.0f, 1.0f), 0.95f);
    }

    scene.trunkAndBranchesMesh = MbBuildAndUpload(&woodMb);
    scene.foliageMesh = MbBuildAndUpload(&foliageMb);

    /* 4. Build Ornament Meshes and Distribute Non-Intersecting Ornaments */
    Mesh sphereGlossMesh = BuildSphereBaubleMesh(false);
    Mesh sphereFlutedMesh = BuildSphereBaubleMesh(true);
    Mesh finialMesh = BuildFinialBaubleMesh();

    /* Allocate each group's mesh (note: ORNAMENT_GOLD_GLOSS, ORNAMENT_BURGUNDY_FILIGREE, ORNAMENT_CHAMPAGNE_PEARL share sphere topology, so we build distinct Mesh structs or share cleanly; building 3 small sphere meshes keeps UnloadMesh clean & simple!) */
    scene.ornamentGroups[ORNAMENT_GOLD_GLOSS].mesh = sphereGlossMesh;
    scene.ornamentGroups[ORNAMENT_GOLD_GLOSS].style = ORNAMENT_GOLD_GLOSS;

    scene.ornamentGroups[ORNAMENT_BURGUNDY_FILIGREE].mesh = BuildSphereBaubleMesh(false);
    scene.ornamentGroups[ORNAMENT_BURGUNDY_FILIGREE].style = ORNAMENT_BURGUNDY_FILIGREE;

    scene.ornamentGroups[ORNAMENT_CHAMPAGNE_PEARL].mesh = BuildSphereBaubleMesh(false);
    scene.ornamentGroups[ORNAMENT_CHAMPAGNE_PEARL].style = ORNAMENT_CHAMPAGNE_PEARL;

    scene.ornamentGroups[ORNAMENT_GOLD_QUILTED].mesh = sphereFlutedMesh;
    scene.ornamentGroups[ORNAMENT_GOLD_QUILTED].style = ORNAMENT_GOLD_QUILTED;

    scene.ornamentGroups[ORNAMENT_BURGUNDY_FINIAL].mesh = finialMesh;
    scene.ornamentGroups[ORNAMENT_BURGUNDY_FINIAL].style = ORNAMENT_BURGUNDY_FINIAL;

    /* Shuffle anchors via Fisher-Yates for balanced 360-degree ornament distribution */
    for (int i = anchorCount - 1; i > 0; i--)
    {
        int j = (int)(RngNextU32(&rng) % (unsigned int)(i + 1));
        OrnamentAnchor tmp = anchors[i];
        anchors[i] = anchors[j];
        anchors[j] = tmp;
    }

    typedef struct PlacedSphere {
        Vector3 center;
        float radius;
    } PlacedSphere;
    PlacedSphere *placed = (PlacedSphere *)malloc((size_t)(cfg->ornamentCount + 64) * sizeof(PlacedSphere));
    int placedCount = 0;
    int totalOrnaments = 0;

    for (int pass = 0; pass < 2; pass++)
    {
        int passTarget = (pass == 0) ? ((cfg->ornamentCount * 2) / 5) : cfg->ornamentCount;
        for (int a = 0; a < anchorCount && totalOrnaments < passTarget; a++)
        {
            const OrnamentAnchor *anc = &anchors[a];
            if (pass == 0 && anc->heightFrac < 0.46f) continue;

            float sizeByHeight = 1.0f - anc->heightFrac * 0.44f;
            float spacingPad = (anc->heightFrac > 0.46f) ? 0.045f : 0.075f;

            /* Decide whether to place a 3-sphere champagne/gold pearl cluster or a single hero bauble */
            float roll = RngRange(&rng, 0.0f, 1.0f);
            if (roll < 0.14f && totalOrnaments + 3 <= passTarget && anc->heightFrac < 0.78f)
            {
                float baseR = 0.062f * sizeByHeight;
                Vector3 cPos = { anc->position.x * 1.04f, anc->position.y - baseR * 1.15f, anc->position.z * 1.04f };

                bool overlaps = false;
                for (int p = 0; p < placedCount; p++)
                {
                    float minD = placed[p].radius + baseR * 2.0f + spacingPad;
                    if (Vector3DistanceSqr(cPos, placed[p].center) < minD * minD)
                    {
                        overlaps = true;
                        break;
                    }
                }
                if (overlaps) continue;

                OrnamentGroup *grp = &scene.ornamentGroups[ORNAMENT_CHAMPAGNE_PEARL];
                for (int k = 0; k < 3 && grp->count < TREE_MAX_ORNAMENT_PER_GROUP; k++)
                {
                    float subAng = anc->yaw + (float)k * (2.0f * PI / 3.0f);
                    float rSub = baseR * RngRange(&rng, 0.85f, 1.12f);
                    Vector3 subPos = {
                        cPos.x + cosf(subAng) * baseR * 1.15f,
                        cPos.y - (float)k * baseR * 0.48f,
                        cPos.z + sinf(subAng) * baseR * 1.15f
                    };
                    Matrix mat = MatrixMultiply(MatrixScale(rSub, rSub, rSub), MatrixTranslate(subPos.x, subPos.y, subPos.z));
                    grp->transforms[grp->count++] = mat;
                    totalOrnaments++;
                }
                placed[placedCount++] = (PlacedSphere){ cPos, baseR * 2.0f };
            }
            else
            {
                OrnamentStyle style;
                if (roll < 0.38f) style = ORNAMENT_GOLD_GLOSS;
                else if (roll < 0.62f) style = ORNAMENT_BURGUNDY_FILIGREE;
                else if (roll < 0.80f) style = ORNAMENT_GOLD_QUILTED;
                else if (roll < 0.92f) style = ORNAMENT_BURGUNDY_FINIAL;
                else style = ORNAMENT_CHAMPAGNE_PEARL;

                float radius = RngRange(&rng, 0.105f, 0.150f) * sizeByHeight;
                if (style == ORNAMENT_BURGUNDY_FINIAL) radius *= 0.92f;

                Vector3 pos = {
                    anc->position.x * 1.04f,
                    anc->position.y - radius * 1.12f,
                    anc->position.z * 1.04f
                };

                bool overlaps = false;
                for (int p = 0; p < placedCount; p++)
                {
                    float minD = placed[p].radius + radius + spacingPad;
                    if (Vector3DistanceSqr(pos, placed[p].center) < minD * minD)
                    {
                        overlaps = true;
                        break;
                    }
                }
                if (overlaps) continue;

                OrnamentGroup *grp = &scene.ornamentGroups[style];
                if (grp->count < TREE_MAX_ORNAMENT_PER_GROUP)
                {
                    Matrix mScale = MatrixScale(radius, radius, radius);
                    Matrix mRot = MatrixRotateY(RngRange(&rng, 0.0f, 2.0f * PI));
                    Matrix mTrans = MatrixTranslate(pos.x, pos.y, pos.z);
                    grp->transforms[grp->count++] = MatrixMultiply(MatrixMultiply(mScale, mRot), mTrans);
                    placed[placedCount++] = (PlacedSphere){ pos, radius };
                    totalOrnaments++;
                }
            }
        }
    }

    /* 5. Build 3D Star Topper */
    scene.starMesh = BuildStarTopperMesh(cfg->starRadius);

    /* 6. Build Spiral Fairy Lights + Interior Branch Lights */
    int targetInterior = cfg->branchLightCount;
    if (targetInterior > interiorCount) targetInterior = interiorCount;

    scene.lightCount = cfg->spiralLightCount + targetInterior;
    scene.lights = (TreeLight *)calloc((size_t)scene.lightCount, sizeof(TreeLight));

    for (int i = 0; i < cfg->spiralLightCount; i++)
    {
        float u = (float)i / (float)(cfg->spiralLightCount - 1);
        int strand = (i % 3 == 0) ? 1 : 0; /* Primary dense spiral + secondary counter-interlaced spiral */
        float turns = (strand == 0) ? cfg->spiralTurns : (cfg->spiralTurns - 0.8f);
        float angle = u * turns * 2.0f * PI + ((strand == 1) ? PI : 0.0f);
        float y = 0.34f + u * (cfg->treeHeight - 0.28f);
        float baseR = TreeEvalCrownRadius(cfg, u);
        float r = baseR * RngRange(&rng, 0.86f, 1.01f);

        TreeLight *tl = &scene.lights[i];
        tl->position = (Vector3){ cosf(angle) * r, y + sinf(u * 28.0f) * 0.03f, sinf(angle) * r };
        tl->heightFrac = u;
        tl->isInterior = false;
        tl->phase = RngRange(&rng, 0.0f, 2.0f * PI);
        tl->twinkleSpeed = RngRange(&rng, 1.6f, 3.6f);
        tl->radius = RngRange(&rng, 0.048f, 0.082f) * (1.0f - u * 0.25f);

        /* Warm amber-gold -> honey-champagne palette */
        float warmth = RngRange(&rng, 0.0f, 1.0f);
        tl->color = (Color){
            255,
            (unsigned char)(176.0f + warmth * 48.0f),
            (unsigned char)(66.0f + warmth * 68.0f),
            255
        };
    }

    /* Shuffle interior candidates and pick evenly */
    for (int i = interiorCount - 1; i > 0; i--)
    {
        int j = (int)(RngNextU32(&rng) % (unsigned int)(i + 1));
        TreeLight tmp = interiorCandidates[i];
        interiorCandidates[i] = interiorCandidates[j];
        interiorCandidates[j] = tmp;
    }

    for (int i = 0; i < targetInterior; i++)
    {
        scene.lights[cfg->spiralLightCount + i] = interiorCandidates[i];
    }

    /* 7. Build Champagne Spiral Stardust Ribbon Motes */
    scene.spiralMoteCount = cfg->spiralRibbonCount;
    scene.spiralMotes = (SpiralMote *)calloc((size_t)scene.spiralMoteCount, sizeof(SpiralMote));
    for (int i = 0; i < scene.spiralMoteCount; i++)
    {
        SpiralMote *m = &scene.spiralMotes[i];
        m->heightFrac = (float)i / (float)scene.spiralMoteCount;
        m->angleOffset = RngRange(&rng, -0.09f, 0.09f);
        m->radiusOffset = RngRange(&rng, 0.03f, 0.11f);
        m->size = RngRange(&rng, 0.020f, 0.048f);
        m->phase = RngRange(&rng, 0.0f, 2.0f * PI);
        m->speed = RngRange(&rng, 0.022f, 0.040f);
    }

    /* 8. Select 24 Representative Cluster Point Lights for Foliage & Ground Lighting */
    for (int c = 0; c < TREE_SHADER_LIGHT_COUNT; c++)
    {
        float h = ((float)c + 0.35f) / (float)TREE_SHADER_LIGHT_COUNT;
        float ang = h * cfg->spiralTurns * 2.0f * PI + ((c % 2) ? 1.8f : 0.0f);
        float r = TreeEvalCrownRadius(cfg, h) * ((c % 3 == 0) ? 0.65f : 0.96f);
        float y = 0.38f + h * (cfg->treeHeight - 0.45f);

        scene.clusterLights[c].position = (Vector3){ cosf(ang) * r, y, sinf(ang) * r };
        scene.clusterLights[c].phase = (float)c * 0.87f;
        scene.clusterLights[c].speed = 1.6f + (float)(c % 5) * 0.35f;
        scene.clusterLights[c].heightFrac = h;
        scene.clusterLights[c].baseIntensity = (c < 5) ? 1.35f : 1.0f;
    }

    free(anchors);
    free(interiorCandidates);
    free(placed);
    return scene;
}

void TreeComputeClusterUniforms(
    const TreeScene *tree,
    const CardConfig *cfg,
    float timeSec,
    Vector4 outLights[TREE_SHADER_LIGHT_COUNT])
{
    for (int i = 0; i < TREE_SHADER_LIGHT_COUNT; i++)
    {
        const TreeClusterLight *cl = &tree->clusterLights[i];
        float wave = SmoothStep(
            cfg->introTreeLightStart + cl->heightFrac * cfg->introTreeLightDuration - 0.45f,
            cfg->introTreeLightStart + cl->heightFrac * cfg->introTreeLightDuration + 0.35f,
            timeSec);
        float twinkle = 0.78f + 0.22f * sinf(timeSec * cl->speed + cl->phase);
        outLights[i] = (Vector4){
            cl->position.x,
            cl->position.y,
            cl->position.z,
            cl->baseIntensity * wave * twinkle
        };
    }
}

void TreeSceneUnload(TreeScene *tree)
{
    if (!tree) return;
    if (tree->trunkAndBranchesMesh.vaoId > 0) UnloadMesh(tree->trunkAndBranchesMesh);
    if (tree->foliageMesh.vaoId > 0) UnloadMesh(tree->foliageMesh);
    if (tree->starMesh.vaoId > 0) UnloadMesh(tree->starMesh);
    for (int i = 0; i < ORNAMENT_STYLE_COUNT; i++)
    {
        if (tree->ornamentGroups[i].mesh.vaoId > 0)
        {
            UnloadMesh(tree->ornamentGroups[i].mesh);
        }
    }
    free(tree->lights);
    free(tree->spiralMotes);
    memset(tree, 0, sizeof(*tree));
}
