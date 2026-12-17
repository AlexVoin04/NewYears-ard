#include "assets.h"
#include "raymath.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned int HashU32(unsigned int x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float HashFloat(unsigned int seed)
{
    return (float)(HashU32(seed) & 0x00FFFFFFu) / (float)0x01000000u;
}

static float Clamp01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static float SmoothStep(float e0, float e1, float x)
{
    float t = Clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

static float DistToSegment2D(float px, float py, float ax, float ay, float bx, float by, float *outT)
{
    float abx = bx - ax;
    float aby = by - ay;
    float apx = px - ax;
    float apy = py - ay;
    float denom = abx * abx + aby * aby;
    float t = (denom > 1e-8f) ? Clamp01((apx * abx + apy * aby) / denom) : 0.0f;
    if (outT) *outT = t;
    float cx = ax + abx * t;
    float cy = ay + aby * t;
    float dx = px - cx;
    float dy = py - cy;
    return sqrtf(dx * dx + dy * dy);
}

typedef struct NeedleStroke {
    float x0, y0;
    float x1, y1;
    float widthBase;
    float widthTip;
    float shade;
    float frost;
    unsigned char isWood;
} NeedleStroke;

static void PaintStroke(
    float *accumR, float *accumG, float *accumB, float *accumA,
    int size, const NeedleStroke *s)
{
    float pad = fmaxf(s->widthBase, s->widthTip) + 2.5f;
    int minX = (int)floorf(fminf(s->x0, s->x1) - pad);
    int maxX = (int)ceilf(fmaxf(s->x0, s->x1) + pad);
    int minY = (int)floorf(fminf(s->y0, s->y1) - pad);
    int maxY = (int)ceilf(fmaxf(s->y0, s->y1) + pad);

    if (minX < 0) minX = 0;
    if (minY < 0) minY = 0;
    if (maxX >= size) maxX = size - 1;
    if (maxY >= size) maxY = size - 1;

    for (int y = minY; y <= maxY; y++)
    {
        for (int x = minX; x <= maxX; x++)
        {
            float t = 0.0f;
            float dist = DistToSegment2D((float)x + 0.5f, (float)y + 0.5f, s->x0, s->y0, s->x1, s->y1, &t);
            float halfW = s->widthBase * (1.0f - t) + s->widthTip * t;
            float cov = 1.0f - SmoothStep(halfW - 0.85f, halfW + 0.85f, dist);
            if (cov <= 0.001f) continue;

            float r, g, b;
            if (s->isWood)
            {
                r = 0.24f * s->shade;
                g = 0.16f * s->shade;
                b = 0.10f * s->shade;
            }
            else
            {
                /* Rich spruce needle palette: deep base -> emerald shaft -> subtle tip highlight */
                float tipFactor = SmoothStep(0.45f, 1.0f, t);
                float baseDark = 0.55f + 0.45f * SmoothStep(0.0f, 0.35f, t);
                float ridge = 1.0f - 0.25f * Clamp01(dist / fmaxf(halfW, 0.1f));
                float light = baseDark * s->shade * ridge;

                r = (0.14f + 0.18f * tipFactor) * light;
                g = (0.48f + 0.34f * tipFactor) * light;
                b = (0.26f + 0.20f * tipFactor) * light;

                if (s->frost > 0.0f)
                {
                    float fAmt = s->frost * SmoothStep(0.62f, 1.0f, t) * 0.42f;
                    r = r * (1.0f - fAmt) + 0.72f * fAmt;
                    g = g * (1.0f - fAmt) + 0.82f * fAmt;
                    b = b * (1.0f - fAmt) + 0.92f * fAmt;
                }
            }

            int idx = y * size + x;
            float invA = 1.0f - cov;
            accumR[idx] = accumR[idx] * invA + r * cov;
            accumG[idx] = accumG[idx] * invA + g * cov;
            accumB[idx] = accumB[idx] * invA + b * cov;
            accumA[idx] = accumA[idx] * invA + cov;
        }
    }
}

static Texture2D GeneratePineFrondTexture(void)
{
    const int size = 512;
    const int pixelCount = size * size;
    float *accumR = (float *)calloc((size_t)pixelCount, sizeof(float));
    float *accumG = (float *)calloc((size_t)pixelCount, sizeof(float));
    float *accumB = (float *)calloc((size_t)pixelCount, sizeof(float));
    float *accumA = (float *)calloc((size_t)pixelCount, sizeof(float));
    Color *pixels = (Color *)MemAlloc((unsigned int)(pixelCount * sizeof(Color)));

    if (!accumR || !accumG || !accumB || !accumA || !pixels)
    {
        free(accumR); free(accumG); free(accumB); free(accumA);
        if (pixels) MemFree(pixels);
        Image fallback = GenImageColor(4, 4, DARKGREEN);
        Texture2D tex = LoadTextureFromImage(fallback);
        UnloadImage(fallback);
        return tex;
    }

    /* Pre-fill RGB with deep emerald so mipmaps and alpha edges never fringe black */
    for (int i = 0; i < pixelCount; i++)
    {
        accumR[i] = 0.08f;
        accumG[i] = 0.30f;
        accumB[i] = 0.16f;
        accumA[i] = 0.0f;
    }

    /* Generate a main shoot + two lateral sub-shoots for a lush spruce bough spray */
    /* UV convention: v=0 at base of stem (bottom of image y=size-1), v=1 at tip (y=0) */
    const float stemStartX = size * 0.50f;
    const float stemStartY = size * 0.97f;
    const float stemEndY = size * 0.07f;

    /* 1. Paint back-layer darker pine needles along main stem & two lateral sub-twigs */
    unsigned int seed = 41001u;
    for (int pass = 0; pass < 3; pass++)
    {
        int count = (pass == 0) ? 185 : ((pass == 1) ? 175 : 135);
        for (int i = 0; i < count; i++)
        {
            float t = 0.04f + 0.92f * ((float)i / (float)(count - 1));
            float jitter = (HashFloat(seed++) - 0.5f) * 0.018f;
            float u = Clamp01(t + jitter);

            /* Subtle natural curve along main shoot */
            float stemX = stemStartX + sinf(u * 3.1f) * 6.0f;
            float stemY = stemStartY + (stemEndY - stemStartY) * u;

            float side = (i % 2 == 0) ? -1.0f : 1.0f;
            if (pass == 2 && (i % 5 == 0)) side *= 0.25f; /* Center forward needles */

            /* Envelope: narrower near base and tip, spiky feathered outer silhouette */
            float env = sinf(u * PI * 0.92f + 0.18f);
            float baseLen = size * (0.09f + 0.27f * env) * (0.68f + 0.54f * HashFloat(seed++));
            float angle = side * (0.42f + 0.48f * (1.0f - u) + (HashFloat(seed++) - 0.5f) * 0.28f);

            /* Curve upwards toward tip (-Y in image space) */
            float dx = sinf(angle) * baseLen;
            float dy = -cosf(angle) * baseLen;

            NeedleStroke ns = { 0 };
            ns.x0 = stemX;
            ns.y0 = stemY;
            ns.x1 = stemX + dx;
            ns.y1 = stemY + dy;
            ns.widthBase = (pass == 0) ? 1.8f : 1.45f;
            ns.widthTip = 0.28f;
            ns.shade = (pass == 0) ? (0.50f + 0.18f * HashFloat(seed++))
                                   : (0.74f + 0.34f * HashFloat(seed++));
            ns.frost = (pass == 2 && HashFloat(seed++) > 0.65f) ? HashFloat(seed++) : 0.0f;
            ns.isWood = 0;
            PaintStroke(accumR, accumG, accumB, accumA, size, &ns);
        }

        /* Add two lateral sub-twig clusters on lower/mid stem for rich branching silhouette */
        for (int b = 0; b < 2; b++)
        {
            float bSide = (b == 0) ? -1.0f : 1.0f;
            float attachU = (b == 0) ? 0.30f : 0.46f;
            float bx0 = stemStartX + sinf(attachU * 3.1f) * 6.0f;
            float by0 = stemStartY + (stemEndY - stemStartY) * attachU;
            float bAng = bSide * 0.72f;
            float bLen = size * 0.29f;
            float bx1 = bx0 + sinf(bAng) * bLen;
            float by1 = by0 - cosf(bAng) * bLen;

            int subCount = 58;
            for (int j = 0; j < subCount; j++)
            {
                float su = (float)j / (float)(subCount - 1);
                float sx = bx0 + (bx1 - bx0) * su;
                float sy = by0 + (by1 - by0) * su;
                float sSide = (j % 2 == 0) ? -1.0f : 1.0f;
                float nAng = bAng + sSide * (0.48f + 0.25f * (1.0f - su));
                float nLen = size * (0.06f + 0.11f * sinf(su * PI * 0.88f + 0.25f));
                nLen *= (0.8f + 0.35f * HashFloat(seed++));

                NeedleStroke ns = { 0 };
                ns.x0 = sx;
                ns.y0 = sy;
                ns.x1 = sx + sinf(nAng) * nLen;
                ns.y1 = sy - cosf(nAng) * nLen;
                ns.widthBase = 1.65f;
                ns.widthTip = 0.36f;
                ns.shade = (pass == 0) ? 0.56f : (0.74f + 0.28f * HashFloat(seed++));
                ns.frost = (pass == 2 && HashFloat(seed++) > 0.72f) ? 0.65f : 0.0f;
                ns.isWood = 0;
                PaintStroke(accumR, accumG, accumB, accumA, size, &ns);
            }

            if (pass == 1)
            {
                NeedleStroke wood = { bx0, by0, bx1 * 0.96f + bx0 * 0.04f, by1 * 0.96f + by0 * 0.04f, 2.4f, 0.8f, 0.85f, 0.0f, 1 };
                PaintStroke(accumR, accumG, accumB, accumA, size, &wood);
            }
        }

        /* Paint central woody stem between pass 0 and pass 1 */
        if (pass == 0)
        {
            for (int seg = 0; seg < 12; seg++)
            {
                float u0 = (float)seg / 12.0f;
                float u1 = (float)(seg + 1) / 12.0f;
                NeedleStroke wood = {
                    stemStartX + sinf(u0 * 3.1f) * 6.0f,
                    stemStartY + (stemEndY - stemStartY) * u0,
                    stemStartX + sinf(u1 * 3.1f) * 6.0f,
                    stemStartY + (stemEndY - stemStartY) * u1,
                    3.8f * (1.0f - u0) + 1.0f * u0,
                    3.8f * (1.0f - u1) + 1.0f * u1,
                    0.85f, 0.0f, 1
                };
                PaintStroke(accumR, accumG, accumB, accumA, size, &wood);
            }
        }
    }

    for (int i = 0; i < pixelCount; i++)
    {
        float a = Clamp01(accumA[i]);
        /* Normalize accumulated color slightly where alpha > 0 */
        float r = Clamp01(accumR[i]);
        float g = Clamp01(accumG[i]);
        float b = Clamp01(accumB[i]);
        pixels[i].r = (unsigned char)(r * 255.0f);
        pixels[i].g = (unsigned char)(g * 255.0f);
        pixels[i].b = (unsigned char)(b * 255.0f);
        pixels[i].a = (unsigned char)(a * 255.0f);
    }

    Image img = {
        .data = pixels,
        .width = size,
        .height = size,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    ImageMipmaps(&img);
    Texture2D tex = LoadTextureFromImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_ANISOTROPIC_16X);
    SetTextureWrap(tex, TEXTURE_WRAP_CLAMP);

    UnloadImage(img);
    free(accumR);
    free(accumG);
    free(accumB);
    free(accumA);
    return tex;
}

static Texture2D GenerateSnowDiscTexture(void)
{
    const int size = 256;
    Color *pixels = (Color *)MemAlloc((unsigned int)(size * size * sizeof(Color)));
    if (!pixels)
    {
        Image fallback = GenImageColor(4, 4, WHITE);
        Texture2D tex = LoadTextureFromImage(fallback);
        UnloadImage(fallback);
        return tex;
    }

    float half = (float)size * 0.5f;
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            float dx = ((float)x + 0.5f - half) / half;
            float dy = ((float)y + 0.5f - half) / half;
            float r = sqrtf(dx * dx + dy * dy);

            /* Silky smooth circular optical snowflake / bokeh falloff */
            float core = expf(-r * r * 5.2f);
            float disc = (1.0f - SmoothStep(0.30f, 0.94f, r));
            float alpha = Clamp01(core * 0.60f + disc * 0.44f);
            alpha *= (1.0f - SmoothStep(0.86f, 1.0f, r));

            pixels[y * size + x] = (Color){ 246, 250, 255, (unsigned char)(alpha * 255.0f) };
        }
    }

    Image img = {
        .data = pixels,
        .width = size,
        .height = size,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    ImageMipmaps(&img);
    Texture2D tex = LoadTextureFromImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(tex, TEXTURE_WRAP_CLAMP);
    UnloadImage(img);
    return tex;
}

