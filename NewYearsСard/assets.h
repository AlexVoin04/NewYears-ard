#ifndef CARD_ASSETS_H
#define CARD_ASSETS_H

#include "raylib.h"
#include "config.h"

typedef struct CardAssets {
    Texture2D pineFrondTex;
    Texture2D snowDiscTex;
    Texture2D starFlareTex;
    Texture2D softSparkTex;
    Font greetingFont;
    bool fontLoadedFromDisk;
} CardAssets;

/* Resolves relative asset/shader path across IDE working dir, executable dir, and repo root. */
bool CardResolveAssetPath(const char *relPath, char *outPath, int outSize);

/* Loads font and generates high-resolution procedural textures for foliage and particles. */
CardAssets CardAssetsLoad(const CardConfig *cfg);

/* Unloads all GPU textures and fonts held by CardAssets. */
void CardAssetsUnload(CardAssets *assets);

#endif /* CARD_ASSETS_H */
