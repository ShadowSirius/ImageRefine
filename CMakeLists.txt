# CMake 最低版本要求
cmake_minimum_required(VERSION 3.15)

# 專案名稱
project(ImageEditor_tinyfd)

# 設定 C++ 標準為 C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- Find Packages ---
# find_package(glfw3 3.3 REQUIRED) # Using local libs instead
find_package(OpenGL REQUIRED)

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
    
    # tinyfiledialogs 和 stb_image 的路徑
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/tinyfiledialogs"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/stb"

    "${CMAKE_CURRENT_SOURCE_DIR}/libs/glad/include"

    "${CMAKE_CURRENT_SOURCE_DIR}/libs/nlohmann_json"
)

# ------------------------------------------------------------------
# 4. 連結所有函式庫
# ------------------------------------------------------------------
# 告訴連結器需要用到哪些函式庫
target_link_libraries(ImageEditorApp PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/glfw-mingw/libglfw3.a"
    OpenGL::GL
    gdi32 # Needed for GLFW on Windows/MinGW
)

# 在 Windows 上，可以隱藏執行時的黑色主控台視窗
if(WIN32)
    set_target_properties(ImageEditorApp PROPERTIES WIN32_EXECUTABLE ON)
endif()
