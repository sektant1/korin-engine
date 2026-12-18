cmake_minimum_required(VERSION 3.25)
project(vimkorin_glfw_opengl3 LANGUAGES CXX)

if(VIMKORIN_SOURCE_DIR)
    set(VIMKORIN_BACKEND_VULKAN OFF)
    set(VIMKORIN_BACKEND_SDL3 OFF)
    set(VIMKORIN_BACKEND_GLFW ON)
    set(VIMKORIN_BACKEND_OPENGL3 ON)
    add_subdirectory("${VIMKORIN_SOURCE_DIR}" vimkorin)
else()
    find_package(vimkorin CONFIG REQUIRED COMPONENTS editor glfw opengl3)
endif()

# No GL library is linked: every GL call goes through glfwGetProcAddress.
add_executable(glfw_opengl3 main.cpp)
target_link_libraries(glfw_opengl3 PRIVATE vimkorin::editor vimkorin::glfw vimkorin::opengl3)
enable_testing()
add_test(NAME frames COMMAND glfw_opengl3 --frames 3)