static Texture2D GenerateStarFlareTexture(void)
{
    const int size = 256;
    Color *pixels = (Color *)MemAlloc((unsigned int)(size * size * sizeof(Color)));
    if (!pixels)
    {
        Image fallback = GenImageColor(4, 4, WHITE);
        Texture2D tex = LoadTextureFromImage(fallback);
        UnloadImage(fallback);
        return tex;
    }

    float half = (float)size * 0.5f;
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            float dx = ((float)x + 0.5f - half) / half;
            float dy = ((float)y + 0.5f - half) / half;
            float r = sqrtf(dx * dx + dy * dy);
            float edgeFade = 1.0f - SmoothStep(0.72f, 1.0f, r);

            /* Crisp pinpoint core + tight warm halo + slender optical diffraction spikes */
            float core = expf(-r * r * 78.0f);
            float halo = expf(-r * r * 12.0f) * 0.34f;

            float spikeH = expf(-fabsf(dy) * 58.0f) * expf(-fabsf(dx) * 3.8f);
            float spikeV = expf(-fabsf(dx) * 58.0f) * expf(-fabsf(dy) * 3.8f);

            float u = (dx + dy) * 0.70710678f;
            float v = (dx - dy) * 0.70710678f;
            float diag1 = expf(-fabsf(u) * 72.0f) * expf(-fabsf(v) * 6.5f) * 0.34f;
            float diag2 = expf(-fabsf(v) * 72.0f) * expf(-fabsf(u) * 6.5f) * 0.34f;

            float intensity = Clamp01((core + halo + (spikeH + spikeV) * 0.72f + diag1 + diag2) * edgeFade);
            unsigned char c = (unsigned char)(intensity * 255.0f);
            pixels[y * size + x] = (Color){ c, c, c, 255 };
        }
    }

    Image img = {
        .data = pixels,
        .width = size,
        .height = size,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    ImageMipmaps(&img);
    Texture2D tex = LoadTextureFromImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(tex, TEXTURE_WRAP_CLAMP);
    UnloadImage(img);
    return tex;
}

