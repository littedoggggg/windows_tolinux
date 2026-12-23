cmake_minimum_required(VERSION 3.20)
project(BezierVulkan LANGUAGES CXX)
find_package(Vulkan REQUIRED)
find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)
set(SPIRV_FILES)
foreach(stage classify prepare emit)
    set(out "${CMAKE_CURRENT_BINARY_DIR}/${stage}.spv")
    add_custom_command(OUTPUT "${out}"
        COMMAND "${GLSLANG_VALIDATOR}" -V --target-env vulkan1.1
                "${CMAKE_CURRENT_SOURCE_DIR}/${stage}.comp" -o "${out}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${stage}.comp" VERBATIM)
    list(APPEND SPIRV_FILES "${out}")
endforeach()
add_custom_target(bezier_shaders ALL DEPENDS ${SPIRV_FILES})
add_executable(bezier_vk main.cpp)
target_compile_features(bezier_vk PRIVATE cxx_std_17)
target_link_libraries(bezier_vk PRIVATE Vulkan::Vulkan)
add_dependencies(bezier_vk bezier_shaders)
target_compile_definitions(bezier_vk PRIVATE SHADER_DIR="${CMAKE_CURRENT_BINARY_DIR}")

# Optional interactive Vulkan viewer.
option(BEZIER_VIEWER "Build GLFW interactive viewer" ON)
if(BEZIER_VIEWER)
    find_package(glfw3 REQUIRED)
    if(glfw3_FOUND)
        set(VIEW_SPV)
        foreach(stage view_classify.comp view_queue_prepare.comp view_prepare.comp view_emit.comp view_mesh_prepare.comp view_mesh.mesh view.vert view.frag tess.vert tess.tesc tess.tese)
            if(stage STREQUAL "view_mesh.mesh")
                set(view_target_env vulkan1.2)
            else()
                set(view_target_env vulkan1.1)
            endif()
            string(REPLACE "." "_" stem "${stage}")
            set(out "${CMAKE_CURRENT_BINARY_DIR}/${stem}.spv")
            add_custom_command(OUTPUT "${out}"
                COMMAND "${GLSLANG_VALIDATOR}" -V --target-env ${view_target_env}
                        "${CMAKE_CURRENT_SOURCE_DIR}/${stage}" -o "${out}"
                DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${stage}"
                        "${CMAKE_CURRENT_SOURCE_DIR}/view_quad.glsl" VERBATIM)
            list(APPEND VIEW_SPV "${out}")
        endforeach()
        add_custom_target(view_shaders ALL DEPENDS ${VIEW_SPV})
        add_executable(bezier_view viewer.cpp)
        target_compile_features(bezier_view PRIVATE cxx_std_17)
        target_link_libraries(bezier_view PRIVATE Vulkan::Vulkan glfw)
        target_compile_definitions(bezier_view PRIVATE SHADER_DIR="${CMAKE_CURRENT_BINARY_DIR}")
        add_dependencies(bezier_view view_shaders bezier_shaders)
    else()
        message(STATUS "GLFW not found; interactive viewer disabled")
    endif()
endif()


# Dear ImGui 1.89.9 supplies the GLFW and Vulkan UI backends.
option(BEZIER_IMGUI "Build parameter panel" ON)
if(BEZIER_VIEWER AND BEZIER_IMGUI)
    set(BEZIER_IMGUI_DIR "" CACHE PATH "Dear ImGui v1.89.9 source directory")
    if(NOT BEZIER_IMGUI_DIR)
        include(FetchContent)
        FetchContent_Declare(dear_imgui
            GIT_REPOSITORY https://github.com/ocornut/imgui.git
            GIT_TAG v1.89.9
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(dear_imgui)
        set(BEZIER_IMGUI_DIR "${dear_imgui_SOURCE_DIR}")
    endif()
    add_library(bezier_imgui STATIC
        "${BEZIER_IMGUI_DIR}/imgui.cpp"
        "${BEZIER_IMGUI_DIR}/imgui_draw.cpp"
        "${BEZIER_IMGUI_DIR}/imgui_tables.cpp"
        "${BEZIER_IMGUI_DIR}/imgui_widgets.cpp"
        "${BEZIER_IMGUI_DIR}/backends/imgui_impl_glfw.cpp"
        "${BEZIER_IMGUI_DIR}/backends/imgui_impl_vulkan.cpp")
    target_include_directories(bezier_imgui PUBLIC "${BEZIER_IMGUI_DIR}" "${BEZIER_IMGUI_DIR}/backends")
    target_link_libraries(bezier_imgui PUBLIC Vulkan::Vulkan glfw)
    target_link_libraries(bezier_view PRIVATE bezier_imgui)
    target_compile_definitions(bezier_view PRIVATE BEZIER_IMGUI=1)
endif()
