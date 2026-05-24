#include <iostream>
#include <vector>
#include <string>
#include <memory>
#include <sstream>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>

// --- Core Libraries ---
#include <glad/glad.h> 
#include <GLFW/glfw3.h>

// --- ImGui Related ---
#include "imgui.h"
#include "imgui_internal.h" 
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

// --- File Dialog ---
#include "tinyfiledialogs.h"

// --- Image Processing Libraries ---
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize2.h"

// --- Custom Drawing (including stb_truetype) ---
#include "image_drawing.h"
#include "imgui_impl_opengl3.h" // For font texture reloading

// --- JSON Library ---
#include "json.hpp"

// for convenience
using json = nlohmann::json;


// --- NEW: Robust Drawing Functions with Clipping ---

// Simple alpha blending for a single pixel.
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

// A robust version of drawText that performs pixel-level clipping.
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

// A robust drawLine that handles clipping.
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


// --- Global App Settings ---
static char current_font_path[512] = "";
static float base_font_size = 14.0f;
static float highDPIscaleFactor = 1.0f;


// --- Font Loading Helper ---
void LoadAppFont() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear(); 

    ImFontConfig font_cfg;
    font_cfg.OversampleH = 2;
    font_cfg.OversampleV = 2;

    io.Fonts->AddFontDefault();

    if (strlen(current_font_path) > 0) {
        if (std::filesystem::exists(current_font_path)) {
            io.Fonts->AddFontFromFileTTF(current_font_path, base_font_size * highDPIscaleFactor, &font_cfg);
        } else {
            std::cerr << "Warning: Font file not found, using default: " << current_font_path << std::endl;
        }
    }
    
    io.Fonts->Build();
    ImGui_ImplOpenGL3_DestroyDeviceObjects();
    ImGui_ImplOpenGL3_CreateDeviceObjects();
}


// --- Data Structures ---
struct LoadedImage {
    std::string path; int width = 0; int height = 0; GLuint textureID = 0;
    ~LoadedImage() { if (textureID != 0) { glDeleteTextures(1, &textureID); } }
};
struct CropRectangle { float x = 50.0f, y = 50.0f; float width = 100.0f, height = 100.0f; };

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

struct CropPreset {
    std::string name;
    CropRectangle rect;
    std::vector<TextGroup> text_groups;
    TimeScaleMarker scale_marker;
    float calibration_length_mm = 10.0f; // Kept for scale marker calibration
    int output_long_side_px = 1500;
    int output_dpi = 100;
};

struct AppState {
    CropRectangle rect;
    std::vector<TextGroup> text_groups;
    TimeScaleMarker scale_marker;
};


// --- JSON Serialization/Deserialization ---
void to_json(json& j, const ImVec4& v) { j = {v.x, v.y, v.z, v.w}; }
void from_json(const json& j, ImVec4& v) { j[0].get_to(v.x); j[1].get_to(v.y); j[2].get_to(v.z); j[3].get_to(v.w); }
void to_json(json& j, const ImVec2& v) { j = {v.x, v.y}; }
void from_json(const json& j, ImVec2& v) { j[0].get_to(v.x); j[1].get_to(v.y); }
void to_json(json& j, const CropRectangle& r) { j = json{{"x", r.x}, {"y", r.y}, {"width", r.width}, {"height", r.height}}; }
void from_json(const json& j, CropRectangle& r) { j.at("x").get_to(r.x); j.at("y").get_to(r.y); j.at("width").get_to(r.width); j.at("height").get_to(r.height); }

void to_json(json& j, const TextPart& p) { j = json{ {"text", std::string(p.text)}, {"font_size_scale", p.font_size_scale}, {"offset_px", p.offset_px}, {"color", p.color}, {"use_main_color", p.use_main_color} }; }
void from_json(const json& j, TextPart& p) {
    std::string text_str; j.at("text").get_to(text_str);
    strncpy(p.text, text_str.c_str(), sizeof(p.text) - 1);
    p.text[sizeof(p.text) - 1] = '\0';
    if (j.contains("font_size_scale")) j.at("font_size_scale").get_to(p.font_size_scale);
    if (j.contains("offset_px")) j.at("offset_px").get_to(p.offset_px);
    if (j.contains("color")) j.at("color").get_to(p.color);
    if (j.contains("use_main_color")) j.at("use_main_color").get_to(p.use_main_color);
}
void to_json(json& j, const TextGroup& g) { j = json{ {"main_text", std::string(g.main_text)}, {"position_px", g.position_px}, {"main_font_size", g.main_font_size}, {"main_color", g.main_color}, {"prescript", g.prescript}, {"superscript", g.superscript}, {"subscript", g.subscript} }; }
void from_json(const json& j, TextGroup& g) {
    std::string text_str; j.at("main_text").get_to(text_str);
    strncpy(g.main_text, text_str.c_str(), sizeof(g.main_text) - 1);
    g.main_text[sizeof(g.main_text) - 1] = '\0';
    j.at("position_px").get_to(g.position_px);
    j.at("main_font_size").get_to(g.main_font_size);
    j.at("main_color").get_to(g.main_color);
    if (j.contains("prescript")) j.at("prescript").get_to(g.prescript);
    if (j.contains("superscript")) j.at("superscript").get_to(g.superscript);
    if (j.contains("subscript")) j.at("subscript").get_to(g.subscript);
}

void to_json(json& j, const TimeScaleMarker& m) { j = json{{"text", std::string(m.text)}, {"start_pos_px", m.start_pos_px}, {"length_px", m.length_px}, {"color", m.color}, {"thickness", m.thickness}, {"font_size", m.font_size}, {"font_color", m.font_color}}; }
void from_json(const json& j, TimeScaleMarker& m) { 
    std::string text_str; j.at("text").get_to(text_str);
    strncpy(m.text, text_str.c_str(), sizeof(m.text) - 1);
    m.text[sizeof(m.text) - 1] = '\0';
    j.at("start_pos_px").get_to(m.start_pos_px); j.at("length_px").get_to(m.length_px);
    j.at("color").get_to(m.color); 
    if(j.contains("thickness")) j.at("thickness").get_to(m.thickness); else m.thickness = 2.0f;
    if(j.contains("font_size")) j.at("font_size").get_to(m.font_size); else m.font_size = 14.0f;
    if(j.contains("font_color")) j.at("font_color").get_to(m.font_color); else m.font_color = {1.0f, 1.0f, 0.0f, 1.0f};
}
void to_json(json& j, const CropPreset& p) { 
    j = json{
        {"name", p.name}, 
        {"rect", p.rect}, 
        {"text_groups", p.text_groups}, 
        {"scale_marker", p.scale_marker},
        {"calibration_length_mm", p.calibration_length_mm},
        {"output_long_side_px", p.output_long_side_px},
        {"output_dpi", p.output_dpi}
    }; 
}
void from_json(const json& j, CropPreset& p) {
    j.at("name").get_to(p.name); 
    j.at("rect").get_to(p.rect);
    if (j.contains("text_groups")) j.at("text_groups").get_to(p.text_groups);
    if (j.contains("scale_marker")) j.at("scale_marker").get_to(p.scale_marker);
    if (j.contains("calibration_length_mm")) j.at("calibration_length_mm").get_to(p.calibration_length_mm); else p.calibration_length_mm = 10.0f;
    if (j.contains("output_long_side_px")) j.at("output_long_side_px").get_to(p.output_long_side_px); else p.output_long_side_px = 1500;
    if (j.contains("output_dpi")) j.at("output_dpi").get_to(p.output_dpi); else p.output_dpi = 100;
}


// --- File I/O Helpers ---
void SavePresetsToFile(const std::string& filename, const std::vector<CropPreset>& presets) {
    try {
        json j = presets;
        std::ofstream o(filename);
        o << std::setw(4) << j << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Error saving presets: " << e.what() << std::endl;
    }
}
void LoadPresetsFromFile(const std::string& filename, std::vector<CropPreset>& presets) {
    try {
        std::ifstream i(filename);
        if (!i.good()) return;
        json j;
        i >> j;
        presets = j.get<std::vector<CropPreset>>();
    } catch (const std::exception& e) {
        std::cerr << "Error loading presets: " << e.what() << std::endl;
        presets.clear();
    }
}
bool LoadTextureFromFile(const char* filename, GLuint* out_texture, int* out_width, int* out_height) {
    int image_width = 0, image_height = 0;
    unsigned char* image_data = stbi_load(filename, &image_width, &image_height, NULL, 4);
    if (image_data == NULL) { std::cerr << "Error: Could not load image file: " << filename << std::endl; return false; }
    GLuint image_texture;
    glGenTextures(1, &image_texture);
    glBindTexture(GL_TEXTURE_2D, image_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, image_width, image_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image_data);
    stbi_image_free(image_data);
    *out_texture = image_texture;
    *out_width = image_width;
    *out_height = image_height;
    return true;
}
void AddImageToList(const std::string& path, std::vector<std::unique_ptr<LoadedImage>>& image_list) {
    auto newImage = std::make_unique<LoadedImage>();
    newImage->path = path;
    if (LoadTextureFromFile(path.c_str(), &newImage->textureID, &newImage->width, &newImage->height)) {
        image_list.push_back(std::move(newImage));
    }
}

// --- Preview Helpers ---
static GLuint preview_texture_id = 0;
static int preview_width = 0;
static int preview_height = 0;
static int preview_image_width = 0; // The actual image part of the preview
static int preview_image_height = 0;
static bool is_preview_dirty = true;
static std::vector<std::string> g_paths_to_load; // Global list for deferred loading

void DeletePreviewTexture() {
    if (preview_texture_id != 0) {
        glDeleteTextures(1, &preview_texture_id);
        preview_texture_id = 0;
        preview_width = 0;
        preview_height = 0;
        preview_image_width = 0;
        preview_image_height = 0;
    }
}