static Texture2D GenerateSoftSparkTexture(void)
{
    const int size = 128;
    Color *pixels = (Color *)MemAlloc((unsigned int)(size * size * sizeof(Color)));
    if (!pixels)
    {
        Image fallback = GenImageColor(4, 4, WHITE);
        Texture2D tex = LoadTextureFromImage(fallback);
        UnloadImage(fallback);
        return tex;
    }

    float half = (float)size * 0.5f;
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            float dx = ((float)x + 0.5f - half) / half;
            float dy = ((float)y + 0.5f - half) / half;
            float r = sqrtf(dx * dx + dy * dy);
            float edgeFade = 1.0f - SmoothStep(0.70f, 1.0f, r);
            float val = Clamp01((expf(-r * r * 18.0f) * 0.85f + expf(-r * r * 4.8f) * 0.40f) * edgeFade);
            unsigned char c = (unsigned char)(val * 255.0f);
            pixels[y * size + x] = (Color){ c, c, c, 255 };
        }
    }

    Image img = {
        .data = pixels,
        .width = size,
        .height = size,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    ImageMipmaps(&img);
    Texture2D tex = LoadTextureFromImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(tex, TEXTURE_WRAP_CLAMP);
    UnloadImage(img);
    return tex;
}

bool CardResolveAssetPath(const char *relPath, char *outPath, int outSize)
{
    if (!relPath || !outPath || outSize <= 0) return false;

    const char *appDir = GetApplicationDirectory();
    const char *candidates[6] = {
        "%s",
        "%s%s",
        "%s..\\%s",
        "%s..\\..\\%s",
        "%s..\\..\\NewYears\xD0\xA1" "ard\\%s",
        "NewYears\xD0\xA1" "ard\\%s"
    };

    for (int i = 0; i < 6; i++)
    {
        if (i == 0 || i == 5)
        {
            snprintf(outPath, (size_t)outSize, candidates[i], relPath);
        }
        else
        {
            snprintf(outPath, (size_t)outSize, candidates[i], appDir ? appDir : "", relPath);
        }
        if (FileExists(outPath)) return true;
    }

    snprintf(outPath, (size_t)outSize, "%s", relPath);
    return false;
}

