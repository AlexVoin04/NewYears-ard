#ifndef CARD_CONFIG_H
#define CARD_CONFIG_H

#include "raylib.h"

typedef struct CardConfig {
    /* Window */
    int windowWidth;
    int windowHeight;
    int targetFPS;
    const char *windowTitle;

    /* Greeting text */
    const char *greetingText;
    const char *fontFileName;
    int fontRasterSize;
    float textTopRatio;
    float textSpacing;

    /* Tree dimensions and procedural density */
    unsigned int randomSeed;
    float treeBaseY;
    float treeHeight;
    float treeBaseRadius;
    int treeTierCount;
    int foliageMaxFronds;
    float starHeightY;
    float starRadius;

    /* Decorations */
    int ornamentCount;
    int spiralLightCount;
    int branchLightCount;
    int spiralRibbonCount;
    float spiralTurns;

    /* Particle counts */
    int snowFarCount;
    int snowMidCount;
    int snowNearCount;
    int magicSparkCount;
    int groundSparkleCount;

    /* Snow volume & motion */
    float snowMaxHeight;
    float snowOuterRadius;
    Vector3 windVelocity;

    /* Camera orbit */
    float cameraOrbitPeriodSec;
    float cameraBaseDistance;
    float cameraDistAmp;
    float cameraBaseHeight;
    float cameraHeightAmp;
    float cameraTargetY;
    float cameraBaseFov;

    /* Intro timeline (seconds) */
    float introFadeDuration;
    float introTreeLightStart;
    float introTreeLightDuration;
    float introStarIgniteTime;
    float introTextStart;
    float introTextDuration;

    /* Palette (linear HDR values) */
    Vector3 skyZenithColor;
    Vector3 skyMidColor;
    Vector3 skyHorizonGlowColor;
    Vector3 foliageDarkColor;
    Vector3 foliageMidColor;
    Vector3 foliageTipColor;
    Vector3 snowShadowColor;
    Vector3 snowLitColor;
    Vector3 warmLightColor;
    Vector3 champagneColor;
    Vector3 burgundyColor;
    Color textPrimaryColor;
    Color textGlowColor;

    /* Post-processing */
    float bloomThreshold;
    float bloomSoftKnee;
    float bloomIntensity;
    float exposure;
    float vignetteStrength;
} CardConfig;

static inline CardConfig CardConfigGetDefault(void)
{
    CardConfig cfg = { 0 };

    cfg.windowWidth = 1000;
    cfg.windowHeight = 800;
    cfg.targetFPS = 60;
    cfg.windowTitle = "Merry Christmas!";

    cfg.greetingText = "Merry Christmas!";
    cfg.fontFileName = "GreatVibes-Regular.ttf";
    cfg.fontRasterSize = 128;
    cfg.textTopRatio = 0.052f;
    cfg.textSpacing = 0.0f;

    cfg.randomSeed = 20261225u;
    cfg.treeBaseY = 0.0f;
    cfg.treeHeight = 4.65f;
    cfg.treeBaseRadius = 1.80f;
    cfg.treeTierCount = 23;
    cfg.foliageMaxFronds = 5000;
    cfg.starHeightY = 4.94f;
    cfg.starRadius = 0.27f;

    cfg.ornamentCount = 165;
    cfg.spiralLightCount = 215;
    cfg.branchLightCount = 140;
    cfg.spiralRibbonCount = 420;
    cfg.spiralTurns = 4.5f;

    cfg.snowFarCount = 460;
    cfg.snowMidCount = 480;
    cfg.snowNearCount = 80;
    cfg.magicSparkCount = 210;
    cfg.groundSparkleCount = 95;

    cfg.snowMaxHeight = 8.6f;
    cfg.snowOuterRadius = 16.5f;
    cfg.windVelocity = (Vector3){ 0.20f, 0.0f, 0.08f };

    cfg.cameraOrbitPeriodSec = 36.0f;
    cfg.cameraBaseDistance = 9.55f;
    cfg.cameraDistAmp = 0.42f;
    cfg.cameraBaseHeight = 2.62f;
    cfg.cameraHeightAmp = 0.26f;
    cfg.cameraTargetY = 2.86f;
    cfg.cameraBaseFov = 45.0f;

    cfg.introFadeDuration = 1.55f;
    cfg.introTreeLightStart = 0.70f;
    cfg.introTreeLightDuration = 2.70f;
    cfg.introStarIgniteTime = 3.15f;
    cfg.introTextStart = 2.35f;
    cfg.introTextDuration = 1.85f;

    /* True linear-space midnight palette */
    cfg.skyZenithColor = (Vector3){ 0.00025f, 0.0007f, 0.0024f };
    cfg.skyMidColor = (Vector3){ 0.0012f, 0.0040f, 0.0130f };
    cfg.skyHorizonGlowColor = (Vector3){ 0.0050f, 0.0185f, 0.0540f };

    cfg.foliageDarkColor = (Vector3){ 0.0022f, 0.0135f, 0.0068f };
    cfg.foliageMidColor = (Vector3){ 0.0068f, 0.0420f, 0.0195f };
    cfg.foliageTipColor = (Vector3){ 0.0145f, 0.0720f, 0.0340f };

    cfg.snowShadowColor = (Vector3){ 0.0024f, 0.0072f, 0.0220f };
    cfg.snowLitColor = (Vector3){ 0.0260f, 0.0540f, 0.1180f };
    cfg.warmLightColor = (Vector3){ 1.0000f, 0.5200f, 0.1200f };
    cfg.champagneColor = (Vector3){ 0.9800f, 0.7800f, 0.3400f };
    cfg.burgundyColor = (Vector3){ 0.2800f, 0.0065f, 0.0160f };

    cfg.textPrimaryColor = (Color){ 255, 246, 222, 255 };
    cfg.textGlowColor = (Color){ 242, 178, 68, 255 };

    cfg.bloomThreshold = 0.68f;
    cfg.bloomSoftKnee = 0.52f;
    cfg.bloomIntensity = 0.64f;
    cfg.exposure = 1.06f;
    cfg.vignetteStrength = 0.65f;

    return cfg;
}

#endif /* CARD_CONFIG_H */
