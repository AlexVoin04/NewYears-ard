#ifndef CARD_TREE_H
#define CARD_TREE_H

#include "raylib.h"
#include "config.h"

#define TREE_SHADER_LIGHT_COUNT 24
#define TREE_MAX_ORNAMENT_PER_GROUP 96

typedef enum OrnamentStyle {
    ORNAMENT_GOLD_GLOSS = 0,
    ORNAMENT_BURGUNDY_FILIGREE,
    ORNAMENT_CHAMPAGNE_PEARL,
    ORNAMENT_GOLD_QUILTED,
    ORNAMENT_BURGUNDY_FINIAL,
    ORNAMENT_STYLE_COUNT
} OrnamentStyle;

typedef struct OrnamentGroup {
    Mesh mesh;
    Matrix transforms[TREE_MAX_ORNAMENT_PER_GROUP];
    int count;
    OrnamentStyle style;
} OrnamentGroup;

typedef struct TreeLight {
    Vector3 position;
    Color color;
    float radius;
    float phase;
    float twinkleSpeed;
    float heightFrac;
    bool isInterior;
} TreeLight;

typedef struct SpiralMote {
    float heightFrac;
    float angleOffset;
    float radiusOffset;
    float size;
    float phase;
    float speed;
} SpiralMote;

typedef struct TreeClusterLight {
    Vector3 position;
    float phase;
    float speed;
    float heightFrac;
    float baseIntensity;
} TreeClusterLight;

typedef struct TreeScene {
    Mesh trunkAndBranchesMesh;
    Mesh foliageMesh;
    Mesh starMesh;
    OrnamentGroup ornamentGroups[ORNAMENT_STYLE_COUNT];

    TreeLight *lights;
    int lightCount;

    SpiralMote *spiralMotes;
    int spiralMoteCount;

    TreeClusterLight clusterLights[TREE_SHADER_LIGHT_COUNT];

    Vector3 starPosition;
    float treeHeight;
    float treeBaseRadius;
} TreeScene;

/* Generates the complete procedural 3D Christmas tree, ornaments, lights, and star. */
TreeScene TreeSceneBuild(const CardConfig *cfg);

/* Evaluates the tree crown outer radius at normalized height h in [0, 1]. */
float TreeEvalCrownRadius(const CardConfig *cfg, float h);

/* Updates cluster light animated intensities for GPU shaders based on elapsed time. */
void TreeComputeClusterUniforms(
    const TreeScene *tree,
    const CardConfig *cfg,
    float timeSec,
    Vector4 outLights[TREE_SHADER_LIGHT_COUNT]);

/* Releases all meshes and dynamic buffers owned by TreeScene. */
void TreeSceneUnload(TreeScene *tree);

#endif /* CARD_TREE_H */