CardAssets CardAssetsLoad(const CardConfig *cfg)
{
    CardAssets assets = { 0 };

    assets.pineFrondTex = GeneratePineFrondTexture();
    assets.snowDiscTex = GenerateSnowDiscTexture();
    assets.starFlareTex = GenerateStarFlareTexture();
    assets.softSparkTex = GenerateSoftSparkTexture();

    char fontPath[512] = { 0 };
    if (CardResolveAssetPath(cfg->fontFileName, fontPath, sizeof(fontPath)))
    {
        assets.greetingFont = LoadFontEx(fontPath, cfg->fontRasterSize, NULL, 0);
        if (IsFontValid(assets.greetingFont) && assets.greetingFont.texture.id > 0)
        {
            GenTextureMipmaps(&assets.greetingFont.texture);
            SetTextureFilter(assets.greetingFont.texture, TEXTURE_FILTER_TRILINEAR);
            assets.fontLoadedFromDisk = true;
        }
    }

    if (!assets.fontLoadedFromDisk)
    {
        assets.greetingFont = GetFontDefault();
        SetTextureFilter(assets.greetingFont.texture, TEXTURE_FILTER_BILINEAR);
    }

    return assets;
}

void CardAssetsUnload(CardAssets *assets)
{
    if (!assets) return;
    if (assets->pineFrondTex.id > 0) UnloadTexture(assets->pineFrondTex);
    if (assets->snowDiscTex.id > 0) UnloadTexture(assets->snowDiscTex);
    if (assets->starFlareTex.id > 0) UnloadTexture(assets->starFlareTex);
    if (assets->softSparkTex.id > 0) UnloadTexture(assets->softSparkTex);
    if (assets->fontLoadedFromDisk && assets->greetingFont.texture.id > 0)
    {
        UnloadFont(assets->greetingFont);
    }
    memset(assets, 0, sizeof(*assets));
}
