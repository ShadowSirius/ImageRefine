#ifndef UI_H
#define UI_H

#include "imgui.h"
#include "AppState.h"
#include <vector>
#include <memory>
#include <string>
#include <functional>

// Global UI State
extern char current_font_path[512];
extern float base_font_size;
extern float highDPIscaleFactor;
extern int selectedImageIndex;
extern int highlightedImageIndex;
extern bool is_preview_dirty;
extern PreviewMode preview_mode;
extern bool is_editing_crop;
extern bool is_editing_overlays;
extern int selected_textgroup_index;
extern std::vector<std::string> g_paths_to_load;

// Editor Panel Logic
void RenderEditorPanel(
    std::vector<std::unique_ptr<LoadedImage>>& images,
    std::vector<CropPreset>& saved_presets,
    CropRectangle& crop_rect,
    std::vector<TextGroup>& text_groups,
    std::vector<Signal>& signals,
    TimeScaleMarker& scale_marker,
    float& calibration_length_mm,
    int& output_long_side_px,
    int& output_dpi,
    AspectRatioMode& aspect_mode,
    int& final_w, int& final_h,
    std::string& export_status_message,
    std::function<void()> on_font_load,
    std::function<void(const AppState&)> push_undo
);

// Preview Panel Logic
void RenderPreviewPanel(
    const std::vector<std::unique_ptr<LoadedImage>>& images,
    CropRectangle& crop_rect,
    std::vector<TextGroup>& text_groups,
    std::vector<Signal>& signals,
    TimeScaleMarker& scale_marker,
    int final_w, int final_h,
    std::function<void(const AppState&)> push_undo
);

#endif // UI_H
