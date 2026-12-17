#ifndef CARD_RENDERER_H
#define CARD_RENDERER_H

#include "raylib.h"
#include "config.h"
#include "assets.h"
#include "tree.h"
#include "environment.h"
#include "particles.h"

typedef struct CardRenderer {
    int width;
    int height;

    /* HDR Scene & Multi-Scale Bloom Buffers */
    RenderTexture2D sceneRT;
    RenderTexture2D bloomHalfA;
    RenderTexture2D bloomHalfB;
    RenderTexture2D bloomQuarterA;
    RenderTexture2D bloomQuarterB;
    RenderTexture2D bloomEighthA;
    RenderTexture2D bloomEighthB;

    /* Pre-rendered Supersampled Greeting Text & Gaussian Halo */
    RenderTexture2D textSharpRT;
    RenderTexture2D textGlowRT;
    RenderTexture2D textScratchRT;
    Vector2 textMeasuredSize;

    /* Shaders */
    Shader skyShader;
    Shader snowGroundShader;
    Shader treeShader;
    Shader ornamentShader;
    Shader starShader;
    Shader particleShader;
    Shader bloomPrefilterShader;
    Shader bloomBlurShader;
    Shader postProcessShader;
    Shader textGradientShader;

    /* Materials */
    Material skyMat;
    Material snowGroundMat;
    Material woodMat;
    Material foliageMat;
    Material ornamentMat;
    Material starMat;
    Material snowParticleMat;
    Material softGlowParticleMat;
    Material flareParticleMat;

    /* Cached Uniform Locations */
    int skyLocViewPos, skyLocZenith, skyLocMid, skyLocGlow, skyLocTime;
    int groundLocViewPos, groundLocZenith, groundLocMid, groundLocGlow, groundLocSnowShadow, groundLocSnowLit, groundLocWarm, groundLocLights, groundLocTime;
    int treeLocViewPos, treeLocTime, treeLocIsFoliage, treeLocDark, treeLocMid, treeLocTip, treeLocWarm, treeLocStarPos, treeLocStarInt, treeLocLights;
    int ornLocViewPos, ornLocChampagne, ornLocBurgundy, ornLocWarm, ornLocLights, ornLocStyle;
    int starLocViewPos, starLocChampagne, starLocWarm, starLocInt, starLocTime;
    int partLocIsAdditive;
    int preLocTexel, preLocThresh, preLocKnee;
    int blurLocDir;
    int postLocBloomHalf, postLocBloomQuarter, postLocBloomEighth, postLocBloomInt, postLocExp, postLocVig, postLocFade, postLocRes;
    int textLocAlpha;
} CardRenderer;

/* Loads shaders, initializes HDR/bloom render targets, and pre-renders greeting text halo. */
CardRenderer CardRendererInit(const CardConfig *cfg, const CardAssets *assets);

/* Recreates size-dependent render targets cleanly on window resize. */
void CardRendererResize(CardRenderer *r, int width, int height);

/* Renders the full 3D scene, particles, HDR multi-scale bloom, tone mapping, and greeting text. */
void CardRendererDrawFrame(
    CardRenderer *r,
    const CardConfig *cfg,
    const CardAssets *assets,
    const TreeScene *tree,
    const CardEnvironment *env,
    ParticleSystem *particles,
    Camera3D camera,
    float elapsedSec);

/* Releases all shaders, materials, and render textures. */
void CardRendererUnload(CardRenderer *r);

#endif /* CARD_RENDERER_H */
