#ifndef IMAGE_UTILS_H
#define IMAGE_UTILS_H

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <glad/glad.h>
#include "AppState.h"

// --- Image Loading ---
bool LoadTextureFromFile(const char* filename, GLuint* out_texture, int* out_width, int* out_height);
void AddImageToList(const std::string& path, std::vector<std::unique_ptr<LoadedImage>>& image_list);

// --- Preview Generation ---
void GenerateCompositedPreviewTexture(
    const char* image_path,
    const CropRectangle& crop,
    int image_w, int image_h,
    GLuint* out_texture,
    int* out_canvas_w, int* out_canvas_h,
    int* out_image_w, int* out_image_h
);

// --- Batch Export ---
enum class ExportFormat { PNG, JPG };

struct ExportConfig {
    int final_w = 0;
    int final_h = 0;
    std::string output_folder;
    std::string font_path;
    ExportFormat format = ExportFormat::PNG;
    int jpg_quality = 90;
};

void BatchExportImages(
    const std::vector<std::unique_ptr<LoadedImage>>& images,
    const CropRectangle& crop_rect,
    const std::vector<TextGroup>& text_groups,
    const std::vector<Signal>& signals,
    const TimeScaleMarker& scale_marker,
    const ExportConfig& config,
    std::function<void(std::string)> status_callback
);

// --- Presets I/O ---
void SavePresetsToFile(const std::string& filename, const std::vector<CropPreset>& presets);
void LoadPresetsFromFile(const std::string& filename, std::vector<CropPreset>& presets);

#endif // IMAGE_UTILS_H
