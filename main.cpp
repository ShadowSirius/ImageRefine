#include <iostream>
#include <vector>
#include <string>
#include <memory>
#include <filesystem>
#include <algorithm>

// --- Core Libraries ---
#include <glad/glad.h> 
#include <GLFW/glfw3.h>

// --- ImGui Related ---
#include "imgui.h"
#include "imgui_internal.h" 
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

// --- Custom Modules ---
#include "src/AppState.h"
#include "src/DrawUtils.h"
#include "src/ImageUtils.h"
#include "src/UI.h"

// --- STB Implementation (Must be in one cpp) ---
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize2.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"

// --- Global App Settings & State ---
// These are defined as extern in UI.h
char current_font_path[512] = "";
float base_font_size = 14.0f;
float highDPIscaleFactor = 1.0f;
int selectedImageIndex = -1;
int highlightedImageIndex = -1;
char selectedImageInfo[128] = "None";
bool is_preview_dirty = true;
PreviewMode preview_mode = PreviewMode::FullView;
bool is_editing_crop = false;
bool is_editing_overlays = false;
int selected_textgroup_index = -1;
std::vector<std::string> g_paths_to_load;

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
    
    // Core data state
    static CropRectangle crop_rect;
    static TimeScaleMarker scale_marker;
    static std::vector<TextGroup> text_groups;
    static std::vector<Signal> signals;
    
    static float calibration_length_mm = 10.0f;
    static int output_long_side_px = 1500;
    static int output_dpi = 100;
    static AspectRatioMode aspect_mode = AspectRatioMode::Free;

    static std::string export_status_message = "";
    static int final_w = 0, final_h = 0;

    static std::vector<CropPreset> saved_presets;
    const std::string preset_filename = "presets.json";
    LoadPresetsFromFile(preset_filename, saved_presets);

    static std::vector<AppState> undo_stack;
    static std::vector<AppState> redo_stack;
    
    auto GetCurrentState = [&]() { return AppState{crop_rect, text_groups, signals, scale_marker}; };
    auto RestoreState = [&](const AppState& state) { crop_rect = state.rect; text_groups = state.text_groups; signals = state.signals; scale_marker = state.scale_marker; is_preview_dirty = true; };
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
        RenderEditorPanel(
            images,
            saved_presets,
            crop_rect,
            text_groups,
            signals,
            scale_marker,
            calibration_length_mm,
            output_long_side_px,
            output_dpi,
            aspect_mode,
            final_w, final_h,
            export_status_message,
            LoadAppFont,
            PushUndoState
        );
        ImGui::End();

        ImGui::Begin("Image Preview");
        RenderPreviewPanel(
            images,
            crop_rect,
            text_groups,
            signals,
            scale_marker,
            final_w, final_h,
            PushUndoState
        );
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

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
