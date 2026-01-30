#ifndef DRAW_UTILS_H
#define DRAW_UTILS_H

#include <vector>
#include <string>
#include "imstb_truetype.h"
#include "AppState.h"

// Read font file from disk
std::vector<char> read_font_file(const std::string& path);

// Core blending function
void blend_pixel(unsigned char* dst, unsigned char r, unsigned char g, unsigned char b, unsigned char a);

// Robust text drawing with clipping
void my_drawText_clipped(unsigned char* data, int width, int height, int x, int y,
                         const char* text, stbtt_fontinfo* font_info, float font_size,
                         unsigned char r, unsigned char g, unsigned char b, unsigned char a);

// Robust line drawing with clipping
void my_drawLine_clipped(unsigned char* data, int width, int height,
                         int x0, int y0, int x1, int y1,
                         unsigned char r, unsigned char g, unsigned char b, unsigned char a,
                         int thickness);

// Draw Vertical Scale Marker (Y-Axis)
void drawVerticalScaleMarker(
    unsigned char* data, int width, int height,
    const YAxisMarker& marker,
    stbtt_fontinfo* font_info, float scale_factor,
    int offset_x, int offset_y
);

#endif // DRAW_UTILS_H
