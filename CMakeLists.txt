# CMake 最低版本要求
cmake_minimum_required(VERSION 3.15)

# 專案名稱
project(ImageEditor_tinyfd)

# 設定 C++ 標準為 C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_COMPILER_IS_CLANGXX)
    add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

# Define GLFW_INCLUDE_NONE to prevent GLFW from including GL/gl.h
add_definitions(-DGLFW_INCLUDE_NONE)

# ------------------------------------------------------------------
# 1. Sources
# ------------------------------------------------------------------
set(EDITOR_SOURCES
    src/AppState.cpp
    src/DrawUtils.cpp
    src/ImageUtils.cpp
    src/UI.cpp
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
# 2. Executable
# ------------------------------------------------------------------
add_executable(ImageEditorApp main.cpp ${EDITOR_SOURCES})

# ------------------------------------------------------------------
# 3. Include Directories
# ------------------------------------------------------------------
target_include_directories(ImageEditorApp PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/imgui"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/imgui/backends"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/glfw-vs"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/GLFW"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/tinyfiledialogs"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/stb"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/glad/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/nlohmann_json"
)

# ------------------------------------------------------------------
# 4. Link Directories
# ------------------------------------------------------------------
target_link_directories(ImageEditorApp PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/libs/glfw-mingw/"
)

# ------------------------------------------------------------------
# 5. Link Libraries
# ------------------------------------------------------------------
# Default to Windows libs as per original project
if(WIN32)
    target_link_libraries(ImageEditorApp PRIVATE
        glfw3
        opengl32
        gdi32
        imm32
    )
else()
    # Fallback for Linux if attempting to build there (requires system libs)
    target_link_libraries(ImageEditorApp PRIVATE
        glfw
        GL
        dl
        pthread
    )
endif()

if(WIN32)
    set_target_properties(ImageEditorApp PROPERTIES WIN32_EXECUTABLE ON)
endif()
