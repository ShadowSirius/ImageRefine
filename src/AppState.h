#ifndef APP_STATE_H
#define APP_STATE_H

#include <string>
#include <vector>
#include <memory>
#include "imgui.h"
#include <glad/glad.h>
#include "json.hpp"

// for convenience
using json = nlohmann::json;

// --- Enums ---
enum class PreviewMode { FullView, CroppedPreview };
enum class AspectRatioMode { Free, R16_9, R4_3, R1_1 };

// --- Data Structures ---
struct LoadedImage {
    std::string path;
    int width = 0;
    int height = 0;
    GLuint textureID = 0;
    ~LoadedImage() { if (textureID != 0) { glDeleteTextures(1, &textureID); } }
    LoadedImage() = default;
    LoadedImage(const LoadedImage&) = delete;
    LoadedImage& operator=(const LoadedImage&) = delete;
    LoadedImage(LoadedImage&& other) noexcept : path(std::move(other.path)), width(other.width), height(other.height), textureID(other.textureID) {
        other.textureID = 0;
    }
    LoadedImage& operator=(LoadedImage&& other) noexcept {
        if (this != &other) {
            if (textureID != 0) glDeleteTextures(1, &textureID);
            path = std::move(other.path);
            width = other.width;
            height = other.height;
            textureID = other.textureID;
            other.textureID = 0;
        }
        return *this;
    }
};

struct CropRectangle {
    float x = 50.0f, y = 50.0f;
    float width = 100.0f, height = 100.0f;
};

struct TextPart {
    char text[64] = "";
    float font_size_scale = 0.6f;
    ImVec2 offset_px = {0.0f, 0.0f};
    ImVec4 color = {1.0f, 1.0f, 1.0f, 1.0f};
    bool use_main_color = true;
};

struct TextGroup {
    char main_text[128] = "Sample Text";
    ImVec2 position_px = {100, 100};
    float main_font_size = 24.0f;
    ImVec4 main_color = {1.0f, 1.0f, 1.0f, 1.0f};

    TextPart prescript;
    TextPart superscript;
    TextPart subscript;
};

struct TimeScaleMarker {
    char text[32] = "10s";
    ImVec2 start_pos_px = {100, 200};
    float length_px = 200.0f;
    ImVec4 color = {1.0f, 0.0f, 0.0f, 1.0f};
    float thickness = 2.0f;
    float font_size = 14.0f;
    ImVec4 font_color = {1.0f, 1.0f, 0.0f, 1.0f};
};

struct YAxisMarker {
    char text[32] = "1V";
    ImVec2 start_pos_px = {50, 50}; // Top position
    float height_px = 100.0f;
    ImVec4 color = {0.0f, 1.0f, 1.0f, 1.0f};
    float thickness = 2.0f;
    float font_size = 14.0f;
    ImVec4 font_color = {0.0f, 1.0f, 1.0f, 1.0f};
    bool show_arrows = true;
};

struct Signal {
    char ui_name[64] = "Signal 1";
    TextGroup name_label;
    YAxisMarker y_marker;
};

struct CropPreset {
    std::string name;
    CropRectangle rect;
    std::vector<TextGroup> text_groups;
    std::vector<Signal> signals;
    TimeScaleMarker scale_marker;
    float calibration_length_mm = 10.0f;
    int output_long_side_px = 1500;
    int output_dpi = 100;
};

struct AppState {
    CropRectangle rect;
    std::vector<TextGroup> text_groups;
    std::vector<Signal> signals;
    TimeScaleMarker scale_marker;
};

// --- JSON Serialization Declarations ---
void to_json(json& j, const ImVec4& v);
void from_json(const json& j, ImVec4& v);
void to_json(json& j, const ImVec2& v);
void from_json(const json& j, ImVec2& v);
void to_json(json& j, const CropRectangle& r);
void from_json(const json& j, CropRectangle& r);
void to_json(json& j, const TextPart& p);
void from_json(const json& j, TextPart& p);
void to_json(json& j, const TextGroup& g);
void from_json(const json& j, TextGroup& g);
void to_json(json& j, const TimeScaleMarker& m);
void from_json(const json& j, TimeScaleMarker& m);
void to_json(json& j, const YAxisMarker& m);
void from_json(const json& j, YAxisMarker& m);
void to_json(json& j, const Signal& s);
void from_json(const json& j, Signal& s);
void to_json(json& j, const CropPreset& p);
void from_json(const json& j, CropPreset& p);

#endif // APP_STATE_H
