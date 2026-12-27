#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

struct Image {
    int w = 0, h = 0;
    bool hasAlpha = false;
    std::vector<unsigned char> px; // 4 bytes per pixel, RGBA
};

// Minimal TGA writer (uncompressed 24-bit, top-left origin). Input RGBA.
inline bool saveTGA(const std::string& path, int w, int h, const unsigned char* rgba) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    unsigned char header[18] = {};
    header[2] = 2;
    header[12] = w & 0xFF; header[13] = (w >> 8) & 0xFF;
    header[14] = h & 0xFF; header[15] = (h >> 8) & 0xFF;
    header[16] = 24;
    header[17] = 0x20; // top-left origin
    bool ok = std::fwrite(header, 1, 18, f) == 18;
    std::vector<unsigned char> bgr((size_t)w * h * 3);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        bgr[i * 3 + 0] = rgba[i * 4 + 2];
        bgr[i * 3 + 1] = rgba[i * 4 + 1];
        bgr[i * 3 + 2] = rgba[i * 4 + 0];
    }
    ok = ok && std::fwrite(bgr.data(), 3, (size_t)w * h, f) == (size_t)w * h;
    std::fclose(f);
    return ok;
}

// Minimal TGA reader: uncompressed (type 2) or RLE (type 10) true-color,
// 24/32-bit, любой origin.
inline bool loadTGA(const std::string& path, Image& img, bool binaryAlpha = true) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    unsigned char h[18];
    if (std::fread(h, 1, 18, f) != 18) { std::fclose(f); return false; }
    int idLen = h[0], type = h[2];
    int w = h[12] | (h[13] << 8), ht = h[14] | (h[15] << 8);
    int bpp = h[16];
    if ((type != 2 && type != 10) || (bpp != 24 && bpp != 32) || w <= 0 || ht <= 0) {
        std::fclose(f);
        return false;
    }
    std::fseek(f, idLen, SEEK_CUR);
    int step = bpp / 8;
    std::vector<unsigned char> raw((size_t)w * ht * step);
    size_t pixelsRead = 0;

    if (type == 2) {
        if (std::fread(raw.data(), step, (size_t)w * ht, f) != (size_t)w * ht) {
            std::fclose(f);
            return false;
        }
        pixelsRead = (size_t)w * ht;
    } else { // RLE: пакеты по 1 байту счётчика + пиксели
        while (pixelsRead < (size_t)w * ht) {
            int cb = std::fgetc(f);
            if (cb == EOF) break;
            int count = (cb & 0x80) ? (cb - 127) : (cb + 1); // run / raw
            if (cb & 0x80) { // пиксель повторяется count раз
                unsigned char px[4] = {};
                if (std::fread(px, 1, step, f) != (size_t)step) break;
                for (int i = 0; i < count && pixelsRead < (size_t)w * ht; i++)
                    std::memcpy(&raw[pixelsRead++ * step], px, step);
            } else { // count пикселей подряд
                for (int i = 0; i < count && pixelsRead < (size_t)w * ht; i++)
                    if (std::fread(&raw[pixelsRead * step], 1, step, f) != (size_t)step) {
                        pixelsRead = (size_t)w * ht;
                        break;
                    } else pixelsRead++;
            }
        }
        if (pixelsRead < (size_t)w * ht) { std::fclose(f); return false; }
    }
    std::fclose(f);

    bool topOrigin = (h[17] & 0x20) != 0;
    img.w = w; img.h = ht;
    img.hasAlpha = step == 4;
    img.px.resize((size_t)w * ht * 4);
    for (int y = 0; y < ht; y++) {
        int sy = topOrigin ? y : ht - 1 - y;
        for (int x = 0; x < w; x++) {
            const unsigned char* s = &raw[((size_t)sy * w + x) * step];
            unsigned char* d = &img.px[((size_t)y * w + x) * 4];
            d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; // BGR -> RGB
            // Усиление альфы: только 0 или 255, иначе мипы «съедают» листву
            // на расстоянии и карточки превращаются в тонкие полосы.
            d[3] = step == 3 ? 255 : !binaryAlpha ? s[3] : (s[3] >= 128 ? 255 : 0);
        }
    }
    return true;
}

// Deterministic PRNG so procedural skins are stable between runs.
inline unsigned skinRand(unsigned& state) {
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

// Value-noise texture: base color with soft random variation.
inline Image makeNoiseSkin(int size, unsigned char r, unsigned char g, unsigned char b,
                           int variance, unsigned seed) {
    Image img;
    img.w = img.h = size;
    img.px.resize((size_t)size * size * 4);
    unsigned state = seed ? seed : 1;
    std::vector<int> v(size * size);
    for (auto& c : v) c = (int)(skinRand(state) % (unsigned)(variance * 2 + 1)) - variance;
    for (int pass = 0; pass < 2; pass++) { // box blur for softness
        std::vector<int> src = v;
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++) {
                int sum = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        sum += src[((y + dy + size) % size) * size + ((x + dx + size) % size)];
                v[y * size + x] = sum / 9;
            }
    }
    for (int i = 0; i < size * size; i++) {
        int n = v[i];
        img.px[i * 4 + 0] = (unsigned char)std::min(255, std::max(0, (int)r + n));
        img.px[i * 4 + 1] = (unsigned char)std::min(255, std::max(0, (int)g + n));
        img.px[i * 4 + 2] = (unsigned char)std::min(255, std::max(0, (int)b + n));
        img.px[i * 4 + 3] = 255;
    }
    return img;
}

// Plank/crate pattern: horizontal boards with dark seams and frame border.
inline Image makePlankSkin(int size, unsigned char r, unsigned char g, unsigned char b,
                           unsigned seed) {
    Image img = makeNoiseSkin(size, r, g, b, 14, seed);
    int boards = 5;
    int seam = size / 48 + 1;
    for (int y = 0; y < size; y++) {
        int band = (y * boards) / size;
        int inBand = (y * boards) % size;
        bool isSeam = inBand < seam;
        int shade = (band % 2 == 0) ? 10 : -8;
        int frame = size / 14;
        bool isFrame = y < frame || y >= size - frame;
        for (int x = 0; x < size; x++) {
            bool border = isFrame || x < frame || x >= size - frame;
            unsigned char* p = &img.px[((size_t)y * size + x) * 4];
            for (int c = 0; c < 3; c++) {
                int v = p[c] + shade;
                if (isSeam) v -= 45;
                if (border) v = (p[c] * 2 + 40) / 3;
                p[c] = (unsigned char)std::min(255, std::max(0, v));
            }
        }
    }
    return img;
}

// Small transparent weed clump for crossed cards in the terrain.
// Blade color varies across the strip and fades to a dark root at v=0.
inline Image makeGrassSkin() {
    Image img{128,128,false,{}};
    img.px.resize(img.w*img.h*4);
    unsigned seed=3921;
    for (int x=0;x<img.w;x++) {
        float dry=.5f+.45f*std::sin(x*.14f);
        float shade=.86f+float(skinRand(seed)%30)/100.f;
        for (int y=0;y<img.h;y++) {
            float t=float(y)/(img.h-1);
            float light=shade*(.42f+.66f*t);
            auto* p=&img.px[(y*img.w+x)*4];
            p[0]=(61+dry*86)*light;
            p[1]=(82+dry*42)*light;
            p[2]=(38+dry*23)*light;
            p[3]=255;
        }
    }
    return img;
}
