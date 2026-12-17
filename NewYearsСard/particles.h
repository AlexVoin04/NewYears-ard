#ifndef CARD_PARTICLES_H
#define CARD_PARTICLES_H

#include "raylib.h"
#include "config.h"
#include "tree.h"

typedef struct ParticleQuadBatch {
    Mesh mesh;
    int maxQuads;
    int activeQuads;
    float *posScratch;     /* maxQuads * 4 * 3 */
    float *tangentScratch; /* maxQuads * 4 * 4 : (halfSize, spinRad, hdrBoost, softness) */
    unsigned char *colorScratch; /* maxQuads * 4 * 4 */
} ParticleQuadBatch;

typedef enum SnowLayer {
    SNOW_LAYER_FAR = 0,
    SNOW_LAYER_MID,
    SNOW_LAYER_NEAR_BOKEH
} SnowLayer;

typedef struct SnowParticle {
    Vector3 basePos;
    Vector3 currentPos;
    float radius;
    float fallSpeed;
    float flutterFreq;
    float flutterAmp;
    float phase;
    float spinSpeed;
    float baseAlpha;
    SnowLayer layer;
} SnowParticle;

typedef struct MagicSpark {
    float radius;
    float angle;
    float angularSpeed;
    float y;
    float riseSpeed;
    float size;
    float phase;
    float twinkleSpeed;
    float bobAmp;
    float warmth;
} MagicSpark;

typedef struct GroundSparkle {
    Vector3 pos;
    float size;
    float phase;
    float speed;
    float warmth;
} GroundSparkle;

typedef struct ParticleSystem {
    SnowParticle *snow;
    int snowCount;

    MagicSpark *sparks;
    int sparkCount;

    GroundSparkle *groundSparkles;
    int groundSparkleCount;

    ParticleQuadBatch snowBatch;
    ParticleQuadBatch softGlowBatch; /* magic sparks + spiral stardust + ground sparkles + bulb halos */
    ParticleQuadBatch flareBatch;    /* fairy light star-cross cores + main star topper flare */
} ParticleSystem;

/* Initializes all particle layers and dynamic GPU quad batches. */
ParticleSystem ParticleSystemInit(const CardConfig *cfg);

/* Advances particle simulations using dt (GetFrameTime) and builds GPU batch buffers. */
void ParticleSystemUpdate(
    ParticleSystem *ps,
    const TreeScene *tree,
    const CardConfig *cfg,
    float dt,
    float elapsedSec);

/* Draws snow batch (alpha) and additive glow/flare batches. */
void ParticleSystemDrawSnow(ParticleSystem *ps, Material snowMat);
void ParticleSystemDrawAdditive(ParticleSystem *ps, Material softGlowMat, Material flareMat);

/* Releases CPU arrays and GPU dynamic meshes. */
void ParticleSystemUnload(ParticleSystem *ps);

#endif /* CARD_PARTICLES_H */
