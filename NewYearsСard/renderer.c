#include "renderer.h"
#include "raymath.h"
#include "rlgl.h"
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

static RenderTexture2D CreateHDRRenderTarget(int w, int h)
{
    if (w < 16) w = 16;
    if (h < 16) h = 16;
    RenderTexture2D rt = LoadRenderTextureEx(w, h, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16);
    if (!IsRenderTextureValid(rt) || rt.texture.id == 0)
    {
        rt = LoadRenderTexture(w, h);
    }
    SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(rt.texture, TEXTURE_WRAP_CLAMP);
    return rt;
}

static Shader LoadCardShader(const char *vsRel, const char *fsRel)
{
    char vsPath[512] = { 0 };
    char fsPath[512] = { 0 };
    const char *vsArg = NULL;
    if (vsRel != NULL)
    {
        CardResolveAssetPath(vsRel, vsPath, sizeof(vsPath));
        vsArg = vsPath;
    }
    CardResolveAssetPath(fsRel, fsPath, sizeof(fsPath));

    Shader sh = LoadShader(vsArg, fsPath);
    if (IsShaderValid(sh))
    {
        sh.locs[SHADER_LOC_MATRIX_MVP] = GetShaderLocation(sh, "mvp");
        sh.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(sh, "matModel");
        sh.locs[SHADER_LOC_MATRIX_VIEW] = GetShaderLocation(sh, "matView");
        sh.locs[SHADER_LOC_VERTEX_TANGENT] = GetShaderLocationAttrib(sh, "vertexTangent");
        sh.locs[SHADER_LOC_VERTEX_INSTANCETRANSFORM] = GetShaderLocationAttrib(sh, "instanceTransform");
    }
    return sh;
}

static void AllocateSizeDependentTargets(CardRenderer *r, int w, int h)
{
    if (w < 64) w = 64;
    if (h < 64) h = 64;
    r->width = w;
    r->height = h;

    r->sceneRT = CreateHDRRenderTarget(w, h);
    r->bloomHalfA = CreateHDRRenderTarget(w / 2, h / 2);
    r->bloomHalfB = CreateHDRRenderTarget(w / 2, h / 2);
    r->bloomQuarterA = CreateHDRRenderTarget(w / 4, h / 4);
    r->bloomQuarterB = CreateHDRRenderTarget(w / 4, h / 4);
    r->bloomEighthA = CreateHDRRenderTarget(w / 8, h / 8);
    r->bloomEighthB = CreateHDRRenderTarget(w / 8, h / 8);
}

static void UnloadSizeDependentTargets(CardRenderer *r)
{
    if (r->sceneRT.id > 0) UnloadRenderTexture(r->sceneRT);
    if (r->bloomHalfA.id > 0) UnloadRenderTexture(r->bloomHalfA);
    if (r->bloomHalfB.id > 0) UnloadRenderTexture(r->bloomHalfB);
    if (r->bloomQuarterA.id > 0) UnloadRenderTexture(r->bloomQuarterA);
    if (r->bloomQuarterB.id > 0) UnloadRenderTexture(r->bloomQuarterB);
    if (r->bloomEighthA.id > 0) UnloadRenderTexture(r->bloomEighthA);
    if (r->bloomEighthB.id > 0) UnloadRenderTexture(r->bloomEighthB);

    r->sceneRT = (RenderTexture2D){ 0 };
    r->bloomHalfA = (RenderTexture2D){ 0 };
    r->bloomHalfB = (RenderTexture2D){ 0 };
    r->bloomQuarterA = (RenderTexture2D){ 0 };
    r->bloomQuarterB = (RenderTexture2D){ 0 };
    r->bloomEighthA = (RenderTexture2D){ 0 };
    r->bloomEighthB = (RenderTexture2D){ 0 };
}

