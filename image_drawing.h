#ifndef IMAGE_DRAWING_H
#define IMAGE_DRAWING_H

#include <vector>
#include <string>
#include <fstream>
#include <iostream>
#include <algorithm> // For std::min/max
#include <cmath>     // For std::abs

#include "imstb_truetype.h"

// Helper to read a font file into a buffer
static std::vector<char> read_font_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        std::cerr << "Error: Could not open font file: " << path << std::endl;
        return {};
    }
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::vector<char> buffer(size);
    if (!file.read(buffer.data(), size)) {
        std::cerr << "Error: Could not read font file: " << path << std::endl;
        return {};
    }
    return buffer;
}

// Function to draw text onto an image buffer
static void drawText(
    unsigned char* image_data, int image_w, int image_h,
    int x, int y,
    const char* text,
    stbtt_fontinfo* font, float font_size,
    unsigned char r, unsigned char g, unsigned char b, unsigned char a
) {
    if (!image_data || !text || !font) return;

    float scale = stbtt_ScaleForPixelHeight(font, font_size);
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(font, &ascent, &descent, &lineGap);

    int current_x = 0;
    const char* p = text;
    while (*p) {
        int advance, lsb;
        stbtt_GetCodepointHMetrics(font, *p, &advance, &lsb);

        int c_x1, c_y1, c_x2, c_y2;
        stbtt_GetCodepointBitmapBox(font, *p, scale, scale, &c_x1, &c_y1, &c_x2, &c_y2);

        int bm_w = c_x2 - c_x1;
        int bm_h = c_y2 - c_y1;

        std::vector<unsigned char> bitmap(bm_w * bm_h);
        stbtt_MakeCodepointBitmap(font, bitmap.data(), bm_w, bm_h, bm_w, scale, scale, *p);

        for (int row = 0; row < bm_h; ++row) {
            for (int col = 0; col < bm_w; ++col) {
                int target_x = x + current_x + c_x1;
                int target_y = y + (int)(ascent * scale) + c_y1 + row;

                if (target_x >= 0 && target_x < image_w && target_y >= 0 && target_y < image_h) {
                    unsigned char alpha_val = bitmap[row * bm_w + col];
                    if (alpha_val > 0) {
                        unsigned char* pixel = image_data + (target_y * image_w + target_x) * 4;
                        float alpha_f = (float)alpha_val / 255.0f * ((float)a / 255.0f);
                        pixel[0] = (unsigned char)((1.0f - alpha_f) * pixel[0] + alpha_f * r);
                        pixel[1] = (unsigned char)((1.0f - alpha_f) * pixel[1] + alpha_f * g);
                        pixel[2] = (unsigned char)((1.0f - alpha_f) * pixel[2] + alpha_f * b);
                        pixel[3] = (unsigned char)((1.0f - alpha_f) * pixel[3] + alpha_f * a); // Blend alpha too
                    }
                }
            }
        }

        current_x += (int)(advance * scale);
        if (*(p + 1)) {
            current_x += (int)(scale * stbtt_GetCodepointKernAdvance(font, *p, *(p + 1)));
        }
        p++;
    }
}


// Function to draw a line onto an image buffer (Bresenham's algorithm)
static void drawLine(
    unsigned char* image_data, int image_w, int image_h,
    int x0, int y0, int x1, int y1,
    unsigned char r, unsigned char g, unsigned char b, unsigned char a,
    int thickness
) {
    if (!image_data) return;

    auto plot = [&](int x, int y, float brightness) {
        if (x >= 0 && x < image_w && y >= 0 && y < image_h) {
            unsigned char* p = image_data + (y * image_w + x) * 4;
            float alpha_f = brightness * ((float)a / 255.0f);
            p[0] = (unsigned char)((1.0f - alpha_f) * p[0] + alpha_f * r);
            p[1] = (unsigned char)((1.0f - alpha_f) * p[1] + alpha_f * g);
            p[2] = (unsigned char)((1.0f - alpha_f) * p[2] + alpha_f * b);
            p[3] = (unsigned char)((1.0f - alpha_f) * p[3] + alpha_f * a);
        }
    };

    auto draw_thick_line = [&](int x0, int y0, int x1, int y1) {
        int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy, e2;

        for (;;) {
            for (int i = -thickness / 2; i <= (thickness + 1) / 2; ++i) {
                if (dx > -dy) plot(x0, y0 + i, 1.0f);
                else plot(x0 + i, y0, 1.0f);
            }
            if (x0 == x1 && y0 == y1) break;
            e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    };

    draw_thick_line(x0, y0, x1, y1);
}

#endif // IMAGE_DRAWING_H
