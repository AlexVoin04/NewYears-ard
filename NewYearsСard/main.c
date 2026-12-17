#include "main.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static Camera3D ComputeOrbitalCamera(const CardConfig *cfg, double elapsedSec)
{
    double orbitPhase = fmod(elapsedSec * (2.0 * PI / (double)cfg->cameraOrbitPeriodSec), 2.0 * PI);
    float angle = (float)orbitPhase;

    float dist = cfg->cameraBaseDistance + cfg->cameraDistAmp * cosf(angle);
    float camY = cfg->cameraBaseHeight + cfg->cameraHeightAmp * sinf(angle * 2.0f + 0.40f);

    float screenW = (float)GetScreenWidth();
    float screenH = (float)GetScreenHeight();
    float aspect = (screenH > 1.0f) ? (screenW / screenH) : 1.25f;

    float baseHalfH = dist * tanf(cfg->cameraBaseFov * 0.5f * DEG2RAD);
    float minHalfHForWidth = 2.65f / fmaxf(aspect, 0.35f);
    float halfH = fmaxf(baseHalfH, minHalfHForWidth);
    float effectiveFov = 2.0f * atanf(halfH / dist) * RAD2DEG;
    if (effectiveFov < 40.0f) effectiveFov = 40.0f;
    if (effectiveFov > 78.0f) effectiveFov = 78.0f;

    Camera3D cam = { 0 };
    cam.position = (Vector3){ cosf(angle) * dist, camY, sinf(angle) * dist };
    cam.target = (Vector3){ 0.0f, cfg->cameraTargetY, 0.0f };
    cam.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    cam.fovy = effectiveFov;
    cam.projection = CAMERA_PERSPECTIVE;
    return cam;
}

int main(int argc, char **argv)
{
    bool verifyMode = false;
    const char *verifyOutDir = NULL;
    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "--verify") == 0 && i + 1 < argc)
        {
            verifyMode = true;
            verifyOutDir = argv[++i];
        }
    }

    CardConfig cfg = CardConfigGetDefault();

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | (verifyMode ? 0u : FLAG_VSYNC_HINT));
    InitWindow(cfg.windowWidth, cfg.windowHeight, cfg.windowTitle);
    SetWindowMinSize(480, 380);
    SetTargetFPS(verifyMode ? 0 : cfg.targetFPS);

    CardAssets assets = CardAssetsLoad(&cfg);
    TreeScene tree = TreeSceneBuild(&cfg);
    CardEnvironment env = CardEnvironmentBuild(&cfg);
    ParticleSystem particles = ParticleSystemInit(&cfg);
    CardRenderer renderer = CardRendererInit(&cfg, &assets);

    double elapsedSec = 0.0;

    if (verifyMode)
    {
        const double captureTimes[4] = { 2.0, 3.6, 6.2, 22.0 };
        const char *captureNames[4] = {
            "shot_intro_2_0s.png",
            "shot_star_3_6s.png",
            "shot_hero_6_2s.png",
            "shot_orbit_22_0s.png"
        };
        int nextCap = 0;
        const float fixedDt = 1.0f / 60.0f;
        double startWall = GetTime();
        int frames = 0;

        while (!WindowShouldClose() && nextCap < 4)
        {
            elapsedSec += (double)fixedDt;
            Camera3D cam = ComputeOrbitalCamera(&cfg, elapsedSec);
            ParticleSystemUpdate(&particles, &tree, &cfg, fixedDt, (float)elapsedSec);
            CardRendererDrawFrame(&renderer, &cfg, &assets, &tree, &env, &particles, cam, (float)elapsedSec);
            frames++;

            if (elapsedSec >= captureTimes[nextCap])
            {
                char outPath[512];
                snprintf(outPath, sizeof(outPath), "%s/%s", verifyOutDir, captureNames[nextCap]);
                TakeScreenshot(outPath);
                nextCap++;
            }
        }
        double totalWall = GetTime() - startWall;
        printf("VERIFY_DONE frames=%d wall_sec=%.3f avg_fps=%.1f tree_verts=%d tree_lights=%d\n",
               frames, totalWall, (totalWall > 0.001) ? ((double)frames / totalWall) : 0.0,
               tree.foliageMesh.vertexCount, tree.lightCount);
    }
    else
    {
        while (!WindowShouldClose())
        {
            float dt = GetFrameTime();
            if (dt > 0.1f) dt = 0.1f;
            if (dt < 0.0f) dt = 0.0f;
            elapsedSec += (double)dt;

            Camera3D cam = ComputeOrbitalCamera(&cfg, elapsedSec);
            ParticleSystemUpdate(&particles, &tree, &cfg, dt, (float)elapsedSec);
            CardRendererDrawFrame(&renderer, &cfg, &assets, &tree, &env, &particles, cam, (float)elapsedSec);
        }
    }

    CardRendererUnload(&renderer);
    ParticleSystemUnload(&particles);
    CardEnvironmentUnload(&env);
    TreeSceneUnload(&tree);
    CardAssetsUnload(&assets);
    CloseWindow();

    return 0;
}
