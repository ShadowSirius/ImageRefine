#include <iostream>
#include <vector>
#include <string>
#include <memory>
#include <sstream>
#include <algorithm>
#include <filesystem>
#include <fstream>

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

// --- Custom Drawing ---
#include "image_drawing.h"
#include "imgui_impl_opengl3.h" // For font texture reloading

// --- JSON Library ---
#include "json.hpp"

// for convenience
using json = nlohmann::json;


// --- Global App Settings ---
static char current_font_path[512] = "";
static float base_font_size = 14.0f;
static float highDPIscaleFactor = 1.0f;


// --- Font Loading Helper ---
// Reloads the font atlas with the current font settings.
void LoadAppFont() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    ImFontConfig font_cfg;
    font_cfg.OversampleH = 2;
    font_cfg.OversampleV = 2;

    // Load the default ImGui font as a fallback.
    io.Fonts->AddFontDefault();

    // Load the custom font if the path is set and valid.
    if (strlen(current_font_path) > 0) {
        if (std::filesystem::exists(current_font_path)) {
            // Add the custom font. Upon success, ImGui will use the last font added as default for rendering.
            io.Fonts->AddFontFromFileTTF(current_font_path, base_font_size * highDPIscaleFactor, &font_cfg);
        } else {
            std::cerr << "Warning: Font file not found, using default: " << current_font_path << std::endl;
        }
    }

    // The backend needs to be told to recreate all device objects (including the font texture).
    ImGui_ImplOpenGL3_DestroyDeviceObjects();
    ImGui_ImplOpenGL3_CreateDeviceObjects();
}


// --- Data Structures ---
struct LoadedImage {
    std::string path; int width = 0; int height = 0; GLuint textureID = 0;
    ~LoadedImage() { if (textureID != 0) { glDeleteTextures(1, &textureID); } }
};
struct CropRectangle { float x = 50.0f, y = 50.0f; float width = 100.0f, height = 100.0f; };

struct TextBox {
    char text[128] = "Sample Text";
    ImVec2 position_px = {100, 100};
    float font_size = 16.0f;
    ImVec4 color = {1.0f, 1.0f, 1.0f, 1.0f};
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
    std::vector<TextBox> text_boxes;
    TimeScaleMarker scale_marker;
};

struct AppState {
    CropRectangle rect;
    std::vector<TextBox> text_boxes;
    TimeScaleMarker scale_marker;
};