void GenerateCompositedPreviewTexture(
    const char* image_path,
    const CropRectangle& crop,
    int image_w, int image_h, // The target size for the cropped image part
    GLuint* out_texture, 
    int* out_canvas_w, int* out_canvas_h, 
    int* out_image_w, int* out_image_h
) {
    if (image_w <= 0 || image_h <= 0) return;

    int w, h, channels;
    unsigned char* source_data = stbi_load(image_path, &w, &h, &channels, 4);
    if (!source_data) {
        std::cerr << "Error: Could not reload image for preview: " << image_path << std::endl;
        return;
    }

    int crop_x = std::max(0, (int)crop.x);
    int crop_y = std::max(0, (int)crop.y);
    int crop_w = std::min((int)crop.width, w - crop_x);
    int crop_h = std::min((int)crop.height, h - crop_y);

    if (crop_w <= 0 || crop_h <= 0) {
        stbi_image_free(source_data);
        return;
    }

    std::vector<unsigned char> cropped_data((size_t)crop_w * crop_h * 4);
    for (int row = 0; row < crop_h; ++row) {
        unsigned char* src_ptr = source_data + ((long long)(crop_y + row) * w + crop_x) * 4;
        unsigned char* dst_ptr = cropped_data.data() + (long long)row * crop_w * 4;
        memcpy(dst_ptr, src_ptr, (size_t)crop_w * 4);
    }
    stbi_image_free(source_data);

    std::vector<unsigned char> resized_data((size_t)image_w * image_h * 4);
    stbir_resize_uint8_linear(cropped_data.data(), crop_w, crop_h, 0, resized_data.data(), image_w, image_h, 0, STBIR_RGBA);

    // Create the larger canvas
    int canvas_w = (int)(image_w * 1.4f);
    int canvas_h = (int)(image_h * 1.4f);
    std::vector<unsigned char> canvas_data((size_t)canvas_w * canvas_h * 4);
    
    // Fill with white
    for (size_t i = 0; i < canvas_data.size(); i += 4) {
        canvas_data[i] = 255;
        canvas_data[i + 1] = 255;
        canvas_data[i + 2] = 255;
        canvas_data[i + 3] = 255;
    }
    
    // Paste resized image onto the center
    int paste_x = (canvas_w - image_w) / 2;
    int paste_y = (canvas_h - image_h) / 2;
    for (int j = 0; j < image_h; ++j) {
        unsigned char* src_row = resized_data.data() + (long long)j * image_w * 4;
        unsigned char* dst_row = canvas_data.data() + ((long long)(paste_y + j) * canvas_w + paste_x) * 4;
        memcpy(dst_row, src_row, (size_t)image_w * 4);
    }

    if (*out_texture != 0) {
        glDeleteTextures(1, out_texture);
    }
    glGenTextures(1, out_texture);
    glBindTexture(GL_TEXTURE_2D, *out_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, canvas_w, canvas_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, canvas_data.data());

    *out_canvas_w = canvas_w;
    *out_canvas_h = canvas_h;
    *out_image_w = image_w;
    *out_image_h = image_h;
}


enum class PreviewMode { FullView, CroppedPreview };
enum class AspectRatioMode { Free, R16_9, R4_3, R1_1 };


