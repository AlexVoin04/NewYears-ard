#include "particles.h"
#include "environment.h"
#include "raymath.h"
#include "rlgl.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static unsigned int PRngNext(unsigned int *state)
{
    unsigned int x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x ? x : 0xA341316Cu;
    return *state;
}

static float PRngRange(unsigned int *state, float lo, float hi)
{
    float u = (float)(PRngNext(state) & 0x00FFFFFFu) / (float)0x01000000u;
    return lo + (hi - lo) * u;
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

static ParticleQuadBatch BatchCreate(int maxQuads)
{
    ParticleQuadBatch b = { 0 };
    b.maxQuads = maxQuads;
    if (b.maxQuads * 4 > 65000) b.maxQuads = 65000 / 4;

    int vCount = b.maxQuads * 4;
    int iCount = b.maxQuads * 6;

    b.mesh.vertexCount = vCount;
    b.mesh.triangleCount = b.maxQuads * 2;
    b.mesh.vertices = (float *)MemAlloc((unsigned int)(vCount * 3 * sizeof(float)));
    b.mesh.texcoords = (float *)MemAlloc((unsigned int)(vCount * 2 * sizeof(float)));
    b.mesh.tangents = (float *)MemAlloc((unsigned int)(vCount * 4 * sizeof(float)));
    b.mesh.colors = (unsigned char *)MemAlloc((unsigned int)(vCount * 4 * sizeof(unsigned char)));
    b.mesh.indices = (unsigned short *)MemAlloc((unsigned int)(iCount * sizeof(unsigned short)));

    memset(b.mesh.vertices, 0, (size_t)(vCount * 3 * sizeof(float)));
    memset(b.mesh.tangents, 0, (size_t)(vCount * 4 * sizeof(float)));
    memset(b.mesh.colors, 0, (size_t)(vCount * 4 * sizeof(unsigned char)));

    for (int q = 0; q < b.maxQuads; q++)
    {
        int v = q * 4;
        b.mesh.texcoords[(v + 0) * 2 + 0] = 0.0f; b.mesh.texcoords[(v + 0) * 2 + 1] = 0.0f;
        b.mesh.texcoords[(v + 1) * 2 + 0] = 1.0f; b.mesh.texcoords[(v + 1) * 2 + 1] = 0.0f;
        b.mesh.texcoords[(v + 2) * 2 + 0] = 1.0f; b.mesh.texcoords[(v + 2) * 2 + 1] = 1.0f;
        b.mesh.texcoords[(v + 3) * 2 + 0] = 0.0f; b.mesh.texcoords[(v + 3) * 2 + 1] = 1.0f;

        int i = q * 6;
        b.mesh.indices[i + 0] = (unsigned short)(v + 0);
        b.mesh.indices[i + 1] = (unsigned short)(v + 1);
        b.mesh.indices[i + 2] = (unsigned short)(v + 2);
        b.mesh.indices[i + 3] = (unsigned short)(v + 0);
        b.mesh.indices[i + 4] = (unsigned short)(v + 2);
        b.mesh.indices[i + 5] = (unsigned short)(v + 3);
    }

    UploadMesh(&b.mesh, true);

    b.posScratch = b.mesh.vertices;
    b.tangentScratch = b.mesh.tangents;
    b.colorScratch = b.mesh.colors;
    return b;
}

static void BatchPushQuad(
    ParticleQuadBatch *b,
    Vector3 pos,
    float halfSize,
    float spinRad,
    float hdrBoost,
    float bokehSoftness,
    Color col)
{
    if (b->activeQuads >= b->maxQuads) return;
    int v = b->activeQuads * 4;
    for (int c = 0; c < 4; c++)
    {
        int idx = v + c;
        b->posScratch[idx * 3 + 0] = pos.x;
        b->posScratch[idx * 3 + 1] = pos.y;
        b->posScratch[idx * 3 + 2] = pos.z;

        b->tangentScratch[idx * 4 + 0] = halfSize;
        b->tangentScratch[idx * 4 + 1] = spinRad;
        b->tangentScratch[idx * 4 + 2] = hdrBoost;
        b->tangentScratch[idx * 4 + 3] = bokehSoftness;

        b->colorScratch[idx * 4 + 0] = col.r;
        b->colorScratch[idx * 4 + 1] = col.g;
        b->colorScratch[idx * 4 + 2] = col.b;
        b->colorScratch[idx * 4 + 3] = col.a;
    }
    b->activeQuads++;
}

static void BatchUpload(ParticleQuadBatch *b)
{
    if (b->activeQuads <= 0)
    {
        b->mesh.triangleCount = 0;
        return;
    }
    int vCount = b->activeQuads * 4;
    UpdateMeshBuffer(b->mesh, RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION, b->posScratch, vCount * 3 * (int)sizeof(float), 0);
    UpdateMeshBuffer(b->mesh, RL_DEFAULT_SHADER_ATTRIB_LOCATION_TANGENT, b->tangentScratch, vCount * 4 * (int)sizeof(float), 0);
    UpdateMeshBuffer(b->mesh, RL_DEFAULT_SHADER_ATTRIB_LOCATION_COLOR, b->colorScratch, vCount * 4 * (int)sizeof(unsigned char), 0);
    b->mesh.triangleCount = b->activeQuads * 2;
}

static void BatchUnload(ParticleQuadBatch *b)
{
    if (b->mesh.vaoId > 0) UnloadMesh(b->mesh);
    memset(b, 0, sizeof(*b));
}

ParticleSystem ParticleSystemInit(const CardConfig *cfg)
{
    ParticleSystem ps = { 0 };
    unsigned int rng = cfg->randomSeed ^ 0x51F15EEDu;

    ps.snowCount = cfg->snowFarCount + cfg->snowMidCount + cfg->snowNearCount;
    ps.snow = (SnowParticle *)calloc((size_t)ps.snowCount, sizeof(SnowParticle));

    int idx = 0;
    /* Layer 0: Far background snow */
    for (int i = 0; i < cfg->snowFarCount; i++)
    {
        SnowParticle *p = &ps.snow[idx++];
        float r = sqrtf(PRngRange(&rng, 0.16f, 1.0f)) * cfg->snowOuterRadius;
        if (r < 5.5f) r = PRngRange(&rng, 5.5f, cfg->snowOuterRadius);
        float ang = PRngRange(&rng, 0.0f, 2.0f * PI);
        p->basePos = (Vector3){ cosf(ang) * r, PRngRange(&rng, 0.1f, cfg->snowMaxHeight), sinf(ang) * r };
        p->currentPos = p->basePos;
        p->layer = SNOW_LAYER_FAR;
        p->radius = PRngRange(&rng, 0.016f, 0.032f);
        p->fallSpeed = PRngRange(&rng, 0.36f, 0.62f);
        p->flutterFreq = PRngRange(&rng, 0.55f, 1.25f);
        p->flutterAmp = PRngRange(&rng, 0.08f, 0.22f);
        p->phase = PRngRange(&rng, 0.0f, 2.0f * PI);
        p->spinSpeed = PRngRange(&rng, -0.4f, 0.4f);
        p->baseAlpha = PRngRange(&rng, 0.28f, 0.56f);
    }

    /* Layer 1: Midground snow passing around & behind/in front of tree */
    for (int i = 0; i < cfg->snowMidCount; i++)
    {
        SnowParticle *p = &ps.snow[idx++];
        float r = PRngRange(&rng, 0.85f, 6.8f);
        float ang = PRngRange(&rng, 0.0f, 2.0f * PI);
        p->basePos = (Vector3){ cosf(ang) * r, PRngRange(&rng, 0.1f, cfg->snowMaxHeight), sinf(ang) * r };
        p->currentPos = p->basePos;
        p->layer = SNOW_LAYER_MID;
        p->radius = PRngRange(&rng, 0.022f, 0.048f);
        p->fallSpeed = PRngRange(&rng, 0.55f, 0.94f);
        p->flutterFreq = PRngRange(&rng, 0.80f, 1.75f);
        p->flutterAmp = PRngRange(&rng, 0.12f, 0.32f);
        p->phase = PRngRange(&rng, 0.0f, 2.0f * PI);
        p->spinSpeed = PRngRange(&rng, -0.7f, 0.7f);
        p->baseAlpha = PRngRange(&rng, 0.46f, 0.82f);
    }

    /* Layer 2: Large soft out-of-focus foreground bokeh snowflakes around orbital zone */
    for (int i = 0; i < cfg->snowNearCount; i++)
    {
        SnowParticle *p = &ps.snow[idx++];
        float r = PRngRange(&rng, 4.8f, 8.75f);
        float ang = PRngRange(&rng, 0.0f, 2.0f * PI);
        p->basePos = (Vector3){ cosf(ang) * r, PRngRange(&rng, 0.3f, 6.8f), sinf(ang) * r };
        p->currentPos = p->basePos;
        p->layer = SNOW_LAYER_NEAR_BOKEH;
        p->radius = PRngRange(&rng, 0.085f, 0.175f);
        p->fallSpeed = PRngRange(&rng, 0.72f, 1.22f);
        p->flutterFreq = PRngRange(&rng, 0.70f, 1.40f);
        p->flutterAmp = PRngRange(&rng, 0.18f, 0.42f);
        p->phase = PRngRange(&rng, 0.0f, 2.0f * PI);
        p->spinSpeed = PRngRange(&rng, -0.3f, 0.3f);
        p->baseAlpha = PRngRange(&rng, 0.07f, 0.18f);
    }

    /* Golden magical sparks floating gently around the tree */
    ps.sparkCount = cfg->magicSparkCount;
    ps.sparks = (MagicSpark *)calloc((size_t)ps.sparkCount, sizeof(MagicSpark));
    for (int i = 0; i < ps.sparkCount; i++)
    {
        MagicSpark *sp = &ps.sparks[i];
        float hNorm = PRngRange(&rng, 0.04f, 1.0f);
        float crownR = TreeEvalCrownRadius(cfg, hNorm);
        sp->radius = crownR + PRngRange(&rng, 0.14f, 1.35f);
        sp->angle = PRngRange(&rng, 0.0f, 2.0f * PI);
        sp->angularSpeed = PRngRange(&rng, 0.10f, 0.30f) * ((i % 2 == 0) ? 1.0f : -0.6f);
        sp->y = PRngRange(&rng, 0.15f, cfg->starHeightY + 0.35f);
        sp->riseSpeed = PRngRange(&rng, 0.08f, 0.24f);
        sp->size = PRngRange(&rng, 0.018f, 0.042f);
        sp->phase = PRngRange(&rng, 0.0f, 2.0f * PI);
        sp->twinkleSpeed = PRngRange(&rng, 1.8f, 4.2f);
        sp->bobAmp = PRngRange(&rng, 0.05f, 0.16f);
        sp->warmth = PRngRange(&rng, 0.0f, 1.0f);
    }

    /* Subtle crystalline sparkles resting on snowy terrain */
    ps.groundSparkleCount = cfg->groundSparkleCount;
    ps.groundSparkles = (GroundSparkle *)calloc((size_t)ps.groundSparkleCount, sizeof(GroundSparkle));
    for (int i = 0; i < ps.groundSparkleCount; i++)
    {
        GroundSparkle *gs = &ps.groundSparkles[i];
        float r = PRngRange(&rng, 0.75f, 8.2f);
        float ang = PRngRange(&rng, 0.0f, 2.0f * PI);
        float x = cosf(ang) * r;
        float z = sinf(ang) * r;
        gs->pos = (Vector3){ x, EnvironmentEvalSnowHeight(x, z) + 0.025f, z };
        gs->size = PRngRange(&rng, 0.038f, 0.082f);
        gs->phase = PRngRange(&rng, 0.0f, 2.0f * PI);
        gs->speed = PRngRange(&rng, 1.4f, 3.2f);
        gs->warmth = (r < 3.6f) ? PRngRange(&rng, 0.45f, 1.0f) : PRngRange(&rng, 0.0f, 0.45f);
    }

    ps.snowBatch = BatchCreate(ps.snowCount + 16);
    ps.softGlowBatch = BatchCreate(cfg->spiralRibbonCount + ps.sparkCount + ps.groundSparkleCount + 420);
    ps.flareBatch = BatchCreate(420);

    return ps;
}

void ParticleSystemUpdate(
    ParticleSystem *ps,
    const TreeScene *tree,
    const CardConfig *cfg,
    float dt,
    float elapsedSec)
{
    /* Clamp dt so window drag/focus pause never teleports particles */
    if (dt > 0.05f) dt = 0.05f;
    if (dt < 0.0f) dt = 0.0f;

    ps->snowBatch.activeQuads = 0;
    ps->softGlowBatch.activeQuads = 0;
    ps->flareBatch.activeQuads = 0;

    float globalLightIntensity = SmoothStep(cfg->introTreeLightStart, cfg->introTreeLightStart + 1.2f, elapsedSec);

    /* 1. Update and batch 3-layer Snowflakes */
    for (int i = 0; i < ps->snowCount; i++)
    {
        SnowParticle *p = &ps->snow[i];
        float windScale = (p->layer == SNOW_LAYER_FAR) ? 0.65f : ((p->layer == SNOW_LAYER_MID) ? 1.0f : 1.25f);

        p->basePos.y -= p->fallSpeed * dt;
        p->basePos.x += cfg->windVelocity.x * windScale * dt;
        p->basePos.z += cfg->windVelocity.z * windScale * dt;

        float maxH = (p->layer == SNOW_LAYER_NEAR_BOKEH) ? 6.8f : cfg->snowMaxHeight;
        if (p->basePos.y < -0.05f)
        {
            p->basePos.y += maxH;
        }

        float maxR = (p->layer == SNOW_LAYER_FAR) ? cfg->snowOuterRadius
                   : ((p->layer == SNOW_LAYER_MID) ? 6.9f : 8.85f);
        float minR = (p->layer == SNOW_LAYER_FAR) ? 5.2f
                   : ((p->layer == SNOW_LAYER_MID) ? 0.7f : 4.7f);

        float rSq = p->basePos.x * p->basePos.x + p->basePos.z * p->basePos.z;
        if (rSq > maxR * maxR)
        {
            /* Wrap smoothly across opposite side of cylindrical zone */
            p->basePos.x *= -0.92f;
            p->basePos.z *= -0.92f;
        }
        else if (rSq < minR * minR && rSq > 1e-5f)
        {
            float inv = minR / sqrtf(rSq);
            p->basePos.x *= inv;
            p->basePos.z *= inv;
        }

        float swayX = sinf(elapsedSec * p->flutterFreq + p->phase) * p->flutterAmp;
        float swayZ = cosf(elapsedSec * (p->flutterFreq * 0.83f) + p->phase * 1.37f) * p->flutterAmp;
        p->currentPos = (Vector3){ p->basePos.x + swayX, p->basePos.y, p->basePos.z + swayZ };

        /* Fade gracefully near top, ground, and outer cylindrical boundary */
        float yFade = SmoothStep(0.02f, 0.55f, p->currentPos.y)
                    * (1.0f - SmoothStep(maxH - 1.25f, maxH, p->currentPos.y));
        float distXZ = sqrtf(p->currentPos.x * p->currentPos.x + p->currentPos.z * p->currentPos.z);
        float rFade = 1.0f - SmoothStep(maxR * 0.84f, maxR, distXZ);
        float alpha = p->baseAlpha * yFade * rFade;

        /* Warm golden illumination for snowflakes passing close to the tree garlands */
        float warmGlow = 0.0f;
        if (p->currentPos.y > 0.1f && p->currentPos.y < cfg->starHeightY + 0.4f && distXZ < 2.9f)
        {
            float h = Clamp01((p->currentPos.y - 0.30f) / cfg->treeHeight);
            float crownR = TreeEvalCrownRadius(cfg, h);
            float dCrown = fabsf(distXZ - crownR);
            float reveal = SmoothStep(
                cfg->introTreeLightStart + h * cfg->introTreeLightDuration - 0.3f,
                cfg->introTreeLightStart + h * cfg->introTreeLightDuration + 0.4f,
                elapsedSec);
            warmGlow = (1.0f - SmoothStep(0.15f, 1.05f, dCrown)) * reveal;
        }

        /* Star apex warm illumination */
        float dStar = Vector3Distance(p->currentPos, tree->starPosition);
        if (dStar < 1.35f)
        {
            float starReveal = SmoothStep(cfg->introStarIgniteTime, cfg->introStarIgniteTime + 0.9f, elapsedSec);
            warmGlow = fmaxf(warmGlow, (1.0f - SmoothStep(0.1f, 1.35f, dStar)) * 0.9f * starReveal);
        }

        float cr = 0.74f + 0.26f * warmGlow;
        float cg = 0.84f + 0.04f * warmGlow;
        float cb = 0.98f - 0.38f * warmGlow;
        float hdr = 0.72f + 0.55f * warmGlow;
        float bokehSoftness = (p->layer == SNOW_LAYER_NEAR_BOKEH) ? 0.96f : ((p->layer == SNOW_LAYER_MID) ? 0.35f : 0.10f);

        Color col = {
            (unsigned char)(Clamp01(cr) * 255.0f),
            (unsigned char)(Clamp01(cg) * 255.0f),
            (unsigned char)(Clamp01(cb) * 255.0f),
            (unsigned char)(Clamp01(alpha) * 255.0f)
        };
        BatchPushQuad(&ps->snowBatch, p->currentPos, p->radius, elapsedSec * p->spinSpeed + p->phase, hdr, bokehSoftness, col);
    }
    BatchUpload(&ps->snowBatch);

    /* 2. Batch Fairy Lights (warm amber halo in softGlowBatch + crisp golden diffraction jewel in flareBatch) */
    for (int i = 0; i < tree->lightCount; i++)
    {
        const TreeLight *tl = &tree->lights[i];
        float wave = SmoothStep(
            cfg->introTreeLightStart + tl->heightFrac * cfg->introTreeLightDuration - 0.35f,
            cfg->introTreeLightStart + tl->heightFrac * cfg->introTreeLightDuration + 0.35f,
            elapsedSec);
        if (wave <= 0.005f) continue;

        float tw1 = 0.68f + 0.32f * sinf(elapsedSec * tl->twinkleSpeed + tl->phase);
        float tw2 = 0.88f + 0.12f * sinf(elapsedSec * tl->twinkleSpeed * 2.3f + tl->phase * 1.7f);
        float inten = wave * tw1 * tw2;

        /* Compact warm amber-gold halo around every fairy bulb */
        Color haloCol = {
            255,
            (unsigned char)(tl->color.g * 0.62f),
            (unsigned char)(tl->color.b * 0.28f),
            (unsigned char)(Clamp01(inten * 0.64f) * 255.0f)
        };
        BatchPushQuad(&ps->softGlowBatch, tl->position, tl->radius * (1.28f + 0.30f * tw1), 0.0f, 1.65f * inten, 0.0f, haloCol);

        /* Crisp jewel star-cross core flare */
        Color coreCol = {
            255,
            (unsigned char)(188.0f + 46.0f * tw1),
            (unsigned char)(72.0f + 68.0f * tw1),
            (unsigned char)(Clamp01(inten) * 255.0f)
        };
        float flareScale = tl->radius * (0.96f + 0.34f * tw1) * (tl->isInterior ? 0.86f : 1.12f);
        BatchPushQuad(&ps->flareBatch, tl->position, flareScale, tl->phase * 0.2f, (2.65f + 1.30f * tw1) * wave, 0.0f, coreCol);
    }

    /* 3. Star Topper Multi-Layer Pulsing Golden Diffraction Halo */
    {
        float starWave = SmoothStep(cfg->introStarIgniteTime - 0.15f, cfg->introStarIgniteTime + 0.85f, elapsedSec);
        if (starWave > 0.005f)
        {
            float pulse = 0.88f + 0.12f * sinf(elapsedSec * 2.1f) + 0.05f * sinf(elapsedSec * 4.7f + 0.8f);
            float igniteFlash = 1.0f + 0.55f * expf(-powf((elapsedSec - (cfg->introStarIgniteTime + 0.35f)) * 1.9f, 2.0f));
            float sInten = starWave * pulse * igniteFlash;

            Color starHalo = { 255, 174, 58, (unsigned char)(Clamp01(0.68f * starWave) * 255.0f) };
            BatchPushQuad(&ps->softGlowBatch, tree->starPosition, cfg->starRadius * 2.35f * pulse, 0.0f, 1.75f * sInten, 0.0f, starHalo);

            Color starCore = { 255, 224, 138, (unsigned char)(Clamp01(0.95f * starWave) * 255.0f) };
            BatchPushQuad(&ps->flareBatch, tree->starPosition, cfg->starRadius * 2.55f * pulse, elapsedSec * 0.06f, 3.05f * sInten, 0.0f, starCore);
        }
    }

    /* 4. Graceful Champagne Spiral Stardust Ribbon */
    for (int i = 0; i < tree->spiralMoteCount; i++)
    {
        const SpiralMote *m = &tree->spiralMotes[i];
        float h = fmodf(m->heightFrac + elapsedSec * m->speed, 1.0f);
        float reveal = SmoothStep(
            cfg->introTreeLightStart + h * cfg->introTreeLightDuration - 0.55f,
            cfg->introTreeLightStart + h * cfg->introTreeLightDuration + 0.25f,
            elapsedSec);
        if (reveal <= 0.005f) continue;

        float angle = h * cfg->spiralTurns * 2.0f * PI + m->angleOffset;
        float rad = TreeEvalCrownRadius(cfg, h) + m->radiusOffset + 0.04f * sinf(elapsedSec * 1.8f + m->phase);
        float y = 0.28f + h * (cfg->treeHeight - 0.05f);

        float endFade = SmoothStep(0.02f, 0.12f, h) * (1.0f - SmoothStep(0.90f, 1.0f, h));
        float twinkle = 0.45f + 0.55f * (0.5f + 0.5f * sinf(elapsedSec * 3.1f + m->phase));
        float alpha = reveal * endFade * twinkle * 0.78f;

        Color moteCol = { 255, 194, 78, (unsigned char)(Clamp01(alpha) * 255.0f) };
        Vector3 pos = { cosf(angle) * rad, y, sinf(angle) * rad };
        BatchPushQuad(&ps->softGlowBatch, pos, m->size, 0.0f, 2.05f * reveal * twinkle, 0.0f, moteCol);
    }

    /* 5. Floating Golden Magic Sparks */
    for (int i = 0; i < ps->sparkCount; i++)
    {
        MagicSpark *sp = &ps->sparks[i];
        sp->angle += sp->angularSpeed * dt;
        sp->y += sp->riseSpeed * dt;
        float maxY = cfg->starHeightY + 0.45f;
        if (sp->y > maxY) sp->y -= (maxY - 0.15f);

        float yFade = SmoothStep(0.15f, 0.65f, sp->y) * (1.0f - SmoothStep(maxY - 0.9f, maxY, sp->y));
        float twinkle = powf(0.5f + 0.5f * sinf(elapsedSec * sp->twinkleSpeed + sp->phase), 1.6f);
        float introSpark = SmoothStep(1.1f, 3.3f, elapsedSec);
        float alpha = yFade * (0.22f + 0.78f * twinkle) * introSpark;

        float bobR = sp->radius + sinf(elapsedSec * 1.1f + sp->phase) * sp->bobAmp;
        Vector3 pos = { cosf(sp->angle) * bobR, sp->y, sinf(sp->angle) * bobR };

        Color spCol = {
            255,
            (unsigned char)(176.0f + sp->warmth * 44.0f),
            (unsigned char)(64.0f + sp->warmth * 68.0f),
            (unsigned char)(Clamp01(alpha) * 255.0f)
        };
        BatchPushQuad(&ps->softGlowBatch, pos, sp->size * (0.8f + 0.45f * twinkle), 0.0f, (1.55f + 1.25f * twinkle) * introSpark, 0.0f, spCol);
    }

    /* 6. Ground Surface Crystalline & Golden Sparkles */
    for (int i = 0; i < ps->groundSparkleCount; i++)
    {
        const GroundSparkle *gs = &ps->groundSparkles[i];
        float glint = powf(0.5f + 0.5f * sinf(elapsedSec * gs->speed + gs->phase), 4.0f);
        float alpha = (0.12f + 0.88f * glint) * (0.45f + 0.55f * globalLightIntensity);
        if (alpha < 0.04f) continue;

        float r = 215.0f + 40.0f * gs->warmth;
        float g = 228.0f - 8.0f * gs->warmth;
        float b = 255.0f - 95.0f * gs->warmth;
        Color gsCol = {
            (unsigned char)r,
            (unsigned char)g,
            (unsigned char)b,
            (unsigned char)(Clamp01(alpha * 0.85f) * 255.0f)
        };
        BatchPushQuad(&ps->softGlowBatch, gs->pos, gs->size * (0.7f + 0.5f * glint), 0.0f, 1.55f * alpha, 0.0f, gsCol);
    }

    BatchUpload(&ps->softGlowBatch);
    BatchUpload(&ps->flareBatch);
}

void ParticleSystemDrawSnow(ParticleSystem *ps, Material snowMat)
{
    if (ps->snowBatch.activeQuads <= 0) return;
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ALPHA);
    DrawMesh(ps->snowBatch.mesh, snowMat, MatrixIdentity());
    EndBlendMode();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

void ParticleSystemDrawAdditive(ParticleSystem *ps, Material softGlowMat, Material flareMat)
{
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ADDITIVE);
    if (ps->softGlowBatch.activeQuads > 0)
    {
        DrawMesh(ps->softGlowBatch.mesh, softGlowMat, MatrixIdentity());
    }
    if (ps->flareBatch.activeQuads > 0)
    {
        DrawMesh(ps->flareBatch.mesh, flareMat, MatrixIdentity());
    }
    EndBlendMode();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

void ParticleSystemUnload(ParticleSystem *ps)
{
    if (!ps) return;
    BatchUnload(&ps->snowBatch);
    BatchUnload(&ps->softGlowBatch);
    BatchUnload(&ps->flareBatch);
    free(ps->snow);
    free(ps->sparks);
    free(ps->groundSparkles);
    memset(ps, 0, sizeof(*ps));
}
