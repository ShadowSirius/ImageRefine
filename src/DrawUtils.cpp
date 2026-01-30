#include "DrawUtils.h"
#include <fstream>
#include <iostream>
#include <cmath>
#include <algorithm>

std::vector<char> read_font_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        if (!path.empty())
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

void blend_pixel(unsigned char* dst, unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    if (a == 0) return;
    if (a == 255) {
        dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = 255;
        return;
    }
    float alpha = a / 255.0f;
    float inv_alpha = 1.0f - alpha;
    dst[0] = (unsigned char)(dst[0] * inv_alpha + r * alpha);
    dst[1] = (unsigned char)(dst[1] * inv_alpha + g * alpha);
    dst[2] = (unsigned char)(dst[2] * inv_alpha + b * alpha);
    dst[3] = 255; // Assume final destination is always opaque
}

void my_drawText_clipped(unsigned char* data, int width, int height, int x, int y, const char* text, stbtt_fontinfo* font_info, float font_size, unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    if (!text || !font_info || a == 0) return;

    float scale = stbtt_ScaleForPixelHeight(font_info, font_size);
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(font_info, &ascent, &descent, &lineGap);
    int baseline = (int)(ascent * scale);

    int current_x = x;
    const char* ptr = text;
    while (*ptr) {
        int advance, lsb;
        stbtt_GetCodepointHMetrics(font_info, *ptr, &advance, &lsb);

        int c_x1, c_y1, c_x2, c_y2;
        stbtt_GetCodepointBitmapBox(font_info, *ptr, scale, scale, &c_x1, &c_y1, &c_x2, &c_y2);

        int bm_w = c_x2 - c_x1;
        int bm_h = c_y2 - c_y1;
        std::vector<unsigned char> bitmap(bm_w * bm_h);
        stbtt_MakeCodepointBitmap(font_info, bitmap.data(), bm_w, bm_h, bm_w, scale, scale, *ptr);

        for (int j = 0; j < bm_h; ++j) {
            for (int i = 0; i < bm_w; ++i) {
                int final_x = current_x + c_x1 + i;
                int final_y = y + baseline + c_y1 + j;

                // Pixel-level clipping check
                if (final_x >= 0 && final_x < width && final_y >= 0 && final_y < height) {
                    unsigned char glyph_alpha = bitmap[j * bm_w + i];
                    if (glyph_alpha > 0) {
                        float final_alpha_f = (glyph_alpha / 255.0f) * (a / 255.0f);
                        unsigned char final_alpha = (unsigned char)(final_alpha_f * 255);
                        blend_pixel(&data[(final_y * width + final_x) * 4], r, g, b, final_alpha);
                    }
                }
            }
        }
        current_x += (int)(advance * scale);
        ptr++;
    }
}

void my_drawLine_clipped(unsigned char* data, int width, int height, int x0, int y0, int x1, int y1, unsigned char r, unsigned char g, unsigned char b, unsigned char a, int thickness) {
    if (a == 0) return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;

    auto set_pixel = [&](int x, int y) {
        if (x >= 0 && x < width && y >= 0 && y < height) {
            blend_pixel(&data[(y * width + x) * 4], r, g, b, a);
        }
    };

    while (true) {
        for (int i = -thickness / 2; i <= thickness / 2; ++i) {
            if (dx > -dy) set_pixel(x0, y0 + i);
            else set_pixel(x0 + i, y0);
        }
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void drawVerticalScaleMarker(
    unsigned char* data, int width, int height,
    const YAxisMarker& marker,
    stbtt_fontinfo* font_info, float scale_factor,
    int offset_x, int offset_y
) {
    // Calculate scaled properties
    float scaled_font_size = marker.font_size * scale_factor;
    int thickness = std::max(1, (int)(marker.thickness * scale_factor));
    int x = (int)(marker.start_pos_px.x * scale_factor) + offset_x;
    int y_start = (int)(marker.start_pos_px.y * scale_factor) + offset_y;
    int h_scaled = (int)(marker.height_px * scale_factor);
    int y_end = y_start + h_scaled;

    unsigned char r = (unsigned char)(marker.color.x * 255);
    unsigned char g = (unsigned char)(marker.color.y * 255);
    unsigned char b = (unsigned char)(marker.color.z * 255);
    unsigned char a = (unsigned char)(marker.color.w * 255);

    // Draw Main Vertical Line
    my_drawLine_clipped(data, width, height, x, y_start, x, y_end, r, g, b, a, thickness);

    // Draw Caps (Top and Bottom Horizontal lines)
    int cap_size = std::max(5, (int)(5 * scale_factor));
    my_drawLine_clipped(data, width, height, x - cap_size, y_start, x + cap_size, y_start, r, g, b, a, thickness);
    my_drawLine_clipped(data, width, height, x - cap_size, y_end, x + cap_size, y_end, r, g, b, a, thickness);

    // Draw Arrows if enabled
    if (marker.show_arrows) {
        int arrow_size = std::max(5, (int)(6 * scale_factor));
        // Up Arrow
        my_drawLine_clipped(data, width, height, x, y_start, x - arrow_size, y_start + arrow_size, r, g, b, a, thickness);
        my_drawLine_clipped(data, width, height, x, y_start, x + arrow_size, y_start + arrow_size, r, g, b, a, thickness);
        // Down Arrow
        my_drawLine_clipped(data, width, height, x, y_end, x - arrow_size, y_end - arrow_size, r, g, b, a, thickness);
        my_drawLine_clipped(data, width, height, x, y_end, x + arrow_size, y_end - arrow_size, r, g, b, a, thickness);
    }

    // Draw Text
    // Text Position: To the right of the line, vertically centered? Or user customizable?
    // Let's put it to the right of the midpoint for now.
    int text_x = x + cap_size + 5;
    int text_y = y_start + (h_scaled / 2) + (int)(scaled_font_size / 3); // Rough vertical centering

    unsigned char tr = (unsigned char)(marker.font_color.x * 255);
    unsigned char tg = (unsigned char)(marker.font_color.y * 255);
    unsigned char tb = (unsigned char)(marker.font_color.z * 255);
    unsigned char ta = (unsigned char)(marker.font_color.w * 255);

    my_drawText_clipped(data, width, height, text_x, text_y, marker.text, font_info, scaled_font_size, tr, tg, tb, ta);
}