static void DrawFullscreenRT(RenderTexture2D src, int dstW, int dstH, Color tint)
{
    Rectangle srcRec = { 0.0f, 0.0f, (float)src.texture.width, -(float)src.texture.height };
    Rectangle dstRec = { 0.0f, 0.0f, (float)dstW, (float)dstH };
    DrawTexturePro(src.texture, srcRec, dstRec, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
}

static void RunGaussianBlurPass(CardRenderer *r, RenderTexture2D ping, RenderTexture2D pong, float spread)
{
    int w = pong.texture.width;
    int h = pong.texture.height;

    /* Horizontal */
    Vector2 dirH = { spread / (float)w, 0.0f };
    SetShaderValue(r->bloomBlurShader, r->blurLocDir, &dirH, SHADER_UNIFORM_VEC2);
    BeginTextureMode(pong);
        ClearBackground(BLANK);
        rlDisableColorBlend();
        BeginShaderMode(r->bloomBlurShader);
            DrawFullscreenRT(ping, w, h, WHITE);
        EndShaderMode();
        rlEnableColorBlend();
    EndTextureMode();

    /* Vertical */
    Vector2 dirV = { 0.0f, spread / (float)h };
    SetShaderValue(r->bloomBlurShader, r->blurLocDir, &dirV, SHADER_UNIFORM_VEC2);
    BeginTextureMode(ping);
        ClearBackground(BLANK);
        rlDisableColorBlend();
        BeginShaderMode(r->bloomBlurShader);
            DrawFullscreenRT(pong, w, h, WHITE);
        EndShaderMode();
        rlEnableColorBlend();
    EndTextureMode();
}

static void BakeGreetingTextTextures(CardRenderer *r, const CardConfig *cfg, const CardAssets *assets)
{
    const int texW = 1152;
    const int texH = 260;

    r->textSharpRT = LoadRenderTexture(texW, texH);
    r->textScratchRT = LoadRenderTexture(texW, texH);
    r->textGlowRT = LoadRenderTexture(texW, texH);

    SetTextureFilter(r->textSharpRT.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(r->textSharpRT.texture, TEXTURE_WRAP_CLAMP);
    SetTextureFilter(r->textScratchRT.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(r->textScratchRT.texture, TEXTURE_WRAP_CLAMP);
    SetTextureFilter(r->textGlowRT.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(r->textGlowRT.texture, TEXTURE_WRAP_CLAMP);

    const float renderFontSize = (float)cfg->fontRasterSize * 0.88f;
    r->textMeasuredSize = MeasureTextEx(assets->greetingFont, cfg->greetingText, renderFontSize, cfg->textSpacing);

    Vector2 pos = {
        ((float)texW - r->textMeasuredSize.x) * 0.5f,
        ((float)texH - r->textMeasuredSize.y) * 0.5f
    };

    /* Clear RGB to pure warm white with alpha 0 so bilinear/Gaussian blur never adds dark fringes */
    Color zeroAlphaWhite = { 255, 255, 255, 0 };

    BeginTextureMode(r->textSharpRT);
        ClearBackground(zeroAlphaWhite);
        /* GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA for RGB; GL_ONE, GL_ONE_MINUS_SRC_ALPHA for A */
        rlSetBlendFactorsSeparate(0x0302, 0x0303, 1, 0x0303, 0x8006, 0x8006);
        BeginBlendMode(BLEND_CUSTOM_SEPARATE);
            DrawTextEx(assets->greetingFont, cfg->greetingText, pos, renderFontSize, cfg->textSpacing, WHITE);
        EndBlendMode();
    EndTextureMode();

    /* Copy sharp text into glow buffer and blur smoothly in 3 passes for a silky golden halo */
    BeginTextureMode(r->textGlowRT);
        ClearBackground(zeroAlphaWhite);
        rlDisableColorBlend();
        DrawFullscreenRT(r->textSharpRT, texW, texH, WHITE);
        rlDrawRenderBatchActive();
        rlEnableColorBlend();
    EndTextureMode();

    float spreads[3] = { 1.4f, 2.4f, 3.6f };
    for (int p = 0; p < 3; p++)
    {
        Vector2 dirH = { spreads[p] / (float)texW, 0.0f };
        SetShaderValue(r->bloomBlurShader, r->blurLocDir, &dirH, SHADER_UNIFORM_VEC2);
        BeginTextureMode(r->textScratchRT);
            ClearBackground(zeroAlphaWhite);
            rlDisableColorBlend();
            BeginShaderMode(r->bloomBlurShader);
                DrawFullscreenRT(r->textGlowRT, texW, texH, WHITE);
            EndShaderMode();
            rlEnableColorBlend();
        EndTextureMode();

        Vector2 dirV = { 0.0f, spreads[p] / (float)texH };
        SetShaderValue(r->bloomBlurShader, r->blurLocDir, &dirV, SHADER_UNIFORM_VEC2);
        BeginTextureMode(r->textGlowRT);
            ClearBackground(zeroAlphaWhite);
            rlDisableColorBlend();
            BeginShaderMode(r->bloomBlurShader);
                DrawFullscreenRT(r->textScratchRT, texW, texH, WHITE);
            EndShaderMode();
            rlEnableColorBlend();
        EndTextureMode();
    }
}

CardRenderer CardRendererInit(const CardConfig *cfg, const CardAssets *assets)
{
    CardRenderer r = { 0 };

    int rw = GetRenderWidth();
    int rh = GetRenderHeight();
    if (rw <= 0) rw = cfg->windowWidth;
    if (rh <= 0) rh = cfg->windowHeight;
    AllocateSizeDependentTargets(&r, rw, rh);

    /* Load Shaders */
    r.skyShader = LoadCardShader("shaders/sky.vs", "shaders/sky.fs");
    r.snowGroundShader = LoadCardShader("shaders/snow_ground.vs", "shaders/snow_ground.fs");
    r.treeShader = LoadCardShader("shaders/tree.vs", "shaders/tree.fs");
    r.ornamentShader = LoadCardShader("shaders/ornament.vs", "shaders/ornament.fs");
    r.starShader = LoadCardShader("shaders/star.vs", "shaders/star.fs");
    r.particleShader = LoadCardShader("shaders/particle.vs", "shaders/particle.fs");
    r.bloomPrefilterShader = LoadCardShader(NULL, "shaders/bloom_prefilter.fs");
    r.bloomBlurShader = LoadCardShader(NULL, "shaders/bloom_blur.fs");
    r.postProcessShader = LoadCardShader(NULL, "shaders/postprocess.fs");
    r.textGradientShader = LoadCardShader(NULL, "shaders/text_gradient.fs");

    /* Cache Uniform Locations */
    r.skyLocViewPos = GetShaderLocation(r.skyShader, "uViewPos");
    r.skyLocZenith = GetShaderLocation(r.skyShader, "uSkyZenith");
    r.skyLocMid = GetShaderLocation(r.skyShader, "uSkyMid");
    r.skyLocGlow = GetShaderLocation(r.skyShader, "uSkyHorizonGlow");
    r.skyLocTime = GetShaderLocation(r.skyShader, "uTime");

    r.groundLocViewPos = GetShaderLocation(r.snowGroundShader, "uViewPos");
    r.groundLocZenith = GetShaderLocation(r.snowGroundShader, "uSkyZenith");
    r.groundLocMid = GetShaderLocation(r.snowGroundShader, "uSkyMid");
    r.groundLocGlow = GetShaderLocation(r.snowGroundShader, "uSkyHorizonGlow");
    r.groundLocSnowShadow = GetShaderLocation(r.snowGroundShader, "uSnowShadowColor");
    r.groundLocSnowLit = GetShaderLocation(r.snowGroundShader, "uSnowLitColor");
    r.groundLocWarm = GetShaderLocation(r.snowGroundShader, "uWarmLightColor");
    r.groundLocLights = GetShaderLocation(r.snowGroundShader, "uClusterLights");
    r.groundLocTime = GetShaderLocation(r.snowGroundShader, "uTime");

    r.treeLocViewPos = GetShaderLocation(r.treeShader, "uViewPos");
    r.treeLocTime = GetShaderLocation(r.treeShader, "uTime");
    r.treeLocIsFoliage = GetShaderLocation(r.treeShader, "uIsFoliage");
    r.treeLocDark = GetShaderLocation(r.treeShader, "uFoliageDark");
    r.treeLocMid = GetShaderLocation(r.treeShader, "uFoliageMid");
    r.treeLocTip = GetShaderLocation(r.treeShader, "uFoliageTip");
    r.treeLocWarm = GetShaderLocation(r.treeShader, "uWarmLightColor");
    r.treeLocStarPos = GetShaderLocation(r.treeShader, "uStarPos");
    r.treeLocStarInt = GetShaderLocation(r.treeShader, "uStarIntensity");
    r.treeLocLights = GetShaderLocation(r.treeShader, "uClusterLights");

    r.ornLocViewPos = GetShaderLocation(r.ornamentShader, "uViewPos");
    r.ornLocChampagne = GetShaderLocation(r.ornamentShader, "uChampagneColor");
    r.ornLocBurgundy = GetShaderLocation(r.ornamentShader, "uBurgundyColor");
    r.ornLocWarm = GetShaderLocation(r.ornamentShader, "uWarmLightColor");
    r.ornLocLights = GetShaderLocation(r.ornamentShader, "uClusterLights");
    r.ornLocStyle = GetShaderLocation(r.ornamentShader, "uStyle");

    r.starLocViewPos = GetShaderLocation(r.starShader, "uViewPos");
    r.starLocChampagne = GetShaderLocation(r.starShader, "uChampagneColor");
    r.starLocWarm = GetShaderLocation(r.starShader, "uWarmLightColor");
    r.starLocInt = GetShaderLocation(r.starShader, "uStarIntensity");
    r.starLocTime = GetShaderLocation(r.starShader, "uTime");

    r.partLocIsAdditive = GetShaderLocation(r.particleShader, "uIsAdditive");

    r.preLocTexel = GetShaderLocation(r.bloomPrefilterShader, "uTexelSize");
    r.preLocThresh = GetShaderLocation(r.bloomPrefilterShader, "uThreshold");
    r.preLocKnee = GetShaderLocation(r.bloomPrefilterShader, "uSoftKnee");

    r.blurLocDir = GetShaderLocation(r.bloomBlurShader, "uDirection");

    r.postLocBloomHalf = GetShaderLocation(r.postProcessShader, "uBloomHalf");
    r.postLocBloomQuarter = GetShaderLocation(r.postProcessShader, "uBloomQuarter");
    r.postLocBloomEighth = GetShaderLocation(r.postProcessShader, "uBloomEighth");
    r.postLocBloomInt = GetShaderLocation(r.postProcessShader, "uBloomIntensity");
    r.postLocExp = GetShaderLocation(r.postProcessShader, "uExposure");
    r.postLocVig = GetShaderLocation(r.postProcessShader, "uVignetteStrength");
    r.postLocFade = GetShaderLocation(r.postProcessShader, "uIntroFade");
    r.postLocRes = GetShaderLocation(r.postProcessShader, "uResolution");

    r.textLocAlpha = GetShaderLocation(r.textGradientShader, "uAlpha");

    /* Set Static Uniforms */
    SetShaderValue(r.skyShader, r.skyLocZenith, &cfg->skyZenithColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.skyShader, r.skyLocMid, &cfg->skyMidColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.skyShader, r.skyLocGlow, &cfg->skyHorizonGlowColor, SHADER_UNIFORM_VEC3);

    SetShaderValue(r.snowGroundShader, r.groundLocZenith, &cfg->skyZenithColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.snowGroundShader, r.groundLocMid, &cfg->skyMidColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.snowGroundShader, r.groundLocGlow, &cfg->skyHorizonGlowColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.snowGroundShader, r.groundLocSnowShadow, &cfg->snowShadowColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.snowGroundShader, r.groundLocSnowLit, &cfg->snowLitColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.snowGroundShader, r.groundLocWarm, &cfg->warmLightColor, SHADER_UNIFORM_VEC3);

    SetShaderValue(r.treeShader, r.treeLocDark, &cfg->foliageDarkColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.treeShader, r.treeLocMid, &cfg->foliageMidColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.treeShader, r.treeLocTip, &cfg->foliageTipColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.treeShader, r.treeLocWarm, &cfg->warmLightColor, SHADER_UNIFORM_VEC3);
    Vector3 starPos = { 0.0f, cfg->starHeightY, 0.0f };
    SetShaderValue(r.treeShader, r.treeLocStarPos, &starPos, SHADER_UNIFORM_VEC3);

    SetShaderValue(r.ornamentShader, r.ornLocChampagne, &cfg->champagneColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.ornamentShader, r.ornLocBurgundy, &cfg->burgundyColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.ornamentShader, r.ornLocWarm, &cfg->warmLightColor, SHADER_UNIFORM_VEC3);

    SetShaderValue(r.starShader, r.starLocChampagne, &cfg->champagneColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(r.starShader, r.starLocWarm, &cfg->warmLightColor, SHADER_UNIFORM_VEC3);

    SetShaderValue(r.bloomPrefilterShader, r.preLocThresh, &cfg->bloomThreshold, SHADER_UNIFORM_FLOAT);
    SetShaderValue(r.bloomPrefilterShader, r.preLocKnee, &cfg->bloomSoftKnee, SHADER_UNIFORM_FLOAT);

    SetShaderValue(r.postProcessShader, r.postLocBloomInt, &cfg->bloomIntensity, SHADER_UNIFORM_FLOAT);
    SetShaderValue(r.postProcessShader, r.postLocExp, &cfg->exposure, SHADER_UNIFORM_FLOAT);
    SetShaderValue(r.postProcessShader, r.postLocVig, &cfg->vignetteStrength, SHADER_UNIFORM_FLOAT);

    /* Configure Materials */
    r.skyMat = LoadMaterialDefault();
    r.skyMat.shader = r.skyShader;

    r.snowGroundMat = LoadMaterialDefault();
    r.snowGroundMat.shader = r.snowGroundShader;

    r.woodMat = LoadMaterialDefault();
    r.woodMat.shader = r.treeShader;

    r.foliageMat = LoadMaterialDefault();
    r.foliageMat.shader = r.treeShader;
    SetMaterialTexture(&r.foliageMat, MATERIAL_MAP_DIFFUSE, assets->pineFrondTex);

    r.ornamentMat = LoadMaterialDefault();
    r.ornamentMat.shader = r.ornamentShader;

    r.starMat = LoadMaterialDefault();
    r.starMat.shader = r.starShader;

    r.snowParticleMat = LoadMaterialDefault();
    r.snowParticleMat.shader = r.particleShader;
    SetMaterialTexture(&r.snowParticleMat, MATERIAL_MAP_DIFFUSE, assets->snowDiscTex);

    r.softGlowParticleMat = LoadMaterialDefault();
    r.softGlowParticleMat.shader = r.particleShader;
    SetMaterialTexture(&r.softGlowParticleMat, MATERIAL_MAP_DIFFUSE, assets->softSparkTex);

    r.flareParticleMat = LoadMaterialDefault();
    r.flareParticleMat.shader = r.particleShader;
    SetMaterialTexture(&r.flareParticleMat, MATERIAL_MAP_DIFFUSE, assets->starFlareTex);

    BakeGreetingTextTextures(&r, cfg, assets);
    return r;
}

void CardRendererResize(CardRenderer *r, int width, int height)
{
    if (!r) return;
    if (width < 64 || height < 64) return;
    if (r->width == width && r->height == height) return;
    UnloadSizeDependentTargets(r);
    AllocateSizeDependentTargets(r, width, height);
}

void CardRendererDrawFrame(
    CardRenderer *r,
    const CardConfig *cfg,
    const CardAssets *assets,
    const TreeScene *tree,
    const CardEnvironment *env,
    ParticleSystem *particles,
    Camera3D camera,
    float elapsedSec)
{
    (void)assets;

    int curRW = GetRenderWidth();
    int curRH = GetRenderHeight();
    if (curRW >= 64 && curRH >= 64 && (curRW != r->width || curRH != r->height))
    {
        CardRendererResize(r, curRW, curRH);
    }

    Vector4 clusterLights[TREE_SHADER_LIGHT_COUNT];
    TreeComputeClusterUniforms(tree, cfg, elapsedSec, clusterLights);

    float starIntensity = SmoothStep(cfg->introStarIgniteTime - 0.15f, cfg->introStarIgniteTime + 0.85f, elapsedSec);
    float introFade = SmoothStep(0.0f, cfg->introFadeDuration, elapsedSec);

    /* Update Per-Frame Shader Uniforms */
    SetShaderValue(r->skyShader, r->skyLocViewPos, &camera.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(r->skyShader, r->skyLocTime, &elapsedSec, SHADER_UNIFORM_FLOAT);

    SetShaderValue(r->snowGroundShader, r->groundLocViewPos, &camera.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(r->snowGroundShader, r->groundLocTime, &elapsedSec, SHADER_UNIFORM_FLOAT);
    SetShaderValueV(r->snowGroundShader, r->groundLocLights, clusterLights, SHADER_UNIFORM_VEC4, TREE_SHADER_LIGHT_COUNT);

    SetShaderValue(r->treeShader, r->treeLocViewPos, &camera.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(r->treeShader, r->treeLocTime, &elapsedSec, SHADER_UNIFORM_FLOAT);
    SetShaderValue(r->treeShader, r->treeLocStarInt, &starIntensity, SHADER_UNIFORM_FLOAT);
    SetShaderValueV(r->treeShader, r->treeLocLights, clusterLights, SHADER_UNIFORM_VEC4, TREE_SHADER_LIGHT_COUNT);

    SetShaderValue(r->ornamentShader, r->ornLocViewPos, &camera.position, SHADER_UNIFORM_VEC3);
    SetShaderValueV(r->ornamentShader, r->ornLocLights, clusterLights, SHADER_UNIFORM_VEC4, TREE_SHADER_LIGHT_COUNT);

    SetShaderValue(r->starShader, r->starLocViewPos, &camera.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(r->starShader, r->starLocInt, &starIntensity, SHADER_UNIFORM_FLOAT);
    SetShaderValue(r->starShader, r->starLocTime, &elapsedSec, SHADER_UNIFORM_FLOAT);

    /* ---------------------------------------------------------------------- */
    /* PASS 1: Render 3D Scene into HDR Framebuffer                           */
    /* ---------------------------------------------------------------------- */
    BeginTextureMode(r->sceneRT);
        ClearBackground(BLACK);
        BeginMode3D(camera);

            /* 1a. Sky Dome (background depth write disabled) */
            rlDrawRenderBatchActive();
            rlDisableDepthMask();
            rlDisableDepthTest();
            DrawMesh(env->skyDomeMesh, r->skyMat, MatrixTranslate(camera.position.x, camera.position.y, camera.position.z));
            rlEnableDepthTest();
            rlEnableDepthMask();

            /* 1b. Snowy Terrain */
            DrawMesh(env->snowGroundMesh, r->snowGroundMat, MatrixIdentity());

            /* 1c. Tree Trunk & Branches */
            int isFoliage = 0;
            SetShaderValue(r->treeShader, r->treeLocIsFoliage, &isFoliage, SHADER_UNIFORM_INT);
            DrawMesh(tree->trunkAndBranchesMesh, r->woodMat, MatrixIdentity());

            /* 1d. Pine Needle Foliage (double-sided 3D crossed sprays) */
            isFoliage = 1;
            SetShaderValue(r->treeShader, r->treeLocIsFoliage, &isFoliage, SHADER_UNIFORM_INT);
            rlDisableBackfaceCulling();
            DrawMesh(tree->foliageMesh, r->foliageMat, MatrixIdentity());
            rlEnableBackfaceCulling();

            /* 1e. Instanced Ornaments */
            for (int style = 0; style < ORNAMENT_STYLE_COUNT; style++)
            {
                const OrnamentGroup *grp = &tree->ornamentGroups[style];
                if (grp->count <= 0) continue;
                SetShaderValue(r->ornamentShader, r->ornLocStyle, &style, SHADER_UNIFORM_INT);
                DrawMeshInstanced(grp->mesh, r->ornamentMat, grp->transforms, grp->count);
            }

            /* 1f. 3D Sculpted Star Topper (gently oriented & steady breathing shimmer) */
            Matrix starMat = MatrixMultiply(
                MatrixRotateY(elapsedSec * 0.14f),
                MatrixTranslate(tree->starPosition.x, tree->starPosition.y, tree->starPosition.z));
            DrawMesh(tree->starMesh, r->starMat, starMat);

            /* 1g. Depth-Layered 3D Snowflakes */
            int isAdditive = 0;
            SetShaderValue(r->particleShader, r->partLocIsAdditive, &isAdditive, SHADER_UNIFORM_INT);
            ParticleSystemDrawSnow(particles, r->snowParticleMat);

            /* 1h. Additive Fairy Lights, Star Flare, Spiral Stardust, Magic Sparks */
            isAdditive = 1;
            SetShaderValue(r->particleShader, r->partLocIsAdditive, &isAdditive, SHADER_UNIFORM_INT);
            ParticleSystemDrawAdditive(particles, r->softGlowParticleMat, r->flareParticleMat);

        EndMode3D();
    EndTextureMode();

    /* ---------------------------------------------------------------------- */
    /* PASS 2: Multi-Scale HDR Bloom (1/2, 1/4, 1/8 Resolution)               */
    /* ---------------------------------------------------------------------- */
    Vector2 sceneTexel = { 1.0f / (float)r->sceneRT.texture.width, 1.0f / (float)r->sceneRT.texture.height };
    SetShaderValue(r->bloomPrefilterShader, r->preLocTexel, &sceneTexel, SHADER_UNIFORM_VEC2);
    BeginTextureMode(r->bloomHalfA);
        ClearBackground(BLANK);
        rlDisableColorBlend();
        BeginShaderMode(r->bloomPrefilterShader);
            DrawFullscreenRT(r->sceneRT, r->bloomHalfA.texture.width, r->bloomHalfA.texture.height, WHITE);
        EndShaderMode();
        rlEnableColorBlend();
    EndTextureMode();
    RunGaussianBlurPass(r, r->bloomHalfA, r->bloomHalfB, 1.15f);

    /* Downsample Half -> Quarter and blur */
    BeginTextureMode(r->bloomQuarterA);
        ClearBackground(BLANK);
        rlDisableColorBlend();
        DrawFullscreenRT(r->bloomHalfA, r->bloomQuarterA.texture.width, r->bloomQuarterA.texture.height, WHITE);
        rlDrawRenderBatchActive();
        rlEnableColorBlend();
    EndTextureMode();
    RunGaussianBlurPass(r, r->bloomQuarterA, r->bloomQuarterB, 1.35f);

    /* Downsample Quarter -> Eighth and blur twice for broad silky halo */
    BeginTextureMode(r->bloomEighthA);
        ClearBackground(BLANK);
        rlDisableColorBlend();
        DrawFullscreenRT(r->bloomQuarterA, r->bloomEighthA.texture.width, r->bloomEighthA.texture.height, WHITE);
        rlDrawRenderBatchActive();
        rlEnableColorBlend();
    EndTextureMode();
    RunGaussianBlurPass(r, r->bloomEighthA, r->bloomEighthB, 1.50f);
    RunGaussianBlurPass(r, r->bloomEighthA, r->bloomEighthB, 1.50f);

    /* ---------------------------------------------------------------------- */
    /* PASS 3: Final Tone-Mapped Composite & Greeting Text Overlay            */
    /* ---------------------------------------------------------------------- */
    int screenW = GetScreenWidth();
    int screenH = GetScreenHeight();
    Vector2 outRes = { (float)screenW, (float)screenH };
    SetShaderValue(r->postProcessShader, r->postLocRes, &outRes, SHADER_UNIFORM_VEC2);
    SetShaderValue(r->postProcessShader, r->postLocFade, &introFade, SHADER_UNIFORM_FLOAT);

    BeginDrawing();
        ClearBackground(BLACK);

        rlDisableColorBlend();
        BeginShaderMode(r->postProcessShader);
            SetShaderValueTexture(r->postProcessShader, r->postLocBloomHalf, r->bloomHalfA.texture);
            SetShaderValueTexture(r->postProcessShader, r->postLocBloomQuarter, r->bloomQuarterA.texture);
            SetShaderValueTexture(r->postProcessShader, r->postLocBloomEighth, r->bloomEighthA.texture);
            DrawFullscreenRT(r->sceneRT, screenW, screenH, WHITE);
        EndShaderMode();
        rlEnableColorBlend();

        /* Greeting text reveal animation */
        float textReveal = SmoothStep(cfg->introTextStart, cfg->introTextStart + cfg->introTextDuration, elapsedSec);
        if (textReveal > 0.002f)
        {
            /* Adapt text scale cleanly to window dimensions while never overlapping star topper */
            float scaleW = ((float)screenW * 0.62f) / fmaxf(r->textMeasuredSize.x, 1.0f);
            float scaleH = ((float)screenH * 0.145f) / fmaxf(r->textMeasuredSize.y, 1.0f);
            float texScale = fminf(scaleW, scaleH);
            if (texScale > 1.15f) texScale = 1.15f;
            if (texScale < 0.35f) texScale = 0.35f;

            float texDrawW = (float)r->textSharpRT.texture.width * texScale;
            float texDrawH = (float)r->textSharpRT.texture.height * texScale;
            float drawnGlyphH = r->textMeasuredSize.y * texScale;

            Vector3 starApexWorld = {
                tree->starPosition.x,
                tree->starPosition.y + cfg->starRadius * 1.45f,
                tree->starPosition.z
            };
            Vector2 starScreen = GetWorldToScreen(starApexWorld, camera);
            float maxSafeBottomY = fmaxf(starScreen.y - (float)screenH * 0.025f, drawnGlyphH + 14.0f);
            float desiredCenterY = (float)screenH * cfg->textTopRatio + drawnGlyphH * 0.5f;
            if (desiredCenterY + drawnGlyphH * 0.5f > maxSafeBottomY)
            {
                desiredCenterY = maxSafeBottomY - drawnGlyphH * 0.5f;
            }
            if (desiredCenterY < drawnGlyphH * 0.5f + 8.0f)
            {
                desiredCenterY = drawnGlyphH * 0.5f + 8.0f;
            }

            /* Gentle settle glide during intro */
            float slideOffset = (1.0f - textReveal) * 14.0f;
            Rectangle srcRec = { 0.0f, 0.0f, (float)r->textSharpRT.texture.width, -(float)r->textSharpRT.texture.height };
            Rectangle dstRec = {
                ((float)screenW - texDrawW) * 0.5f,
                desiredCenterY - texDrawH * 0.5f + slideOffset,
                texDrawW,
                texDrawH
            };

            /* Soft golden glow halo behind calligraphic script */
            float glowPulse = 0.90f + 0.10f * sinf(elapsedSec * 1.6f);
            Color glowTint = ColorAlpha(cfg->textGlowColor, textReveal * 0.78f * glowPulse);
            BeginBlendMode(BLEND_ADDITIVE);
                DrawTexturePro(r->textGlowRT.texture, srcRec, dstRec, (Vector2){ 0.0f, 0.0f }, 0.0f, glowTint);
            EndBlendMode();

            /* Crisp ivory-champagne foreground text */
            SetShaderValue(r->textGradientShader, r->textLocAlpha, &textReveal, SHADER_UNIFORM_FLOAT);
            BeginShaderMode(r->textGradientShader);
                DrawTexturePro(r->textSharpRT.texture, srcRec, dstRec, (Vector2){ 0.0f, 0.0f }, 0.0f, cfg->textPrimaryColor);
            EndShaderMode();
        }

    EndDrawing();
}

void CardRendererUnload(CardRenderer *r)
{
    if (!r) return;
    UnloadSizeDependentTargets(r);
    if (r->textSharpRT.id > 0) UnloadRenderTexture(r->textSharpRT);
    if (r->textScratchRT.id > 0) UnloadRenderTexture(r->textScratchRT);
    if (r->textGlowRT.id > 0) UnloadRenderTexture(r->textGlowRT);

    if (r->skyShader.id > 0) UnloadShader(r->skyShader);
    if (r->snowGroundShader.id > 0) UnloadShader(r->snowGroundShader);
    if (r->treeShader.id > 0) UnloadShader(r->treeShader);
    if (r->ornamentShader.id > 0) UnloadShader(r->ornamentShader);
    if (r->starShader.id > 0) UnloadShader(r->starShader);
    if (r->particleShader.id > 0) UnloadShader(r->particleShader);
    if (r->bloomPrefilterShader.id > 0) UnloadShader(r->bloomPrefilterShader);
    if (r->bloomBlurShader.id > 0) UnloadShader(r->bloomBlurShader);
    if (r->postProcessShader.id > 0) UnloadShader(r->postProcessShader);
    if (r->textGradientShader.id > 0) UnloadShader(r->textGradientShader);

    /* Free material map arrays allocated by LoadMaterialDefault (do not double-unload shared textures/shaders) */
    MemFree(r->skyMat.maps);
    MemFree(r->snowGroundMat.maps);
    MemFree(r->woodMat.maps);
    MemFree(r->foliageMat.maps);
    MemFree(r->ornamentMat.maps);
    MemFree(r->starMat.maps);
    MemFree(r->snowParticleMat.maps);
    MemFree(r->softGlowParticleMat.maps);
    MemFree(r->flareParticleMat.maps);

    memset(r, 0, sizeof(*r));
}