int main() {
    // --- Initialization ---
    if (!glfwInit()) return -1;
    const char* glsl_version = "#version 130";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(1280, 720, "Image Editor - Final", NULL, NULL);
    if (window == NULL) { return -1; }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) { std::cerr << "Failed to initialize GLAD" << std::endl; return -1; }
    glfwSwapInterval(1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    
    #if (GLFW_VERSION_MAJOR > 3) || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 3)
        float xscale, yscale;
        glfwGetWindowContentScale(window, &xscale, &yscale);
        if (yscale > 1.0f) {
            highDPIscaleFactor = yscale;
        }
    #endif
    
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);
    
    // --- FONT & STYLE SETUP ---
    ImGui::GetStyle().ScaleAllSizes(highDPIscaleFactor);

    const char* default_font = "C:/Windows/Fonts/tahoma.ttf";
    if (std::filesystem::exists(default_font)) {
        strncpy(current_font_path, default_font, sizeof(current_font_path) - 1);
    }
    LoadAppFont(); // Initial font load


    // --- Application State ---
    std::vector<std::unique_ptr<LoadedImage>> images;
    int selectedImageIndex = -1;
    int highlightedImageIndex = -1;
    static char selectedImageInfo[128] = "None";
    
    static CropRectangle crop_rect;
    static TimeScaleMarker scale_marker;
    static std::vector<TextGroup> text_groups;
    
    static float calibration_length_mm = 10.0f;
    static int output_long_side_px = 1500;
    static int output_dpi = 100;
    static AspectRatioMode aspect_mode = AspectRatioMode::Free;

    static std::string export_status_message = "";
    static PreviewMode preview_mode = PreviewMode::FullView;
    static int final_w = 0, final_h = 0;
    static bool is_editing_crop = false;
    static bool is_editing_overlays = false;

    static std::vector<CropPreset> saved_presets;
    static int selected_preset_index = -1;
    static char preset_name_buffer[128] = "";

    static int selected_textgroup_index = -1;

    const std::string preset_filename = "presets.json";
    LoadPresetsFromFile(preset_filename, saved_presets);

    static std::vector<AppState> undo_stack;
    static std::vector<AppState> redo_stack;
    
    auto GetCurrentState = [&]() { return AppState{crop_rect, text_groups, scale_marker}; };
    auto RestoreState = [&](const AppState& state) { crop_rect = state.rect; text_groups = state.text_groups; scale_marker = state.scale_marker; is_preview_dirty = true; };
    auto PushUndoState = [&](const AppState& state) { undo_stack.push_back(state); redo_stack.clear(); };

    // --- Main Loop ---
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        // --- Deferred Asset Loading ---
        if (!g_paths_to_load.empty()) {
            for (const auto& path : g_paths_to_load) {
                AddImageToList(path, images);
            }
            g_paths_to_load.clear();
        }

        ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
        
        // --- Hotkeys ---
        if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Equal, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd, false))) {
            base_font_size += 1.0f;
            LoadAppFont();
        }
        if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Minus, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract, false))) {
            base_font_size = std::max(6.0f, base_font_size - 1.0f);
            LoadAppFont();
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) {
            if (!undo_stack.empty()) {
                redo_stack.push_back(GetCurrentState());
                RestoreState(undo_stack.back());
                undo_stack.pop_back();
            }
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) {
            if (!redo_stack.empty()) {
                undo_stack.push_back(GetCurrentState());
                RestoreState(redo_stack.back());
                redo_stack.pop_back();
            }
        }

        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("DockSpace Window", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus);
        ImGui::PopStyleVar(3);
        ImGuiID dockspace_id = ImGui::GetID("MyDockSpace");
        ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_None);
        
        static bool first_time = true;
        if (first_time) {
            first_time = false;
            ImGui::DockBuilderRemoveNode(dockspace_id);
            ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->WorkSize);
            ImGuiID dock_left_id, dock_right_id;
            ImGui::DockBuilderSplitNode(dockspace_id, ImGuiDir_Left, 0.3f, &dock_left_id, &dock_right_id);
            ImGui::DockBuilderDockWindow("Editor", dock_left_id);
            ImGui::DockBuilderDockWindow("Image Preview", dock_right_id);
            ImGui::DockBuilderFinish(dockspace_id);
        }
        ImGui::End();

        ImGui::Begin("Editor");
        {
            ImGui::Text("Loaded Images (Double-click to load)");
            ImGui::BeginChild("ImageList", ImVec2(0, 100), true);
            for (int i = 0; i < images.size(); ++i) {
                std::string filename_str = std::filesystem::path(images[i]->path).filename().string();
                const bool is_highlighted = (highlightedImageIndex == i);
                if (ImGui::Selectable(filename_str.c_str(), is_highlighted)) { 
                    highlightedImageIndex = i; 
                }
                if (is_highlighted && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                    DeletePreviewTexture();
                    is_preview_dirty = true;
                    selectedImageIndex = i;
                    preview_mode = PreviewMode::FullView;
                    is_editing_crop = false;
                    is_editing_overlays = false;
                    undo_stack.clear(); redo_stack.clear();
                    snprintf(selectedImageInfo, sizeof(selectedImageInfo), "%d x %d px, 72 DPI (default)", images[i]->width, images[i]->height);
                }
            }
            ImGui::EndChild();
            ImGui::Text("Selected Image Info: %s", selectedImageInfo);

            if (ImGui::Button("Load Images...")) {
                char const * filterPatterns[4] = { "*.jpg", "*.jpeg", "*.png", "*.bmp" };
                char const * selectedPaths = tinyfd_openFileDialog("Choose image file(s)", "", 4, filterPatterns, "Image Files", 1);
                if (selectedPaths) { 
                    std::stringstream ss(selectedPaths); 
                    std::string path; 
                    while (std::getline(ss, path, '|')) { 
                        g_paths_to_load.push_back(path); 
                    } 
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Delete Selected")) { 
                if (highlightedImageIndex != -1 && highlightedImageIndex < images.size()) {
                    if (selectedImageIndex == highlightedImageIndex) { 
                        selectedImageIndex = -1; 
                        DeletePreviewTexture();
                        snprintf(selectedImageInfo, sizeof(selectedImageInfo), "None");
                    }
                    images.erase(images.begin() + highlightedImageIndex);
                    if (selectedImageIndex > highlightedImageIndex) { selectedImageIndex--; }
                    highlightedImageIndex = -1;
                }
            }
            ImGui::Separator();
            ImGui::Text("Presets");
            if (ImGui::BeginCombo("Load Preset", (selected_preset_index != -1 && selected_preset_index < saved_presets.size()) ? saved_presets[selected_preset_index].name.c_str() : "<None>")) {
                for (int i = 0; i < saved_presets.size(); ++i) {
                    if (ImGui::Selectable(saved_presets[i].name.c_str(), selected_preset_index == i)) {
                        PushUndoState(GetCurrentState());
                        selected_preset_index = i;
                        crop_rect = saved_presets[i].rect;
                        scale_marker = saved_presets[i].scale_marker;
                        text_groups = saved_presets[i].text_groups;
                        
                        calibration_length_mm = saved_presets[i].calibration_length_mm;
                        output_long_side_px = saved_presets[i].output_long_side_px;
                        output_dpi = saved_presets[i].output_dpi;
                        is_preview_dirty = true;
                    }
                    if (selected_preset_index == i) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (ImGui::Button("Save As New...")) { memset(preset_name_buffer, 0, sizeof(preset_name_buffer)); ImGui::OpenPopup("Save Preset"); }
            ImGui::BeginDisabled(selected_preset_index == -1);
            {
                ImGui::SameLine();
                if (ImGui::Button("Update Selected")) {
                     if (selected_preset_index != -1 && selected_preset_index < saved_presets.size()) {
                        saved_presets[selected_preset_index].rect = crop_rect;
                        saved_presets[selected_preset_index].text_groups = text_groups;
                        saved_presets[selected_preset_index].scale_marker = scale_marker;
                        saved_presets[selected_preset_index].calibration_length_mm = calibration_length_mm;
                        saved_presets[selected_preset_index].output_long_side_px = output_long_side_px;
                        saved_presets[selected_preset_index].output_dpi = output_dpi;
                        SavePresetsToFile(preset_filename, saved_presets);
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Delete")) {
                    if (selected_preset_index != -1 && selected_preset_index < saved_presets.size()) {
                        saved_presets.erase(saved_presets.begin() + selected_preset_index);
                        selected_preset_index = -1;
                        SavePresetsToFile(preset_filename, saved_presets);
                    }
                }
            }
            ImGui::EndDisabled();

            if (ImGui::BeginPopupModal("Save Preset", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::InputText("Preset Name", preset_name_buffer, sizeof(preset_name_buffer));
                if (ImGui::Button("Save") && strlen(preset_name_buffer) > 0) {
                    CropPreset new_preset;
                    new_preset.name = preset_name_buffer;
                    new_preset.rect = crop_rect;
                    new_preset.text_groups = text_groups;
                    new_preset.scale_marker = scale_marker;
                    new_preset.calibration_length_mm = calibration_length_mm;
                    new_preset.output_long_side_px = output_long_side_px;
                    new_preset.output_dpi = output_dpi;
                    saved_presets.push_back(new_preset);
                    SavePresetsToFile(preset_filename, saved_presets);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            ImGui::Separator();
            if (ImGui::CollapsingHeader("UI Settings")) {
                ImGui::Text("Font: %s", strlen(current_font_path) > 0 ? std::filesystem::path(current_font_path).filename().string().c_str() : "Default");
                if (ImGui::Button("Select Font...")) {
                    const char* font_filters[] = {"*.ttf", "*.otf"};
                    char const * selectedPath = tinyfd_openFileDialog("Select Font File", "C:/Windows/Fonts/", 2, font_filters, "Font Files", 0);
                    if (selectedPath) {
                        strncpy(current_font_path, selectedPath, sizeof(current_font_path) - 1);
                        LoadAppFont();
                    }
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(100 * highDPIscaleFactor);
                if (ImGui::InputFloat("Font Size", &base_font_size, 0.5f, 1.0f, "%.1f")) {
                    base_font_size = std::max(6.0f, base_font_size);
                    LoadAppFont();
                }
            }
            ImGui::Separator();
            ImGui::Text("Editing Tools");
            const char* edit_crop_text = is_editing_crop ? "Finish Crop Edit" : "Edit Crop";
            if (ImGui::Button(edit_crop_text)) { is_editing_crop = !is_editing_crop; if (is_editing_crop) is_editing_overlays = false; }
            ImGui::SameLine();
            const char* edit_overlays_text = is_editing_overlays ? "Finish Overlay Edit" : "Edit Overlays";
            if(ImGui::Button(edit_overlays_text)) { is_editing_overlays = !is_editing_overlays; if (is_editing_overlays) is_editing_crop = false; }

            if (ImGui::Button("View Cropped")) { preview_mode = PreviewMode::CroppedPreview; is_editing_crop = false; is_editing_overlays = false; is_preview_dirty = true; }
            if(preview_mode == PreviewMode::CroppedPreview) { ImGui::SameLine(); if(ImGui::Button("View Full")) { preview_mode = PreviewMode::FullView; } }
            
            bool made_change = false;
            ImGui::Separator();
            ImGui::Text("Crop Parameters");
            ImGui::BeginDisabled(!is_editing_crop);
            {
                const char* items[] = { "Free", "16:9", "4:3", "1:1" };
                if (ImGui::Combo("Aspect Ratio", (int*)&aspect_mode, items, IM_ARRAYSIZE(items))) {
                    made_change = true;
                }
                if(ImGui::InputFloat("Pos X", &crop_rect.x, 1.0f, 10.0f, "%.1f")) { made_change = true; is_preview_dirty = true; }
                if(ImGui::InputFloat("Pos Y", &crop_rect.y, 1.0f, 10.0f, "%.1f")) { made_change = true; is_preview_dirty = true; }
                if(ImGui::InputFloat("Width", &crop_rect.width, 1.0f, 10.0f, "%.1f")) { made_change = true; is_preview_dirty = true; }
                if(ImGui::InputFloat("Height", &crop_rect.height, 1.0f, 10.0f, "%.1f")) { made_change = true; is_preview_dirty = true; }
            }
            ImGui::EndDisabled();

            ImGui::Separator();
            ImGui::SeparatorText("1. Input Image Scale (Calibration)");
            ImGui::Text("Use Time Scale Marker to define a known length.");
            ImGui::InputFloat("Scale Marker is (mm)", &calibration_length_mm, 0.1f, 1.0f, "%.2f");

            ImGui::SeparatorText("2. Output Settings");
            ImGui::InputInt("Output Long Side (px)", &output_long_side_px, 10, 100);
            ImGui::InputInt("Output DPI", &output_dpi, 1, 10);
            
            auto calculate_resolution = [&]() {
                float aspect = 0.0f;
                if (aspect_mode == AspectRatioMode::Free) {
                    if (crop_rect.width > 0 && crop_rect.height > 0)
                        aspect = crop_rect.width / crop_rect.height;
                } else if (aspect_mode == AspectRatioMode::R16_9) aspect = 16.0f / 9.0f;
                else if (aspect_mode == AspectRatioMode::R4_3) aspect = 4.0f / 3.0f;
                else if (aspect_mode == AspectRatioMode::R1_1) aspect = 1.0f;

                if (aspect > 0) {
                    if (aspect >= 1.0f) { // Landscape or square
                        final_w = output_long_side_px;
                        final_h = (int)((float)output_long_side_px / aspect);
                    } else { // Portrait
                        final_h = output_long_side_px;
                        final_w = (int)((float)output_long_side_px * aspect);
                    }
                } else {
                    final_w = 0; final_h = 0;
                }
                is_preview_dirty = true;
            };

            if (ImGui::Button("Calculate Res")) {
                calculate_resolution();
            }
            ImGui::Text("Output Resolution: %d x %d", final_w, final_h);
            
            ImGui::Separator();
            ImGui::Text("Overlays");
            if (ImGui::CollapsingHeader("Time Scale Marker")) {
                ImGui::BeginDisabled(!is_editing_overlays);
                if(ImGui::InputText("Text##Scale", scale_marker.text, sizeof(scale_marker.text))) made_change = true;
                if(ImGui::InputFloat2("Start Pos##Scale", &scale_marker.start_pos_px.x, "%.1f")) made_change = true;
                if(ImGui::InputFloat("Length##Scale", &scale_marker.length_px, 1.0f, 10.0f, "%.1f")) made_change = true;
                if(ImGui::InputFloat("Thickness##Scale", &scale_marker.thickness, 0.1f, 0.0f, "%.1f")) made_change = true;
                if(ImGui::ColorEdit4("Line Color##Scale", &scale_marker.color.x)) made_change = true;
                if(ImGui::InputFloat("Font Size##Scale", &scale_marker.font_size, 1.0f, 0.0f, "%.1f")) made_change = true;
                if(ImGui::ColorEdit4("Font Color##Scale", &scale_marker.font_color.x)) made_change = true;
                ImGui::EndDisabled();
            }
            if (ImGui::CollapsingHeader("Text Groups")) {
                ImGui::BeginDisabled(!is_editing_overlays);
                if (ImGui::Button("Add Text Group")) { PushUndoState(GetCurrentState()); text_groups.push_back(TextGroup()); }
                ImGui::SameLine();
                ImGui::BeginDisabled(selected_textgroup_index == -1);
                if (ImGui::Button("Delete Selected Group")) {
                    if(selected_textgroup_index != -1 && selected_textgroup_index < text_groups.size()) {
                        PushUndoState(GetCurrentState());
                        text_groups.erase(text_groups.begin() + selected_textgroup_index);
                        selected_textgroup_index = -1;
                    }
                }
                ImGui::EndDisabled();
                
                ImGui::BeginChild("TextGroupList", ImVec2(0, 80), true);
                for (int i = 0; i < text_groups.size(); ++i) {
                    ImGui::PushID(i);
                    if (ImGui::Selectable(text_groups[i].main_text, selected_textgroup_index == i)) { selected_textgroup_index = i; }
                    ImGui::PopID();
                }
                ImGui::EndChild();

                if (selected_textgroup_index != -1 && selected_textgroup_index < text_groups.size()) {
                    ImGui::PushID(selected_textgroup_index);
                    TextGroup& tg = text_groups[selected_textgroup_index];
                    
                    if(ImGui::InputText("Main Text", tg.main_text, sizeof(tg.main_text))) made_change = true;
                    if(ImGui::InputFloat2("Position", &tg.position_px.x, "%.1f")) made_change = true;
                    if(ImGui::InputFloat("Font Size", &tg.main_font_size, 1.0f, 0.0f, "%.1f")) made_change = true;
                    if(ImGui::ColorEdit4("Color", &tg.main_color.x)) made_change = true;
                    
                    if (ImGui::TreeNode("Sub-Text Settings")) {
                        ImGui::SeparatorText("Prescript (頭標)");
                        if (ImGui::InputText("Text##Pre", tg.prescript.text, sizeof(tg.prescript.text))) made_change = true;
                        if (ImGui::SliderFloat("Font Scale##Pre", &tg.prescript.font_size_scale, 0.1f, 2.0f, "%.2f")) made_change = true;
                        if (ImGui::InputFloat2("Offset##Pre", &tg.prescript.offset_px.x, "%.1f")) made_change = true;
                        if (ImGui::Checkbox("Use Main Color##Pre", &tg.prescript.use_main_color)) made_change = true;

                        ImGui::SeparatorText("Superscript (上標)");
                        if (ImGui::InputText("Text##Super", tg.superscript.text, sizeof(tg.superscript.text))) made_change = true;
                        if (ImGui::SliderFloat("Font Scale##Super", &tg.superscript.font_size_scale, 0.1f, 2.0f, "%.2f")) made_change = true;
                        if (ImGui::InputFloat2("Offset##Super", &tg.superscript.offset_px.x, "%.1f")) made_change = true;
                        if (ImGui::Checkbox("Use Main Color##Super", &tg.superscript.use_main_color)) made_change = true;

                        ImGui::SeparatorText("Subscript (下標)");
                        if (ImGui::InputText("Text##Sub", tg.subscript.text, sizeof(tg.subscript.text))) made_change = true;
                        if (ImGui::SliderFloat("Font Scale##Sub", &tg.subscript.font_size_scale, 0.1f, 2.0f, "%.2f")) made_change = true;
                        if (ImGui::InputFloat2("Offset##Sub", &tg.subscript.offset_px.x, "%.1f")) made_change = true;
                        if (ImGui::Checkbox("Use Main Color##Sub", &tg.subscript.use_main_color)) made_change = true;

                        ImGui::TreePop();
                    }
                    ImGui::PopID();
                }
                ImGui::EndDisabled();
            }
            if (made_change && !ImGui::IsMouseDown(0)) {
                PushUndoState(GetCurrentState());
            }
            
            ImGui::Separator();
            ImGui::Text("Batch Export");
            if (ImGui::Button("Output Files...")) {
                if (images.empty()) {
                    export_status_message = "Error: No images loaded.";
                } else {
                    if (final_w <= 0 || final_h <= 0) {
                        calculate_resolution();
                    }
                    if (final_w <= 0 || final_h <= 0) {
                        export_status_message = "Error: Cannot calculate a valid output resolution.";
                    }
                    else {
                        const char* output_folder = tinyfd_selectFolderDialog("Select Output Folder", "");
                        if (output_folder) {
                            int success_count = 0;
                            export_status_message = "Exporting...";
                            
                            static std::vector<char> font_buffer;
                            static stbtt_fontinfo font_info;
                            static bool font_loaded = false;
                            if (!font_loaded) {
                                 const char* font_to_load = strlen(current_font_path) > 0 ? current_font_path : "C:/Windows/Fonts/tahoma.ttf";
                                 font_buffer = read_font_file(font_to_load);
                                 if (!font_buffer.empty()) {
                                     if (stbtt_InitFont(&font_info, (const unsigned char*)font_buffer.data(), stbtt_GetFontOffsetForIndex((const unsigned char*)font_buffer.data(), 0))) {
                                         font_loaded = true;
                                     } else { std::cerr << "Error: Failed to initialize font." << std::endl; }
                                 } else { std::cerr << "Error: Failed to read font file: " << font_to_load << std::endl; }
                            }

                            for (const auto& image_to_process : images) {
                                int w, h, channels;
                                unsigned char* source_data = stbi_load(image_to_process->path.c_str(), &w, &h, &channels, 4);
                                if (source_data) {
                                    int crop_x_src = std::max(0, (int)crop_rect.x);
                                    int crop_y_src = std::max(0, (int)crop_rect.y);
                                    int crop_w_src = std::min((int)crop_rect.width, w - crop_x_src);
                                    int crop_h_src = std::min((int)crop_rect.height, h - crop_y_src);

                                    if (crop_w_src > 0 && crop_h_src > 0) {
                                        // --- START OF NEW COMPOSITING LOGIC ---
                                        float scale_x = (crop_w_src > 0) ? (float)final_w / crop_w_src : 1.0f;
                                        float scale_y = (crop_h_src > 0) ? (float)final_h / crop_h_src : 1.0f;
                                        
                                        // 1. Calculate the total bounding box of all elements
                                        float min_x = 0, min_y = 0;
                                        float max_x = (float)final_w, max_y = (float)final_h;

                                        auto update_bounds = [&](float x, float y, float w, float h){
                                            min_x = std::min(min_x, x);
                                            min_y = std::min(min_y, y);
                                            max_x = std::max(max_x, x + w);
                                            max_y = std::max(max_y, y + h);
                                        };

                                        // Bounding box of Time Scale Marker
                                        ImVec2 scale_start_relative(scale_marker.start_pos_px.x - crop_x_src, scale_marker.start_pos_px.y - crop_y_src);
                                        ImVec2 scale_start_on_final(scale_start_relative.x * scale_x, scale_start_relative.y * scale_y);
                                        float scale_length_on_final = scale_marker.length_px * scale_x;
                                        update_bounds(scale_start_on_final.x, scale_start_on_final.y - 5.0f * scale_y, scale_length_on_final, 10);
                                        
                                        // Bounding box of Text Groups
                                        for (const auto& tg : text_groups) {
                                            // A simple approximation for text bounding box
                                            update_bounds( (tg.position_px.x - crop_x_src) * scale_x, 
                                                           (tg.position_px.y - crop_y_src) * scale_y, 
                                                           tg.main_font_size * strlen(tg.main_text) * 0.5f * scale_x, // Rough width
                                                           tg.main_font_size * 2.0f * scale_y ); // Rough height to include sub/super scripts
                                        }

                                        // 2. Create the final canvas based on the total bounding box
                                        int out_w = (int)ceil(max_x - min_x);
                                        int out_h = (int)ceil(max_y - min_y);
                                        ImVec2 offset = { -min_x, -min_y };
                                        std::vector<unsigned char> final_output_image((size_t)out_w * out_h * 4, 0); // Transparent background

                                        // 3. Paste the background image at its correct offset
                                        std::vector<unsigned char> cropped_data( (size_t)crop_w_src * crop_h_src * 4);
                                        for (int row = 0; row < crop_h_src; ++row) {
                                            unsigned char* src_ptr = source_data + ((long long)(crop_y_src + row) * w + crop_x_src) * 4;
                                            unsigned char* dst_ptr = cropped_data.data() + (long long)row * crop_w_src * 4;
                                            memcpy(dst_ptr, src_ptr, (size_t)crop_w_src * 4);
                                        }
                                        std::vector<unsigned char> final_base_image((size_t)final_w * final_h * 4);
                                        stbir_resize_uint8_linear(cropped_data.data(), crop_w_src, crop_h_src, 0, final_base_image.data(), final_w, final_h, 0, STBIR_RGBA);
                                        
                                        int paste_x = (int)offset.x;
                                        int paste_y = (int)offset.y;
                                        for (int j = 0; j < final_h; ++j) {
                                            for (int i = 0; i < final_w; ++i) {
                                                int dst_x = paste_x + i;
                                                int dst_y = paste_y + j;
                                                if (dst_x >= 0 && dst_x < out_w && dst_y >= 0 && dst_y < out_h) {
                                                    memcpy(&final_output_image[((long long)dst_y * out_w + dst_x) * 4], &final_base_image[((long long)j * final_w + i) * 4], 4);
                                                }
                                            }
                                        }
                                        
                                        // 4. Draw overlays with the new offset
                                        if (font_loaded) {
                                            // Draw Time Scale Marker with offset
                                            {
                                                int x0 = (int)(scale_start_on_final.x + offset.x); int y0 = (int)(scale_start_on_final.y + offset.y); int x1 = (int)(x0 + scale_length_on_final);
                                                unsigned char r = (unsigned char)(scale_marker.color.x * 255); unsigned char g = (unsigned char)(scale_marker.color.y * 255); unsigned char b = (unsigned char)(scale_marker.color.z * 255); unsigned char a = (unsigned char)(scale_marker.color.w * 255);
                                                int thickness = std::max(1, (int)(scale_marker.thickness * scale_x));
                                                my_drawLine_clipped(final_output_image.data(), out_w, out_h, x0, y0, x1, y0, r, g, b, a, thickness);
                                                my_drawLine_clipped(final_output_image.data(), out_w, out_h, x0, y0 - (int)(5.0f * scale_y), x0, y0 + (int)(5.0f * scale_y), r, g, b, a, thickness);
                                                my_drawLine_clipped(final_output_image.data(), out_w, out_h, x1, y0 - (int)(5.0f * scale_y), x1, y0 + (int)(5.0f * scale_y), r, g, b, a, thickness);
                                                float scaled_font_size = scale_marker.font_size * scale_x;
                                                ImVec2 text_size_est = ImGui::CalcTextSize(scale_marker.text); float text_width_est = text_size_est.x * (scaled_font_size / ImGui::GetFontSize());
                                                int text_x = x0 + (int)(scale_length_on_final / 2.0f) - (int)(text_width_est / 2.0f);
                                                int text_y = y0 - (int)scaled_font_size - (int)(2.0f * scale_y);
                                                unsigned char tr = (unsigned char)(scale_marker.font_color.x * 255); unsigned char tg = (unsigned char)(scale_marker.font_color.y * 255); unsigned char tb = (unsigned char)(scale_marker.font_color.z * 255); unsigned char ta = (unsigned char)(scale_marker.font_color.w * 255);
                                                my_drawText_clipped(final_output_image.data(), out_w, out_h, text_x, text_y, scale_marker.text, &font_info, scaled_font_size, tr, tg, tb, ta);
                                            }

                                            // Draw Text Groups with offset
                                            for (const auto& tg : text_groups) {
                                                ImVec2 main_pos_relative(tg.position_px.x - crop_x_src, tg.position_px.y - crop_y_src);
                                                ImVec2 main_pos_on_final(main_pos_relative.x * scale_x + offset.x, main_pos_relative.y * scale_y + offset.y);
                                                float scaled_main_font_size = tg.main_font_size * scale_x;
                                                ImVec2 main_text_size_est = ImGui::CalcTextSize(tg.main_text);
                                                float main_text_width_on_final = main_text_size_est.x * (scaled_main_font_size / ImGui::GetFontSize());
                                                unsigned char mr = (unsigned char)(tg.main_color.x*255); unsigned char mg = (unsigned char)(tg.main_color.y*255); unsigned char mb = (unsigned char)(tg.main_color.z*255); unsigned char ma = (unsigned char)(tg.main_color.w*255);
                                                my_drawText_clipped(final_output_image.data(), out_w, out_h, (int)main_pos_on_final.x, (int)main_pos_on_final.y, tg.main_text, &font_info, scaled_main_font_size, mr, mg, mb, ma);

                                                auto draw_sub_text = [&](const TextPart& part, ImVec2 base_pos, float base_font_size, float main_text_width) {
                                                    if (strlen(part.text) > 0) {
                                                        ImVec4 final_color = part.use_main_color ? tg.main_color : part.color;
                                                        float scaled_part_font_size = base_font_size * part.font_size_scale;
                                                        ImVec2 auto_pos = base_pos;
                                                        if (&part == &tg.prescript) {
                                                             ImVec2 pre_text_size_est = ImGui::CalcTextSize(part.text);
                                                             float pre_text_width = pre_text_size_est.x * (scaled_part_font_size / ImGui::GetFontSize());
                                                             auto_pos.x -= pre_text_width;
                                                             auto_pos.y -= base_font_size * 0.3f;
                                                        } else if (&part == &tg.superscript) {
                                                            auto_pos.x += main_text_width;
                                                            auto_pos.y -= base_font_size * 0.3f;
                                                        } else if (&part == &tg.subscript) {
                                                            auto_pos.x += main_text_width;
                                                            auto_pos.y += base_font_size * 0.5f;
                                                        }
                                                        auto_pos.x += part.offset_px.x * scale_x;
                                                        auto_pos.y += part.offset_px.y * scale_y;
                                                        unsigned char r = (unsigned char)(final_color.x*255); unsigned char g = (unsigned char)(final_color.y*255); unsigned char b = (unsigned char)(final_color.z*255); unsigned char a = (unsigned char)(final_color.w*255);
                                                        my_drawText_clipped(final_output_image.data(), out_w, out_h, (int)auto_pos.x, (int)auto_pos.y, part.text, &font_info, scaled_part_font_size, r, g, b, a);
                                                    }
                                                };
                                                draw_sub_text(tg.prescript, main_pos_on_final, scaled_main_font_size, main_text_width_on_final);
                                                draw_sub_text(tg.superscript, main_pos_on_final, scaled_main_font_size, main_text_width_on_final);
                                                draw_sub_text(tg.subscript, main_pos_on_final, scaled_main_font_size, main_text_width_on_final);
                                            }
                                        }

                                        std::filesystem::path p(image_to_process->path);
                                        std::string new_filename = p.stem().string() + "_final.png";
                                        std::filesystem::path output_path = std::filesystem::path(output_folder) / new_filename;
                                        stbi_write_png(output_path.string().c_str(), out_w, out_h, 4, final_output_image.data(), out_w * 4);
                                        success_count++;
                                    }
                                    stbi_image_free(source_data);
                                }
                            }
                        export_status_message = "Exported " + std::to_string(success_count) + " files.";
                    } else {
                        export_status_message = "Export cancelled.";
                    }
                    }
                }
            }
            ImGui::Text("%s", export_status_message.c_str());
        }
        ImGui::End();

        ImGui::Begin("Image Preview");
        {
            static float zoom_level = 1.0f;
            static ImVec2 image_offset(0.0f, 0.0f);
            static int lastSelectedImageIndex = -1;
            
            enum class DragState { None, DraggingImage, DraggingCropBody, ResizingCropTL, ResizingCropTR, ResizingCropBL, ResizingCropBR, ResizingCropT, ResizingCropB, ResizingCropL, ResizingCropR, DraggingTextGroup, DraggingScaleMarkerBody, DraggingScaleMarkerStart, DraggingScaleMarkerEnd };
            static DragState drag_state = DragState::None;
            static int dragged_item_index = -1;
            static ImVec2 loupe_center_in_image(0,0);
            static AppState state_before_drag;
            
            auto calculate_fit_zoom = [&](float obj_width, float obj_height, const ImVec2& avail_size) {
                if (obj_width <= 0 || obj_height <= 0 || avail_size.x <= 0 || avail_size.y <= 0) return 1.0f;
                float aspect_ratio_obj = obj_width / obj_height;
                float aspect_ratio_win = avail_size.x / avail_size.y;
                if (aspect_ratio_obj > aspect_ratio_win) {
                    return avail_size.x / obj_width;
                } else {
                    return avail_size.y / obj_height;
                }
            };
            
            if (selectedImageIndex != -1 && selectedImageIndex < images.size()) {
                LoadedImage* currentImage = images[selectedImageIndex].get();
                ImVec2 content_region_avail = ImGui::GetContentRegionAvail();
                if (selectedImageIndex != lastSelectedImageIndex) {
                    zoom_level = calculate_fit_zoom(currentImage->width, currentImage->height, content_region_avail);
                    image_offset = ImVec2(0.0f, 0.0f);
                    lastSelectedImageIndex = selectedImageIndex;
                    undo_stack.clear(); redo_stack.clear();
                }
                if (ImGui::Button("Reset View")) { 
                    if (preview_mode == PreviewMode::CroppedPreview && preview_width > 0 && preview_height > 0) { zoom_level = calculate_fit_zoom(preview_width, preview_height, content_region_avail); } 
                    else { zoom_level = calculate_fit_zoom(currentImage->width, currentImage->height, content_region_avail); }
                    image_offset = ImVec2(0.0f, 0.0f); 
                }
                ImGui::SameLine();
                if (ImGui::Button("Actual Size (100%)")) {
                    zoom_level = 1.0f;
                    if (preview_mode == PreviewMode::CroppedPreview) {
                        image_offset = ImVec2((content_region_avail.x - preview_width * zoom_level) / 2.0f, (content_region_avail.y - preview_height * zoom_level) / 2.0f);
                    } else {
                        image_offset = ImVec2((content_region_avail.x - currentImage->width * zoom_level) / 2.0f, (content_region_avail.y - currentImage->height * zoom_level) / 2.0f);
                    }
                }
                ImGui::SameLine();
                float zoom_percentage = zoom_level * 100.0f;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.4f);
                if (ImGui::SliderFloat("##ZoomSlider", &zoom_percentage, 10.0f, 1000.0f, "Zoom: %.1f%%")) { zoom_level = zoom_percentage / 100.0f; }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.3f);
                if (ImGui::InputFloat("##ZoomInput", &zoom_percentage, 1.0f, 10.0f, "%.1f")) { zoom_level = zoom_percentage / 100.0f; }
                ImGui::Separator();
                
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.2f, 0.2f, 0.2f, 1.0f));
                ImGui::BeginChild("ImageContainer", ImVec2(0, 0), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                {
                    // THIS IS THE RESTORED CODE
                    const ImVec2 display_size(currentImage->width * zoom_level, currentImage->height * zoom_level);
                    const ImVec2 image_screen_pos(ImVec2((ImGui::GetWindowSize().x - display_size.x) * 0.5f + image_offset.x + ImGui::GetCursorScreenPos().x, (ImGui::GetWindowSize().y - display_size.y) * 0.5f + image_offset.y + ImGui::GetCursorScreenPos().y));
                    ImDrawList* draw_list = ImGui::GetWindowDrawList();
                    
                    if (preview_mode == PreviewMode::CroppedPreview) {
                        if (is_preview_dirty && selectedImageIndex != -1) {
                            int target_w = (final_w > 0) ? final_w : (int)crop_rect.width;
                            int target_h = (final_h > 0) ? final_h : (int)crop_rect.height;
                            if (target_w > 0 && target_h > 0) {
                                GenerateCompositedPreviewTexture(images[selectedImageIndex]->path.c_str(), crop_rect, target_w, target_h, &preview_texture_id, &preview_width, &preview_height, &preview_image_width, &preview_image_height);
                                is_preview_dirty = false;
                                zoom_level = calculate_fit_zoom((float)preview_width, (float)preview_height, ImGui::GetContentRegionAvail());
                                image_offset = ImVec2(0.0f, 0.0f);
                            } else {
                                DeletePreviewTexture();
                            }
                        }

                        if (preview_texture_id != 0) {
                            ImVec2 preview_display_size(preview_width * zoom_level, preview_height * zoom_level);
                            ImVec2 final_pos(ImVec2((ImGui::GetWindowSize().x - preview_display_size.x) * 0.5f + image_offset.x, (ImGui::GetWindowSize().y - preview_display_size.y) * 0.5f + image_offset.y));
                            ImGui::SetCursorPos(final_pos);
                            ImGui::Image((void*)(intptr_t)preview_texture_id, preview_display_size);

                            float paste_offset_x = ((float)preview_width - (float)preview_image_width) / 2.0f;
                            float paste_offset_y = ((float)preview_height - (float)preview_image_height) / 2.0f;
                            
                            ImVec2 image_area_screen_pos = ImVec2(ImGui::GetItemRectMin().x + paste_offset_x * zoom_level, ImGui::GetItemRectMin().y + paste_offset_y * zoom_level);
                            
                            float scale_x = (crop_rect.width > 0) ? (float)preview_image_width / crop_rect.width : 1.0f;
                            float scale_y = (crop_rect.height > 0) ? (float)preview_image_height / crop_rect.height : 1.0f;

                            ImVec2 scale_start_relative(scale_marker.start_pos_px.x - crop_rect.x, scale_marker.start_pos_px.y - crop_rect.y);
                            ImVec2 scale_start_on_preview(scale_start_relative.x * scale_x, scale_start_relative.y * scale_y);
                            float scale_length_on_preview = scale_marker.length_px * scale_x;
                            ImVec2 scale_start_screen(image_area_screen_pos.x + scale_start_on_preview.x * zoom_level, image_area_screen_pos.y + scale_start_on_preview.y * zoom_level);
                            ImVec2 scale_end_screen(ImVec2(scale_start_screen.x + scale_length_on_preview * zoom_level, scale_start_screen.y));
                            ImU32 scale_line_color = ImGui::ColorConvertFloat4ToU32(scale_marker.color);
                            float line_thickness = scale_marker.thickness * scale_x * zoom_level;
                            draw_list->AddLine(scale_start_screen, scale_end_screen, scale_line_color, line_thickness);
                            draw_list->AddLine(ImVec2(scale_start_screen.x, scale_start_screen.y - 5), ImVec2(scale_start_screen.x, scale_start_screen.y + 5), scale_line_color, line_thickness);
                            draw_list->AddLine(ImVec2(scale_end_screen.x, scale_end_screen.y - 5.0f * scale_y * zoom_level), ImVec2(scale_end_screen.x, scale_end_screen.y + 5.0f * scale_y * zoom_level), scale_line_color, line_thickness);
                            float scaled_font_size_marker = scale_marker.font_size * scale_x * zoom_level;
                            ImVec2 text_size_scale = ImGui::CalcTextSize(scale_marker.text);
                            ImVec2 text_pos_scale(scale_start_screen.x + (scale_length_on_preview * zoom_level / 2.0f) - (text_size_scale.x * (scaled_font_size_marker / ImGui::GetFontSize()) / 2.0f), scale_start_screen.y - scaled_font_size_marker - (2 * zoom_level));
                            draw_list->AddText(NULL, scaled_font_size_marker, text_pos_scale, ImGui::ColorConvertFloat4ToU32(scale_marker.font_color), scale_marker.text);

                            for(const auto& tg : text_groups) {
                                ImVec2 main_pos_relative(tg.position_px.x - crop_rect.x, tg.position_px.y - crop_rect.y);
                                ImVec2 main_pos_on_preview(main_pos_relative.x * scale_x, main_pos_relative.y * scale_y);
                                ImVec2 main_pos_screen(image_area_screen_pos.x + main_pos_on_preview.x * zoom_level, image_area_screen_pos.y + main_pos_on_preview.y * zoom_level);
                                float scaled_main_font_size = tg.main_font_size * scale_x * zoom_level;
                                
                                ImVec2 main_text_size = ImGui::CalcTextSize(tg.main_text);
                                ImVec2 main_text_size_on_screen = { main_text_size.x * (scaled_main_font_size / ImGui::GetFontSize()), main_text_size.y * (scaled_main_font_size / ImGui::GetFontSize()) };
                                
                                draw_list->AddText(NULL, scaled_main_font_size, main_pos_screen, ImGui::ColorConvertFloat4ToU32(tg.main_color), tg.main_text);
                                
                                auto draw_sub_text = [&](const TextPart& part, ImVec2 base_pos, float base_font_size_scaled, ImVec2 main_size_on_screen) {
                                    if (strlen(part.text) > 0) {
                                        ImVec4 final_color = part.use_main_color ? tg.main_color : part.color;
                                        float part_font_size_scaled = base_font_size_scaled * part.font_size_scale;
                                        ImVec2 auto_pos = base_pos;
                                        
                                        if (&part == &tg.prescript) {
                                            ImVec2 pre_text_size = ImGui::CalcTextSize(part.text);
                                            float pre_width_on_screen = pre_text_size.x * (part_font_size_scaled / ImGui::GetFontSize());
                                            auto_pos.x -= pre_width_on_screen;
                                            auto_pos.y -= base_font_size_scaled * 0.3f;
                                        } else if (&part == &tg.superscript) {
                                            auto_pos.x += main_size_on_screen.x;
                                            auto_pos.y -= base_font_size_scaled * 0.3f;
                                        } else if (&part == &tg.subscript) {
                                            auto_pos.x += main_size_on_screen.x;
                                            auto_pos.y += base_font_size_scaled * 0.5f;
                                        }

                                        auto_pos.x += part.offset_px.x * zoom_level;
                                        auto_pos.y += part.offset_px.y * zoom_level;

                                        draw_list->AddText(NULL, part_font_size_scaled, auto_pos, ImGui::ColorConvertFloat4ToU32(final_color), part.text);
                                    }
                                };
                                draw_sub_text(tg.prescript, main_pos_screen, scaled_main_font_size, main_text_size_on_screen);
                                draw_sub_text(tg.superscript, main_pos_screen, scaled_main_font_size, main_text_size_on_screen);
                                draw_sub_text(tg.subscript, main_pos_screen, scaled_main_font_size, main_text_size_on_screen);
                            }

                            if (ImGui::IsWindowHovered()) {
                                float wheel = io.MouseWheel;
                                if (wheel != 0) {
                                    ImVec2 mouse_pos_in_window = ImVec2(io.MousePos.x - ImGui::GetItemRectMin().x, io.MousePos.y - ImGui::GetItemRectMin().y);
                                    ImVec2 mouse_pos_in_image(mouse_pos_in_window.x / zoom_level, mouse_pos_in_window.y / zoom_level);
                                    float old_zoom_level = zoom_level;
                                    zoom_level *= (wheel > 0) ? 1.1f : 0.9f;
                                    zoom_level = std::min(std::max(zoom_level, 0.1f), 10.0f);
                                    image_offset.x += (mouse_pos_in_image.x * old_zoom_level) - (mouse_pos_in_image.x * zoom_level);
                                    image_offset.y += (mouse_pos_in_image.y * old_zoom_level) - (mouse_pos_in_image.y * zoom_level);
                                }
                                if (ImGui::IsMouseDragging(ImGuiMouseButton_Left) && drag_state == DragState::None) {
                                    image_offset.x += io.MouseDelta.x;
                                    image_offset.y += io.MouseDelta.y;
                                }
                            }
                        } else {
                            ImGui::Text("Click 'Calculate Res' and then 'View Cropped' to generate a preview.");
                        }
                    } else { // --- FULL VIEW MODE ---
                       ImGui::SetCursorPos(ImVec2((ImGui::GetWindowSize().x - display_size.x) * 0.5f + image_offset.x, (ImGui::GetWindowSize().y - display_size.y) * 0.5f + image_offset.y));
                        ImGui::Image((void*)(intptr_t)currentImage->textureID, display_size, ImVec2(0,0), ImVec2(1,1), ImVec4(1,1,1,1), ImVec4(0,0,0,0));
                        
                        if (is_editing_crop) {
                            ImU32 crop_box_outline_color = IM_COL32(0, 0, 0, 255);
                            ImU32 crop_box_color = IM_COL32(0, 255, 255, 255);
                            ImVec2 rect_min_screen(image_screen_pos.x + crop_rect.x * zoom_level, image_screen_pos.y + crop_rect.y * zoom_level);
                            ImVec2 rect_max_screen(ImVec2(rect_min_screen.x + crop_rect.width * zoom_level, rect_min_screen.y + crop_rect.height * zoom_level));
                            draw_list->AddRect(rect_min_screen, rect_max_screen, crop_box_outline_color, 0.0f, 0, 3.0f);
                            draw_list->AddRect(rect_min_screen, rect_max_screen, crop_box_color, 0.0f, 0, 1.0f);
                        }
                        
                        ImVec2 scale_start_screen(image_screen_pos.x + scale_marker.start_pos_px.x * zoom_level, image_screen_pos.y + scale_marker.start_pos_px.y * zoom_level);
                        ImVec2 scale_end_screen(ImVec2(scale_start_screen.x + scale_marker.length_px * zoom_level, scale_start_screen.y));
                        ImU32 scale_line_color = ImGui::ColorConvertFloat4ToU32(scale_marker.color);
                        draw_list->AddLine(scale_start_screen, scale_end_screen, scale_line_color, scale_marker.thickness * zoom_level);
                        draw_list->AddLine(ImVec2(scale_start_screen.x, scale_start_screen.y - 5.0f * zoom_level), ImVec2(scale_start_screen.x, scale_start_screen.y + 5.0f * zoom_level), scale_line_color, scale_marker.thickness * zoom_level);
                        draw_list->AddLine(ImVec2(scale_end_screen.x, scale_end_screen.y - 5.0f * zoom_level), ImVec2(scale_end_screen.x, scale_end_screen.y + 5.0f * zoom_level), scale_line_color, scale_marker.thickness * zoom_level);
                        ImVec2 text_size_scale = ImGui::CalcTextSize(scale_marker.text);
                        draw_list->AddText(NULL, scale_marker.font_size * zoom_level, ImVec2(scale_start_screen.x + (scale_marker.length_px * zoom_level / 2) - text_size_scale.x * (scale_marker.font_size * zoom_level / ImGui::GetFontSize()) / 2.0f, scale_start_screen.y - (scale_marker.font_size * zoom_level) - 2.0f * zoom_level), ImGui::ColorConvertFloat4ToU32(scale_marker.font_color), scale_marker.text);

                        for (int i=0; i < text_groups.size(); ++i) {
                            const auto& tg = text_groups[i];
                            float scaled_main_font_size = tg.main_font_size * zoom_level;
                            ImVec2 main_text_pos_screen(image_screen_pos.x + tg.position_px.x * zoom_level, image_screen_pos.y + tg.position_px.y * zoom_level);
                            ImVec2 main_text_size = ImGui::CalcTextSize(tg.main_text);
                            ImVec2 main_text_size_on_screen = { main_text_size.x * (scaled_main_font_size / ImGui::GetFontSize()), main_text_size.y * (scaled_main_font_size / ImGui::GetFontSize()) };
                            draw_list->AddText(NULL, scaled_main_font_size, main_text_pos_screen, ImGui::ColorConvertFloat4ToU32(tg.main_color), tg.main_text);
                            auto draw_sub_text = [&](const TextPart& part, ImVec2 base_pos, float base_font_size_scaled, ImVec2 main_size_on_screen) {
                                if (strlen(part.text) > 0) {
                                    ImVec4 final_color = part.use_main_color ? tg.main_color : part.color;
                                    float part_font_size_scaled = base_font_size_scaled * part.font_size_scale;
                                    ImVec2 auto_pos = base_pos;
                                    if (&part == &tg.prescript) {
                                        ImVec2 pre_text_size = ImGui::CalcTextSize(part.text);
                                        float pre_width_on_screen = pre_text_size.x * (part_font_size_scaled / ImGui::GetFontSize());
                                        auto_pos.x -= pre_width_on_screen;
                                        auto_pos.y -= base_font_size_scaled * 0.3f;
                                    } else if (&part == &tg.superscript) {
                                        auto_pos.x += main_size_on_screen.x;
                                        auto_pos.y -= base_font_size_scaled * 0.3f;
                                    } else if (&part == &tg.subscript) {
                                        auto_pos.x += main_size_on_screen.x;
                                        auto_pos.y += base_font_size_scaled * 0.5f;
                                    }
                                    auto_pos.x += part.offset_px.x * zoom_level;
                                    auto_pos.y += part.offset_px.y * zoom_level;
                                    draw_list->AddText(NULL, part_font_size_scaled, auto_pos, ImGui::ColorConvertFloat4ToU32(final_color), part.text);
                                }
                            };
                            draw_sub_text(tg.prescript, main_text_pos_screen, scaled_main_font_size, main_text_size_on_screen);
                            draw_sub_text(tg.superscript, main_text_pos_screen, scaled_main_font_size, main_text_size_on_screen);
                            draw_sub_text(tg.subscript, main_text_pos_screen, scaled_main_font_size, main_text_size_on_screen);
                        }
                        
                        bool is_hovering_crop_handle = false;
                        bool is_dragging_crop_handle = (drag_state >= DragState::ResizingCropTL && drag_state <= DragState::ResizingCropR);
                        
                        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup)) {
                            const float handle_size = 8.0f;
                            
                            ImVec2 rect_min_screen(image_screen_pos.x + crop_rect.x * zoom_level, image_screen_pos.y + crop_rect.y * zoom_level);
                            ImVec2 rect_max_screen(ImVec2(rect_min_screen.x + crop_rect.width * zoom_level, rect_min_screen.y + crop_rect.height * zoom_level));
                            ImRect crop_corner_tl(ImVec2(rect_min_screen.x - handle_size, rect_min_screen.y - handle_size), ImVec2(rect_min_screen.x + handle_size, rect_min_screen.y + handle_size));
                            ImRect crop_corner_tr(ImVec2(rect_max_screen.x - handle_size, rect_min_screen.y - handle_size), ImVec2(rect_max_screen.x + handle_size, rect_min_screen.y + handle_size));
                            ImRect crop_corner_bl(ImVec2(rect_min_screen.x - handle_size, rect_max_screen.y - handle_size), ImVec2(rect_min_screen.x + handle_size, rect_max_screen.y + handle_size));
                            ImRect crop_corner_br(ImVec2(rect_max_screen.x - handle_size, rect_max_screen.y - handle_size), ImVec2(rect_max_screen.x + handle_size, rect_max_screen.y + handle_size));
                            ImRect crop_edge_top(ImVec2(rect_min_screen.x + handle_size, rect_min_screen.y - handle_size), ImVec2(rect_max_screen.x - handle_size, rect_min_screen.y + handle_size));
                            ImRect crop_edge_bottom(ImVec2(rect_min_screen.x + handle_size, rect_max_screen.y - handle_size), ImVec2(rect_max_screen.x - handle_size, rect_max_screen.y + handle_size));
                            ImRect crop_edge_left(ImVec2(rect_min_screen.x - handle_size, rect_min_screen.y + handle_size), ImVec2(rect_min_screen.x + handle_size, rect_max_screen.y - handle_size));
                            ImRect crop_edge_right(ImVec2(rect_max_screen.x - handle_size, rect_min_screen.y + handle_size), ImVec2(rect_max_screen.x + handle_size, rect_max_screen.y - handle_size));
                            ImRect crop_body(rect_min_screen, rect_max_screen);
                            is_hovering_crop_handle = is_editing_crop && (crop_corner_tl.Contains(io.MousePos) || crop_corner_tr.Contains(io.MousePos) || crop_corner_bl.Contains(io.MousePos) || crop_corner_br.Contains(io.MousePos) || crop_edge_top.Contains(io.MousePos) || crop_edge_bottom.Contains(io.MousePos) || crop_edge_left.Contains(io.MousePos) || crop_edge_right.Contains(io.MousePos));
                            
                            ImRect scale_marker_start_handle(ImVec2(scale_start_screen.x - handle_size, scale_start_screen.y - handle_size), ImVec2(scale_start_screen.x + handle_size, scale_start_screen.y + handle_size));
                            ImRect scale_marker_end_handle(ImVec2(scale_end_screen.x - handle_size, scale_end_screen.y - handle_size), ImVec2(scale_end_screen.x + handle_size, scale_end_screen.y + handle_size));
                            ImRect scale_marker_body(scale_start_screen, scale_end_screen); scale_marker_body.Expand(handle_size);
                            
                            if (!ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                                bool overlay_hovered = false;
                                ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
                                if(is_editing_overlays) {
                                    if (scale_marker_start_handle.Contains(io.MousePos) || scale_marker_end_handle.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW); overlay_hovered = true; }
                                    for (int i = text_groups.size() - 1; i >= 0 && !overlay_hovered; --i) {
                                        const auto& tg = text_groups[i];
                                        float scaled_font_size = tg.main_font_size * zoom_level;
                                        ImVec2 text_size = ImGui::CalcTextSize(tg.main_text);
                                        ImVec2 text_pos_screen(image_screen_pos.x + tg.position_px.x * zoom_level, image_screen_pos.y + tg.position_px.y * zoom_level);
                                        ImRect tg_rect(text_pos_screen, ImVec2(text_pos_screen.x + text_size.x * (scaled_font_size / ImGui::GetFontSize()), text_pos_screen.y + text_size.y * (scaled_font_size / ImGui::GetFontSize())));
                                        if (tg_rect.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); overlay_hovered = true; break; }
                                    }
                                    if(!overlay_hovered && scale_marker_body.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); overlay_hovered = true; }
                                }
                                if (is_editing_crop && !overlay_hovered) {
                                    if (crop_corner_tl.Contains(io.MousePos) || crop_corner_br.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE); }
                                    else if (crop_corner_tr.Contains(io.MousePos) || crop_corner_bl.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW); }
                                    else if (crop_edge_top.Contains(io.MousePos) || crop_edge_bottom.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS); }
                                    else if (crop_edge_left.Contains(io.MousePos) || crop_edge_right.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW); }
                                    else if (crop_body.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }
                                }
                            }
                            
                            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                                bool hit_found = false;
                                if (is_editing_overlays || is_editing_crop) { state_before_drag = GetCurrentState(); }

                                if (is_editing_overlays) {
                                    if (scale_marker_start_handle.Contains(io.MousePos)) { drag_state = DragState::DraggingScaleMarkerStart; hit_found = true; }
                                    else if (scale_marker_end_handle.Contains(io.MousePos)) { drag_state = DragState::DraggingScaleMarkerEnd; hit_found = true; }
                                    if (!hit_found) {
                                        for (int i = text_groups.size() - 1; i >= 0; --i) {
                                            const auto& tg = text_groups[i];
                                            float scaled_font_size = tg.main_font_size * zoom_level;
                                            ImVec2 text_size = ImGui::CalcTextSize(tg.main_text);
                                            ImVec2 text_pos_screen(image_screen_pos.x + tg.position_px.x * zoom_level, image_screen_pos.y + tg.position_px.y * zoom_level);
                                            ImRect tg_rect(text_pos_screen, ImVec2(text_pos_screen.x + text_size.x * (scaled_font_size / ImGui::GetFontSize()), text_pos_screen.y + text_size.y * (scaled_font_size / ImGui::GetFontSize())));
                                            if (tg_rect.Contains(io.MousePos)) {
                                                drag_state = DragState::DraggingTextGroup; dragged_item_index = i; selected_textgroup_index = i; hit_found = true; break;
                                            }
                                        }
                                    }
                                    if(!hit_found && scale_marker_body.Contains(io.MousePos)) { drag_state = DragState::DraggingScaleMarkerBody; hit_found = true; }
                                }
                                
                                if (!hit_found && is_editing_crop) {
                                    if (crop_corner_tl.Contains(io.MousePos)) { drag_state = DragState::ResizingCropTL; loupe_center_in_image = ImVec2(crop_rect.x, crop_rect.y); hit_found = true; }
                                    else if (crop_corner_br.Contains(io.MousePos)) { drag_state = DragState::ResizingCropBR; loupe_center_in_image = ImVec2(crop_rect.x + crop_rect.width, crop_rect.y + crop_rect.height); hit_found = true; }
                                    else if (crop_corner_tr.Contains(io.MousePos)) { drag_state = DragState::ResizingCropTR; loupe_center_in_image = ImVec2(crop_rect.x + crop_rect.width, crop_rect.y); hit_found = true; }
                                    else if (crop_corner_bl.Contains(io.MousePos)) { drag_state = DragState::ResizingCropBL; loupe_center_in_image = ImVec2(crop_rect.x, crop_rect.y + crop_rect.height); hit_found = true; }
                                    else if (crop_edge_top.Contains(io.MousePos)) { drag_state = DragState::ResizingCropT; hit_found = true; }
                                    else if (crop_edge_bottom.Contains(io.MousePos)) { drag_state = DragState::ResizingCropB; hit_found = true; }
                                    else if (crop_edge_left.Contains(io.MousePos)) { drag_state = DragState::ResizingCropL; hit_found = true; }
                                    else if (crop_edge_right.Contains(io.MousePos)) { drag_state = DragState::ResizingCropR; hit_found = true; }
                                    else if (crop_body.Contains(io.MousePos)) { drag_state = DragState::DraggingCropBody; hit_found = true; }
                                }

                                if (!hit_found) {
                                    drag_state = DragState::DraggingImage;
                                }
                            }

                            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                               ImVec2 effective_mouse_delta = io.MouseDelta;
                                if (io.KeyAlt) { effective_mouse_delta.x *= 0.1f; effective_mouse_delta.y *= 0.1f; }
                                ImVec2 delta_in_image_space(effective_mouse_delta.x / zoom_level, effective_mouse_delta.y / zoom_level);
                                switch (drag_state) {
                                    case DragState::DraggingImage: image_offset.x += effective_mouse_delta.x; image_offset.y += effective_mouse_delta.y; break;
                                    case DragState::DraggingTextGroup: 
                                        if(dragged_item_index != -1) { text_groups[dragged_item_index].position_px.x += delta_in_image_space.x; text_groups[dragged_item_index].position_px.y += delta_in_image_space.y; } break;
                                    case DragState::DraggingScaleMarkerBody: scale_marker.start_pos_px.x += delta_in_image_space.x; scale_marker.start_pos_px.y += delta_in_image_space.y; break;
                                    case DragState::DraggingScaleMarkerStart: scale_marker.start_pos_px.x += delta_in_image_space.x; scale_marker.length_px -= delta_in_image_space.x; scale_marker.start_pos_px.y += delta_in_image_space.y; break;
                                    case DragState::DraggingScaleMarkerEnd: scale_marker.length_px += delta_in_image_space.x; scale_marker.start_pos_px.y += delta_in_image_space.y; break;
                                    case DragState::DraggingCropBody: crop_rect.x += delta_in_image_space.x; crop_rect.y += delta_in_image_space.y; break;
                                    case DragState::ResizingCropT: crop_rect.y += delta_in_image_space.y; crop_rect.height -= delta_in_image_space.y; break;
                                    case DragState::ResizingCropB: crop_rect.height += delta_in_image_space.y; break;
                                    case DragState::ResizingCropL: crop_rect.x += delta_in_image_space.x; crop_rect.width -= delta_in_image_space.x; break;
                                    case DragState::ResizingCropR: crop_rect.width += delta_in_image_space.x; break;
                                    case DragState::ResizingCropTL: crop_rect.x += delta_in_image_space.x; crop_rect.y += delta_in_image_space.y; crop_rect.width -= delta_in_image_space.x; crop_rect.height -= delta_in_image_space.y; loupe_center_in_image = ImVec2(crop_rect.x, crop_rect.y); break;
                                    case DragState::ResizingCropTR: crop_rect.y += delta_in_image_space.y; crop_rect.width += delta_in_image_space.x; crop_rect.height -= delta_in_image_space.y; loupe_center_in_image = ImVec2(crop_rect.x + crop_rect.width, crop_rect.y); break;
                                    case DragState::ResizingCropBL: crop_rect.x += delta_in_image_space.x; crop_rect.height += delta_in_image_space.y; crop_rect.width -= delta_in_image_space.x; loupe_center_in_image = ImVec2(crop_rect.x, crop_rect.y + crop_rect.height); break;
                                    case DragState::ResizingCropBR: crop_rect.width += delta_in_image_space.x; crop_rect.height += delta_in_image_space.y; loupe_center_in_image = ImVec2(crop_rect.x + crop_rect.width, crop_rect.y + crop_rect.height); break;
                                    default: break;
                                }
                            }
                            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                                if (drag_state != DragState::None && drag_state != DragState::DraggingImage) {
                                    PushUndoState(state_before_drag);
                                }
                                drag_state = DragState::None; dragged_item_index = -1; 
                            }
                            
                            if (ImGui::IsWindowHovered()) {
                                float wheel = io.MouseWheel;
                                if (wheel != 0) {
                                    ImVec2 mouse_pos_in_image( (io.MousePos.x - image_screen_pos.x) / zoom_level, (io.MousePos.y - image_screen_pos.y) / zoom_level);
                                    float old_zoom_level = zoom_level;
                                    zoom_level *= (wheel > 0) ? 1.1f : 0.9f;
                                    zoom_level = std::min(std::max(zoom_level, 0.1f), 10.0f);
                                    image_offset.x += (mouse_pos_in_image.x * old_zoom_level) - (mouse_pos_in_image.x * zoom_level);
                                    image_offset.y += (mouse_pos_in_image.y * old_zoom_level) - (mouse_pos_in_image.y * zoom_level);
                                }
                            }
                            
                            if (crop_rect.width < 10.0f) { if (drag_state == DragState::ResizingCropL || drag_state == DragState::ResizingCropTL || drag_state == DragState::ResizingCropBL) crop_rect.x += crop_rect.width - 10.0f; crop_rect.width = 10.0f; }
                            if (crop_rect.height < 10.0f) { if (drag_state == DragState::ResizingCropT || drag_state == DragState::ResizingCropTL || drag_state == DragState::ResizingCropTR) crop_rect.y += crop_rect.height - 10.0f; crop_rect.height = 10.0f; }
                            
                            if ((is_hovering_crop_handle || is_dragging_crop_handle) && is_editing_crop) {
                                const float loupe_size = 128.0f;
                                const float loupe_magnification = 4.0f;
                                ImVec2 loupe_pos(io.MousePos.x + 20, io.MousePos.y + 20);
                                if (loupe_pos.x + loupe_size > io.DisplaySize.x) { loupe_pos.x = io.MousePos.x - loupe_size - 20; }
                                if (loupe_pos.y + loupe_size > io.DisplaySize.y) { loupe_pos.y = io.MousePos.y - loupe_size - 20; }
                                float src_half_size_in_image_pixels = (loupe_size / loupe_magnification) / 2.0f;
                                ImVec2 uv0((loupe_center_in_image.x - src_half_size_in_image_pixels) / currentImage->width, (loupe_center_in_image.y - src_half_size_in_image_pixels) / currentImage->height);
                                ImVec2 uv1(ImVec2((loupe_center_in_image.x + src_half_size_in_image_pixels) / currentImage->width, (loupe_center_in_image.y + src_half_size_in_image_pixels) / currentImage->height));
                                ImGui::SetNextWindowPos(loupe_pos);
                                ImGui::SetNextWindowSize(ImVec2(loupe_size, loupe_size));
                                ImGui::Begin("##Loupe", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_NoInputs);
                                ImGui::Image((void*)(intptr_t)currentImage->textureID, ImGui::GetContentRegionAvail(), uv0, uv1);
                                ImDrawList* loupe_draw_list = ImGui::GetWindowDrawList();
                                ImVec2 window_pos = ImGui::GetWindowPos();
                                ImVec2 center(window_pos.x + loupe_size / 2.0f, window_pos.y + loupe_size / 2.0f);
                                float crosshair_len = 12.0f;
                                loupe_draw_list->AddLine(ImVec2(center.x, center.y - crosshair_len), ImVec2(center.x, center.y + crosshair_len), IM_COL32(0, 0, 0, 255), 3.0f);
                                loupe_draw_list->AddLine(ImVec2(center.x - crosshair_len, center.y), ImVec2(center.x + crosshair_len, center.y), IM_COL32(0, 0, 0, 255), 3.0f);
                                loupe_draw_list->AddLine(ImVec2(center.x, center.y - crosshair_len), ImVec2(center.x, center.y + crosshair_len), IM_COL32(255, 0, 0, 255), 1.0f);
                                loupe_draw_list->AddLine(ImVec2(center.x - crosshair_len, center.y), ImVec2(center.x + crosshair_len, center.y), IM_COL32(255, 0, 0, 255), 1.0f);
                                ImGui::End();
                            }
                        }
                    }
                }
                ImGui::EndChild();
                ImGui::PopStyleColor();

            } else {
                ImGui::Text("Please select an image from the list to preview.");
            }
        }
        ImGui::End();

        // Rendering and cleanup
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.45f, 0.55f, 0.60f, 1.00f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    DeletePreviewTexture();
    images.clear();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}