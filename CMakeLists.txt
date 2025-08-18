# CMake 最低版本要求
cmake_minimum_required(VERSION 3.15)

# 專案名稱
project(ImageEditor_tinyfd)

# 設定 C++ 標準為 C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- 強制編譯器使用 UTF-8 (來自您的範本) ---
# 這對於處理包含非 ASCII 字元的檔案路徑很有幫助
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_COMPILER_IS_CLANGXX)
    add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

# ------------------------------------------------------------------
# 1. 將所有第三方函式庫的原始碼檔案整理成一個變數
# ------------------------------------------------------------------
set(EDITOR_SOURCES
    image_drawing.cpp
    libs/imgui/imgui.cpp
    libs/imgui/imgui_widgets.cpp
    libs/imgui/imgui_draw.cpp
    libs/imgui/imgui_tables.cpp
    libs/imgui/backends/imgui_impl_glfw.cpp
    libs/imgui/backends/imgui_impl_opengl3.cpp
    libs/tinyfiledialogs/tinyfiledialogs.c
    libs/glad/src/glad.c
)

# ------------------------------------------------------------------
# 2. 建立執行檔
# ------------------------------------------------------------------
# 將 main.cpp 和所有來源檔編譯成一個名為 ImageEditorApp 的執行檔
add_executable(ImageEditorApp main.cpp ${EDITOR_SOURCES})

# ------------------------------------------------------------------
# 3. 指定頭文件路徑
# ------------------------------------------------------------------
# 告訴編譯器去哪裡找 #include 的檔案
target_include_directories(ImageEditorApp PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    # ImGui 相關路徑
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/imgui"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/imgui/backends"
    
    # GLFW 的頭文件路徑
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/glfw-vs"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/GLFW"
    
    # tinyfiledialogs 和 stb_image 的路徑
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/tinyfiledialogs"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/stb"

    "${CMAKE_CURRENT_SOURCE_DIR}/libs/glad/include"

    "${CMAKE_CURRENT_SOURCE_DIR}/libs/nlohmann_json"
)

# ------------------------------------------------------------------
# 4. 指定連結器搜尋函式庫的路徑
# ------------------------------------------------------------------
# **重要**: 請確認您的 libglfw3.a 或 glfw3.lib 位於此資料夾內
# 這個路徑是針對使用 MinGW-w64 編譯器的範例
target_link_directories(ImageEditorApp PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/glfw-mingw/"
)
# 如果您使用 Visual Studio, 請將上面那行改為:
# target_link_directories(ImageEditorApp PRIVATE
#     "${CMAKE_CURRENT_SOURCE_DIR}/libs/glfw-precompiled/lib-vc2022"
# )

# ------------------------------------------------------------------
# 5. 連結所有函式庫 (參考您的範本)
# ------------------------------------------------------------------
# 告訴連結器需要用到哪些函式庫
target_link_libraries(ImageEditorApp PRIVATE
    glfw3       # GLFW 主要函式庫
    opengl32    # OpenGL
    gdi32       # Windows GDI, ImGui 可能會用到
    imm32       # Windows Input Method Manager, 同上
)

# 在 Windows 上，可以隱藏執行時的黑色主控台視窗
if(WIN32)
    set_target_properties(ImageEditorApp PROPERTIES WIN32_EXECUTABLE ON)
endif()