// --- JSON Serialization/Deserialization ---
void to_json(json& j, const ImVec4& v) { j = {v.x, v.y, v.z, v.w}; }
void from_json(const json& j, ImVec4& v) { j[0].get_to(v.x); j[1].get_to(v.y); j[2].get_to(v.z); j[3].get_to(v.w); }
void to_json(json& j, const ImVec2& v) { j = {v.x, v.y}; }
void from_json(const json& j, ImVec2& v) { j[0].get_to(v.x); j[1].get_to(v.y); }
void to_json(json& j, const CropRectangle& r) { j = json{{"x", r.x}, {"y", r.y}, {"width", r.width}, {"height", r.height}}; }
void from_json(const json& j, CropRectangle& r) { j.at("x").get_to(r.x); j.at("y").get_to(r.y); j.at("width").get_to(r.width); j.at("height").get_to(r.height); }
void to_json(json& j, const TextBox& t) { j = json{{"text", std::string(t.text)}, {"position_px", t.position_px}, {"font_size", t.font_size}, {"color", t.color}}; }
void from_json(const json& j, TextBox& t) { 
    std::string text_str; j.at("text").get_to(text_str);
    strncpy(t.text, text_str.c_str(), sizeof(t.text) - 1);
    t.text[sizeof(t.text) - 1] = '\0';
    j.at("position_px").get_to(t.position_px); j.at("font_size").get_to(t.font_size); j.at("color").get_to(t.color);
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
void to_json(json& j, const CropPreset& p) { j = json{{"name", p.name}, {"rect", p.rect}, {"text_boxes", p.text_boxes}, {"scale_marker", p.scale_marker}}; }
void from_json(const json& j, CropPreset& p) {
    j.at("name").get_to(p.name); j.at("rect").get_to(p.rect);
    if (j.contains("text_boxes")) j.at("text_boxes").get_to(p.text_boxes);
    if (j.contains("scale_marker")) j.at("scale_marker").get_to(p.scale_marker);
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
static bool is_preview_dirty = true;

void DeletePreviewTexture() {
    if (preview_texture_id != 0) {
        glDeleteTextures(1, &preview_texture_id);
        preview_texture_id = 0;
        preview_width = 0;
        preview_height = 0;
    }
}

void GeneratePreviewTexture(
    const char* image_path,
    const CropRectangle& crop,
    int output_w, int output_h,
    GLuint* out_texture, int* out_w, int* out_h
) {
    if (output_w <= 0 || output_h <= 0) return;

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

    std::vector<unsigned char> resized_data((size_t)output_w * output_h * 4);
    stbir_resize_uint8_linear(cropped_data.data(), crop_w, crop_h, 0, resized_data.data(), output_w, output_h, 0, STBIR_RGBA);

    if (*out_texture != 0) {
        glDeleteTextures(1, out_texture);
    }
    glGenTextures(1, out_texture);
    glBindTexture(GL_TEXTURE_2D, *out_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, output_w, output_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, resized_data.data());

    *out_w = output_w;
    *out_h = output_h;
}


enum class PreviewMode { FullView, CroppedPreview };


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

    // Add fonts before the first NewFrame(). It will build the atlas automatically.
    ImFontConfig font_cfg;
    font_cfg.OversampleH = 2;
    font_cfg.OversampleV = 2;
    io.Fonts->AddFontDefault(); // Base default font
    if (strlen(current_font_path) > 0) {
        io.Fonts->AddFontFromFileTTF(current_font_path, base_font_size * highDPIscaleFactor, &font_cfg);
    }

    // --- Application State ---
    std::vector<std::unique_ptr<LoadedImage>> images;
    int selectedImageIndex = -1;
    int highlightedImageIndex = -1;
    
    static CropRectangle crop_rect;
    static TimeScaleMarker scale_marker;
    static std::vector<TextBox> text_boxes;

    static std::string export_status_message = "";
    static PreviewMode preview_mode = PreviewMode::FullView;
    static int final_w = 0, final_h = 0;
    static bool is_editing_crop = false;
    static bool is_editing_overlays = false;

    static std::vector<CropPreset> saved_presets;
    static int selected_preset_index = -1;
    static char preset_name_buffer[128] = "";

    static int selected_textbox_index = -1;

    const std::string preset_filename = "presets.json";
    LoadPresetsFromFile(preset_filename, saved_presets);

    static std::vector<AppState> undo_stack;
    static std::vector<AppState> redo_stack;
    
    auto GetCurrentState = [&]() { return AppState{crop_rect, text_boxes, scale_marker}; };
    auto RestoreState = [&](const AppState& state) { crop_rect = state.rect; text_boxes = state.text_boxes; scale_marker = state.scale_marker; is_preview_dirty = true; };
    auto PushUndoState = [&](const AppState& state) { undo_stack.push_back(state); redo_stack.clear(); };

    // --- Main Loop ---
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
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
            ImGui::DockBuilderSplitNode(dockspace_id, ImGuiDir_Left, 0.25f, &dock_left_id, &dock_right_id);
            ImGui::DockBuilderDockWindow("Editor", dock_left_id);
            ImGui::DockBuilderDockWindow("Image Preview", dock_right_id);
            ImGui::DockBuilderFinish(dockspace_id);
        }
        ImGui::End();

        ImGui::Begin("Editor");
        {
            ImGui::Text("Loaded Images (Double-click to load)");
            ImGui::BeginChild("ImageList", ImVec2(0, 120), true);
            for (int i = 0; i < images.size(); ++i) {
                std::string filename_str = std::filesystem::path(images[i]->path).filename().string();
                const bool is_highlighted = (highlightedImageIndex == i);
                if (ImGui::Selectable(filename_str.c_str(), is_highlighted)) { highlightedImageIndex = i; }
                if (is_highlighted && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                    DeletePreviewTexture();
                    is_preview_dirty = true;
                    selectedImageIndex = i;
                    preview_mode = PreviewMode::FullView;
                    is_editing_crop = false;
                    is_editing_overlays = false;
                    undo_stack.clear(); redo_stack.clear();
                }
            }
            ImGui::EndChild();
            if (ImGui::Button("Load Images...")) {
                char const * filterPatterns[4] = { "*.jpg", "*.jpeg", "*.png", "*.bmp" };
                char const * selectedPaths = tinyfd_openFileDialog("Choose image file(s)", "", 4, filterPatterns, "Image Files", 1);
                if (selectedPaths) { std::stringstream ss(selectedPaths); std::string path; while (std::getline(ss, path, '|')) { AddImageToList(path, images); } }
            }
            ImGui::SameLine();
            if (ImGui::Button("Delete Selected")) { 
                if (highlightedImageIndex != -1 && highlightedImageIndex < images.size()) {
                    if (selectedImageIndex == highlightedImageIndex) { selectedImageIndex = -1; }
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
                        text_boxes = saved_presets[i].text_boxes;
                        is_preview_dirty = true;
                    }
                    if (selected_preset_index == i) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (ImGui::Button("Save...")) { memset(preset_name_buffer, 0, sizeof(preset_name_buffer)); ImGui::OpenPopup("Save Preset"); }
            ImGui::BeginDisabled(selected_preset_index == -1);
            {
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
                    saved_presets.push_back({preset_name_buffer, crop_rect, text_boxes, scale_marker});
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
                    char const * filterPatterns[2] = { "*.ttf", "*.otf" };
                    char const * selectedPath = tinyfd_openFileDialog("Select Font File", "C:/Windows/Fonts/", 2, filterPatterns, "Font Files", 0);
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

            ImGui::Text("Editing");
            const char* edit_crop_text = is_editing_crop ? "Finish Crop Edit" : "Edit Crop";
            if (ImGui::Button(edit_crop_text)) { is_editing_crop = !is_editing_crop; }
            ImGui::SameLine();
            const char* edit_overlays_text = is_editing_overlays ? "Finish Overlay Edit" : "Edit Overlays";
            if(ImGui::Button(edit_overlays_text)) { is_editing_overlays = !is_editing_overlays; }

            if (ImGui::Button("View Cropped")) { preview_mode = PreviewMode::CroppedPreview; is_editing_crop = false; is_editing_overlays = false; is_preview_dirty = true; }
            if(preview_mode == PreviewMode::CroppedPreview) { ImGui::SameLine(); if(ImGui::Button("View Full")) { preview_mode = PreviewMode::FullView; } }
            
            bool made_change = false;
            ImGui::Separator();
            ImGui::Text("Crop Parameters");
            ImGui::BeginDisabled(!is_editing_crop);
            {
                if(ImGui::InputFloat("Pos X", &crop_rect.x, 1.0f, 10.0f, "%.1f")) { made_change = true; is_preview_dirty = true; }
                if(ImGui::InputFloat("Pos Y", &crop_rect.y, 1.0f, 10.0f, "%.1f")) { made_change = true; is_preview_dirty = true; }
                if(ImGui::InputFloat("Width", &crop_rect.width, 1.0f, 10.0f, "%.1f")) { made_change = true; is_preview_dirty = true; }
                if(ImGui::InputFloat("Height", &crop_rect.height, 1.0f, 10.0f, "%.1f")) { made_change = true; is_preview_dirty = true; }
            }
            ImGui::EndDisabled();

            ImGui::Separator();
            ImGui::Text("Export Scaling");
            static float calibration_length_mm = 100.0f;
            static float desired_output_long_side_mm = 50.0f;
            static ImVec2 aspect_ratio = {16, 9};
            ImGui::InputFloat("Scale Marker is (mm)", &calibration_length_mm, 1.0f, 10.0f, "%.2f");
            ImGui::InputFloat("Output Long Side (mm)", &desired_output_long_side_mm, 1.0f, 10.0f, "%.2f");
            ImGui::InputFloat2("Aspect Ratio", &aspect_ratio.x, "%.1f");
            if (ImGui::Button("Calculate Output Res")) {
                if (calibration_length_mm > 0 && scale_marker.length_px > 0 && aspect_ratio.x > 0 && aspect_ratio.y > 0) {
                    float pixels_per_mm = scale_marker.length_px / calibration_length_mm;
                    float long_side_pixels = desired_output_long_side_mm * pixels_per_mm;

                    bool is_landscape = aspect_ratio.x >= aspect_ratio.y;
                    if (is_landscape) { // Width is the long side
                        final_w = (int)long_side_pixels;
                        final_h = (int)(final_w * (aspect_ratio.y / aspect_ratio.x));
                    } else { // Height is the long side
                        final_h = (int)long_side_pixels;
                        final_w = (int)(final_h * (aspect_ratio.x / aspect_ratio.y));
                    }
                } else {
                    final_w = 0; final_h = 0;
                }
                is_preview_dirty = true;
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
            if (ImGui::CollapsingHeader("Text Boxes")) {
                ImGui::BeginDisabled(!is_editing_overlays);
                if (ImGui::Button("Add Text Box")) { PushUndoState(GetCurrentState()); text_boxes.push_back(TextBox()); }
                ImGui::SameLine();
                ImGui::BeginDisabled(selected_textbox_index == -1);
                if (ImGui::Button("Delete Selected Text")) {
                    if(selected_textbox_index != -1 && selected_textbox_index < text_boxes.size()) {
                        PushUndoState(GetCurrentState());
                        text_boxes.erase(text_boxes.begin() + selected_textbox_index);
                        selected_textbox_index = -1;
                    }
                }
                ImGui::EndDisabled();
                ImGui::BeginChild("TextBoxList", ImVec2(0, 80), true);
                for (int i = 0; i < text_boxes.size(); ++i) {
                    if (ImGui::Selectable(text_boxes[i].text, selected_textbox_index == i)) { selected_textbox_index = i; }
                }
                ImGui::EndChild();
                if (selected_textbox_index != -1 && selected_textbox_index < text_boxes.size()) {
                    TextBox& tb = text_boxes[selected_textbox_index];
                    if(ImGui::InputText("Text##TB", tb.text, sizeof(tb.text))) made_change = true;
                    if(ImGui::InputFloat2("Position##TB", &tb.position_px.x, "%.1f")) made_change = true;
                    if(ImGui::InputFloat("Font Size##TB", &tb.font_size, 1.0f, 0.0f, "%.1f")) made_change = true;
                    if(ImGui::ColorEdit4("Color##TB", &tb.color.x)) made_change = true;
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
                    const char* output_folder = tinyfd_selectFolderDialog("Select Output Folder", "");
                    if (output_folder) {
                        int success_count = 0;
                        export_status_message = "Exporting...";
                        for (const auto& image_to_process : images) {
                            int w, h, channels;
                            unsigned char* source_data = stbi_load(image_to_process->path.c_str(), &w, &h, &channels, 4);
                            if (source_data) {
                                int crop_x = std::max(0, (int)crop_rect.x);
                                int crop_y = std::max(0, (int)crop_rect.y);
                                int crop_w = std::min((int)crop_rect.width, w - crop_x);
                                int crop_h = std::min((int)crop_rect.height, h - crop_y);
                                if (crop_w > 0 && crop_h > 0) {
                                    std::vector<unsigned char> cropped_data( (size_t)crop_w * crop_h * 4);
                                    for (int row = 0; row < crop_h; ++row) {
                                        unsigned char* src_ptr = source_data + ((long long)(crop_y + row) * w + crop_x) * 4;
                                        unsigned char* dst_ptr = cropped_data.data() + (long long)row * crop_w * 4;
                                        memcpy(dst_ptr, src_ptr, (size_t)crop_w * 4);
                                    }
                                    
                                    unsigned char* final_data = cropped_data.data();
                                    int final_width = crop_w;
                                    int final_height = crop_h;
                                    std::vector<unsigned char> resized_data;

                                    if (final_w > 0 && final_h > 0) {
                                        resized_data.resize((size_t)final_w * final_h * 4);
                                        stbir_resize_uint8_linear(cropped_data.data(), crop_w, crop_h, 0, resized_data.data(), final_w, final_h, 0, STBIR_RGBA);
                                        final_data = resized_data.data();
                                        final_width = final_w;
                                        final_height = final_h;
                                    }

                                    // --- Render Overlays onto the final image data ---
                                    static std::vector<char> font_buffer;
                                    static stbtt_fontinfo font_info;
                                    static bool font_loaded = false;
                                    if (!font_loaded) {
                                        font_buffer = read_font_file("libs/imgui/misc/fonts/DroidSans.ttf");
                                        if (!font_buffer.empty()) {
                                            if (stbtt_InitFont(&font_info, (const unsigned char*)font_buffer.data(), stbtt_GetFontOffsetForIndex((const unsigned char*)font_buffer.data(), 0))) {
                                                font_loaded = true;
                                            } else {
                                                std::cerr << "Error: Failed to initialize font." << std::endl;
                                            }
                                        }
                                    }

                                    if (font_loaded) {
                                        float scale_x = (crop_w > 0) ? (float)final_width / crop_w : 1.0f;
                                        float scale_y = (crop_h > 0) ? (float)final_height / crop_h : 1.0f;

                                        // Draw Time Scale Marker
                                        {
                                            ImVec2 scale_start_relative(scale_marker.start_pos_px.x - crop_x, scale_marker.start_pos_px.y - crop_y);
                                            ImVec2 scale_start_on_final(scale_start_relative.x * scale_x, scale_start_relative.y * scale_y);
                                            float scale_length_on_final = scale_marker.length_px * scale_x;

                                            unsigned char r = (unsigned char)(scale_marker.color.x * 255);
                                            unsigned char g = (unsigned char)(scale_marker.color.y * 255);
                                            unsigned char b = (unsigned char)(scale_marker.color.z * 255);
                                            unsigned char a = (unsigned char)(scale_marker.color.w * 255);
                                            int thickness = (int)scale_marker.thickness;

                                            int x0 = (int)scale_start_on_final.x;
                                            int y0 = (int)scale_start_on_final.y;
                                            int x1 = (int)(x0 + scale_length_on_final);

                                            drawLine(final_data, final_width, final_height, x0, y0, x1, y0, r, g, b, a, thickness);
                                            drawLine(final_data, final_width, final_height, x0, y0 - 5, x0, y0 + 5, r, g, b, a, thickness);
                                            drawLine(final_data, final_width, final_height, x1, y0 - 5, x1, y0 + 5, r, g, b, a, thickness);

                                            float scaled_font_size = scale_marker.font_size * scale_x;
                                            ImVec2 text_size = ImGui::CalcTextSize(scale_marker.text); // Approximation
                                            int text_x = x0 + (int)(scale_length_on_final / 2.0f) - (int)(text_size.x * (scaled_font_size / ImGui::GetFontSize()) / 2.0f);
                                            int text_y = y0 - (int)scaled_font_size - 2;

                                            unsigned char tr = (unsigned char)(scale_marker.font_color.x * 255);
                                            unsigned char tg = (unsigned char)(scale_marker.font_color.y * 255);
                                            unsigned char tb = (unsigned char)(scale_marker.font_color.z * 255);
                                            unsigned char ta = (unsigned char)(scale_marker.font_color.w * 255);

                                            drawText(final_data, final_width, final_height, text_x, text_y, scale_marker.text, &font_info, scaled_font_size, tr, tg, tb, ta);
                                        }

                                        // Draw Text Boxes
                                        for (const auto& tb : text_boxes) {
                                            ImVec2 tb_pos_relative(tb.position_px.x - crop_x, tb.position_px.y - crop_y);
                                            ImVec2 tb_pos_on_final(tb_pos_relative.x * scale_x, tb_pos_relative.y * scale_y);

                                            unsigned char r = (unsigned char)(tb.color.x * 255);
                                            unsigned char g = (unsigned char)(tb.color.y * 255);
                                            unsigned char b = (unsigned char)(tb.color.z * 255);
                                            unsigned char a = (unsigned char)(tb.color.w * 255);

                                            drawText(final_data, final_width, final_height, (int)tb_pos_on_final.x, (int)tb_pos_on_final.y, tb.text, &font_info, tb.font_size * scale_x, r, g, b, a);
                                        }
                                    }

                                    std::filesystem::path p(image_to_process->path);
                                    std::string new_filename = p.stem().string() + "_cropped.png";
                                    std::filesystem::path output_path = std::filesystem::path(output_folder) / new_filename;
                                    stbi_write_png(output_path.string().c_str(), final_width, final_height, 4, final_data, final_width * 4);
                                    success_count++;
                                }
                                stbi_image_free(source_data);
                            }
                        }
                        export_status_message = "Exported " + std::to_string(success_count) + " files to folder.";
                    } else {
                        export_status_message = "Export cancelled.";
                    }
                }
            }
            ImGui::Text("%s", export_status_message.c_str());
        }
        ImGui::End();

        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.75f, 0.75f, 0.75f, 1.0f));
        ImGui::Begin("Image Preview");
        {
            static float zoom_level = 1.0f;
            static ImVec2 image_offset(0.0f, 0.0f);
            static int lastSelectedImageIndex = -1;
            
            enum class DragState { None, DraggingImage, DraggingCropBody, ResizingCropTL, ResizingCropTR, ResizingCropBL, ResizingCropBR, ResizingCropT, ResizingCropB, ResizingCropL, ResizingCropR, DraggingTextBox, DraggingScaleMarker };
            static DragState drag_state = DragState::None;
            static int dragged_item_index = -1;
            static ImVec2 loupe_center_in_image(0,0);
            static AppState state_before_drag;

            auto calculate_fit_zoom = [&](float obj_width, float obj_height, const ImVec2& avail_size) { if (obj_width <= 0 || obj_height <= 0 || avail_size.x <= 0 || avail_size.y <= 0) return 1.0f; float aspect_ratio_obj = obj_width / obj_height; float aspect_ratio_win = avail_size.x / avail_size.y; if (aspect_ratio_obj > aspect_ratio_win) { return avail_size.x / obj_width; } else { return avail_size.y / obj_height; } };
            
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
                    if (preview_mode == PreviewMode::CroppedPreview) { zoom_level = calculate_fit_zoom(crop_rect.width, crop_rect.height, content_region_avail); } 
                    else { zoom_level = calculate_fit_zoom(currentImage->width, currentImage->height, content_region_avail); }
                    image_offset = ImVec2(0.0f, 0.0f); 
                }
                ImGui::SameLine();
                float zoom_percentage = zoom_level * 100.0f;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);
                if (ImGui::SliderFloat("##ZoomSlider", &zoom_percentage, 10.0f, 1000.0f, "Zoom: %.1f%%")) { zoom_level = zoom_percentage / 100.0f; }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.4f);
                if (ImGui::InputFloat("##ZoomInput", &zoom_percentage, 1.0f, 10.0f, "%.1f")) { zoom_level = zoom_percentage / 100.0f; }
                ImGui::Separator();
                ImGui::BeginChild("ImageContainer", ImVec2(0, 0), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                {
                    const ImVec2 display_size(currentImage->width * zoom_level, currentImage->height * zoom_level);
                    const ImVec2 image_screen_pos(ImVec2((ImGui::GetWindowSize().x - display_size.x) * 0.5f + image_offset.x + ImGui::GetCursorScreenPos().x, (ImGui::GetWindowSize().y - display_size.y) * 0.5f + image_offset.y + ImGui::GetCursorScreenPos().y));
                    ImDrawList* draw_list = ImGui::GetWindowDrawList();
                    
                    if (preview_mode == PreviewMode::CroppedPreview) {
                        if (is_preview_dirty && selectedImageIndex != -1 && final_w > 0 && final_h > 0) {
                            GeneratePreviewTexture(images[selectedImageIndex]->path.c_str(), crop_rect, final_w, final_h, &preview_texture_id, &preview_width, &preview_height);
                            is_preview_dirty = false;
                            zoom_level = calculate_fit_zoom((float)preview_width, (float)preview_height, ImGui::GetContentRegionAvail());
                            image_offset = ImVec2(0.0f, 0.0f);
                        }

                        if (preview_texture_id != 0) {
                            ImVec2 preview_display_size(preview_width * zoom_level, preview_height * zoom_level);
                            ImVec2 final_pos(ImVec2((ImGui::GetWindowSize().x - preview_display_size.x) * 0.5f + image_offset.x, (ImGui::GetWindowSize().y - preview_display_size.y) * 0.5f + image_offset.y));
                            ImGui::SetCursorPos(final_pos);
                            ImGui::Image((void*)(intptr_t)preview_texture_id, preview_display_size, ImVec2(0,0), ImVec2(1,1));

                            ImVec2 preview_image_screen_pos = ImGui::GetItemRectMin();

                            float scale_x = (crop_rect.width > 0) ? (float)preview_width / crop_rect.width : 1.0f;
                            float scale_y = (crop_rect.height > 0) ? (float)preview_height / crop_rect.height : 1.0f;

                            // Draw Time Scale Marker
                            ImVec2 scale_start_relative(scale_marker.start_pos_px.x - crop_rect.x, scale_marker.start_pos_px.y - crop_rect.y);
                            ImVec2 scale_start_on_preview(scale_start_relative.x * scale_x, scale_start_relative.y * scale_y);
                            float scale_length_on_preview = scale_marker.length_px * scale_x;
                            ImVec2 scale_start_screen(preview_image_screen_pos.x + scale_start_on_preview.x * zoom_level, preview_image_screen_pos.y + scale_start_on_preview.y * zoom_level);
                            ImVec2 scale_end_screen(ImVec2(scale_start_screen.x + scale_length_on_preview * zoom_level, scale_start_screen.y));
                            ImU32 scale_line_color = ImGui::ColorConvertFloat4ToU32(scale_marker.color);
                            float line_thickness = scale_marker.thickness * zoom_level;
                            draw_list->AddLine(scale_start_screen, scale_end_screen, scale_line_color, line_thickness);
                            draw_list->AddLine(ImVec2(scale_start_screen.x, scale_start_screen.y - 5 * zoom_level), ImVec2(scale_start_screen.x, scale_start_screen.y + 5 * zoom_level), scale_line_color, line_thickness);
                            draw_list->AddLine(ImVec2(scale_end_screen.x, scale_end_screen.y-5 * zoom_level), ImVec2(scale_end_screen.x, scale_end_screen.y+5 * zoom_level), scale_line_color, line_thickness);

                            float scaled_font_size_marker = scale_marker.font_size * scale_x * zoom_level;
                            ImVec2 text_size_scale = ImGui::CalcTextSize(scale_marker.text);
                            ImVec2 text_pos_scale(scale_start_screen.x + (scale_length_on_preview * zoom_level / 2.0f) - (text_size_scale.x * (scaled_font_size_marker / ImGui::GetFontSize()) / 2.0f), scale_start_screen.y - scaled_font_size_marker - (2 * zoom_level));
                            draw_list->AddText(NULL, scaled_font_size_marker, text_pos_scale, ImGui::ColorConvertFloat4ToU32(scale_marker.font_color), scale_marker.text);

                            // Draw Text Boxes
                            for (const auto& tb : text_boxes) {
                                ImVec2 tb_pos_relative(tb.position_px.x - crop_rect.x, tb.position_px.y - crop_rect.y);
                                ImVec2 tb_pos_on_preview(tb_pos_relative.x * scale_x, tb_pos_relative.y * scale_y);
                                ImVec2 text_pos_screen(preview_image_screen_pos.x + tb_pos_on_preview.x * zoom_level, preview_image_screen_pos.y + tb_pos_on_preview.y * zoom_level);
                                draw_list->AddText(NULL, tb.font_size * scale_x * zoom_level, text_pos_screen, ImGui::ColorConvertFloat4ToU32(tb.color), tb.text);
                            }

                            if (ImGui::IsWindowHovered()) {
                                float wheel = io.MouseWheel;
                                if (wheel != 0) {
                                    ImVec2 mouse_pos_in_window = ImVec2(io.MousePos.x - preview_image_screen_pos.x, io.MousePos.y - preview_image_screen_pos.y);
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
                            ImGui::Text("Click 'Calculate Output Res' and then 'View Cropped' to generate final preview.");
                        }
                    } else {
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
                        draw_list->AddLine(scale_start_screen, scale_end_screen, scale_line_color, scale_marker.thickness);
                        draw_list->AddLine(ImVec2(scale_start_screen.x, scale_start_screen.y-5), ImVec2(scale_start_screen.x, scale_start_screen.y+5), scale_line_color, scale_marker.thickness);
                        draw_list->AddLine(ImVec2(scale_end_screen.x, scale_end_screen.y-5), ImVec2(scale_end_screen.x, scale_end_screen.y+5), scale_line_color, scale_marker.thickness);
                        ImVec2 text_size_scale = ImGui::CalcTextSize(scale_marker.text);
                        draw_list->AddText(NULL, scale_marker.font_size * zoom_level, ImVec2(scale_start_screen.x + (scale_marker.length_px * zoom_level / 2) - text_size_scale.x * (scale_marker.font_size * zoom_level / ImGui::GetFontSize()) / 2.0f, scale_start_screen.y - (scale_marker.font_size * zoom_level) - 2), ImGui::ColorConvertFloat4ToU32(scale_marker.font_color), scale_marker.text);

                        for (int i=0; i < text_boxes.size(); ++i) {
                            const auto& tb = text_boxes[i];
                            ImVec2 text_pos_screen(image_screen_pos.x + tb.position_px.x * zoom_level, image_screen_pos.y + tb.position_px.y * zoom_level);
                            draw_list->AddText(NULL, tb.font_size * zoom_level, text_pos_screen, ImGui::ColorConvertFloat4ToU32(tb.color), tb.text);
                        }
                        
                        bool is_hovering_crop_corner = false;
                        bool is_dragging_crop_corner = (drag_state >= DragState::ResizingCropTL && drag_state <= DragState::ResizingCropBR);
                        
                        if (ImGui::IsWindowHovered()) {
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
                            is_hovering_crop_corner = is_editing_crop && (crop_corner_tl.Contains(io.MousePos) || crop_corner_tr.Contains(io.MousePos) || crop_corner_bl.Contains(io.MousePos) || crop_corner_br.Contains(io.MousePos));
                            
                            if (!ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                                ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
                                bool overlay_hovered = false;
                                if (is_editing_overlays) {
                                    for (int i = text_boxes.size() - 1; i >= 0; --i) {
                                        const auto& tb = text_boxes[i];
                                        ImVec2 text_size = ImGui::CalcTextSize(tb.text);
                                        ImVec2 text_pos_screen(image_screen_pos.x + tb.position_px.x * zoom_level, image_screen_pos.y + tb.position_px.y * zoom_level);
                                        ImRect tb_rect(text_pos_screen, ImVec2(text_pos_screen.x + text_size.x * (tb.font_size * zoom_level / ImGui::GetFontSize()), text_pos_screen.y + text_size.y * (tb.font_size * zoom_level / ImGui::GetFontSize())));
                                        if (tb_rect.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); overlay_hovered = true; break; }
                                    }
                                    if(!overlay_hovered){
                                        ImRect scale_marker_body(scale_start_screen, scale_end_screen); scale_marker_body.Expand(handle_size);
                                        if (scale_marker_body.Contains(io.MousePos)) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }
                                    }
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
                                if (is_editing_overlays || is_editing_crop) {
                                    state_before_drag = GetCurrentState();
                                }
                                if (is_editing_overlays) {
                                    for (int i = text_boxes.size() - 1; i >= 0; --i) {
                                        const auto& tb = text_boxes[i];
                                        ImVec2 text_size = ImGui::CalcTextSize(tb.text);
                                        ImVec2 text_pos_screen(image_screen_pos.x + tb.position_px.x * zoom_level, image_screen_pos.y + tb.position_px.y * zoom_level);
                                        ImRect tb_rect(text_pos_screen, ImVec2(text_pos_screen.x + text_size.x * (tb.font_size * zoom_level / ImGui::GetFontSize()), text_pos_screen.y + text_size.y * (tb.font_size * zoom_level / ImGui::GetFontSize())));
                                        if (tb_rect.Contains(io.MousePos)) {
                                            drag_state = DragState::DraggingTextBox; dragged_item_index = i; selected_textbox_index = i; hit_found = true; break;
                                        }
                                    }
                                    if(!hit_found) {
                                        ImRect scale_marker_body(scale_start_screen, scale_end_screen); scale_marker_body.Expand(handle_size);
                                        if(scale_marker_body.Contains(io.MousePos)) { drag_state = DragState::DraggingScaleMarker; hit_found = true; }
                                    }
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
                                    case DragState::DraggingTextBox: 
                                        if(dragged_item_index != -1) { text_boxes[dragged_item_index].position_px.x += delta_in_image_space.x; text_boxes[dragged_item_index].position_px.y += delta_in_image_space.y; } break;
                                    case DragState::DraggingScaleMarker: scale_marker.start_pos_px.x += delta_in_image_space.x; scale_marker.start_pos_px.y += delta_in_image_space.y; break;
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
                            if (crop_rect.x < 0) { crop_rect.x = 0; }
                            if (crop_rect.y < 0) { crop_rect.y = 0; }
                            if (crop_rect.x + crop_rect.width > currentImage->width) { crop_rect.x = currentImage->width - crop_rect.width; }
                            if (crop_rect.y + crop_rect.height > currentImage->height) { crop_rect.y = currentImage->height - crop_rect.height; }
                            
                            if ((is_hovering_crop_corner || is_dragging_crop_corner) && is_editing_crop) {
                                const float loupe_size = 128.0f;
                                const float loupe_magnification = 4.0f;
                                ImVec2 loupe_pos(io.MousePos.x + 20, io.MousePos.y + 20);
                                if (loupe_pos.x + loupe_size > io.DisplaySize.x) { loupe_pos.x = io.MousePos.x - loupe_size - 20; }
                                if (loupe_pos.y + loupe_size > io.DisplaySize.y) { loupe_pos.y = io.MousePos.y - loupe_size - 20; }
                                float src_half_size = (loupe_size / loupe_magnification) / 2.0f;
                                ImVec2 uv0((loupe_center_in_image.x - src_half_size) / currentImage->width, (loupe_center_in_image.y - src_half_size) / currentImage->height);
                                ImVec2 uv1(ImVec2((loupe_center_in_image.x + src_half_size) / currentImage->width, (loupe_center_in_image.y + src_half_size) / currentImage->height));
                                ImGui::SetNextWindowPos(loupe_pos);
                                ImGui::SetNextWindowSize(ImVec2(loupe_size, loupe_size));
                                ImGui::Begin("##Loupe", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_Tooltip);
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
            } else {
                ImGui::Text("Please select an image from the list to preview.");
            }
        }
        ImGui::End();
        ImGui::PopStyleColor();

        // Rendering and cleanup
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.75f, 0.75f, 0.75f, 1.0f);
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