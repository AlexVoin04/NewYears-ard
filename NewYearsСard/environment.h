#ifndef CARD_ENVIRONMENT_H
#define CARD_ENVIRONMENT_H

#include "raylib.h"
#include "config.h"

typedef struct CardEnvironment {
    Mesh snowGroundMesh;
    Mesh skyDomeMesh;
} CardEnvironment;

/* Builds procedural snowy terrain with soft drifts and the midnight sky dome. */
CardEnvironment CardEnvironmentBuild(const CardConfig *cfg);

/* Evaluates ground snow surface height at world (x, z). */
float EnvironmentEvalSnowHeight(float x, float z);

/* Unloads environment meshes. */
void CardEnvironmentUnload(CardEnvironment *env);

#endif /* CARD_ENVIRONMENT_H */
