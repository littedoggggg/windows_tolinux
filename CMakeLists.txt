cmake_minimum_required(VERSION 3.15)
project(WorkGraphsBezierSubdiv VERSION 0.1)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory(linux)
    return()
endif()
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options("/MP")
set(CMAKE_EXECUTABLE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_compile_definitions(UNICODE _UNICODE)

add_subdirectory(imported)

add_executable(WorkGraphsBezierSubdiv 
    src/main.cpp
    src/D3D12App.cpp
    src/Device.cpp 
    src/ShaderCompiler.cpp
    src/Swapchain.cpp 
    src/Window.cpp 
    src/WorkGraph.cpp
    src/DescriptorHeap.cpp
    src/Camera.cpp
    src/Timer.cpp
    src/hlm.cpp
    
    include/D3D12App.h
    include/Device.h
    include/ShaderCompiler.h
    include/Swapchain.h 
    include/Window.h 
    include/WorkGraph.h 
    include/DescriptorHeap.h
    include/Camera.h 
    include/Timer.h
    include/hlm.h
        
    shader/XPUshared.h
    shader/PixelShader.hlsl    
    shader/Tessellation.hlsl
    shader/ExecuteIndirect.hlsl
    shader/WorkGraph.hlsl
    shader/recursive.hlsl
    shader/common.hlsl
)
set_source_files_properties(shader/PixelShader.hlsl PROPERTIES LANGUAGE NONE)
set_source_files_properties(shader/Tessellation.hlsl PROPERTIES LANGUAGE NONE)
set_source_files_properties(shader/ExecuteIndirect.hlsl PROPERTIES LANGUAGE NONE)
set_source_files_properties(shader/WorkGraph.hlsl PROPERTIES LANGUAGE NONE)
set_source_files_properties(shader/recursive.hlsl PROPERTIES LANGUAGE NONE)
set_source_files_properties(shader/common.hlsl PROPERTIES LANGUAGE NONE)

target_include_directories(WorkGraphsBezierSubdiv PRIVATE include shader)

target_link_libraries(WorkGraphsBezierSubdiv PRIVATE
    Microsoft.Direct3D.D3D12
    Microsoft.Direct3D.DXC
    Microsoft.Direct3D.WARP
    d3d12
    dxcompiler
    dxgi
    dxguid
    imgui
)
    
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT WorkGraphsBezierSubdiv)


set(DEBUG_INPUT_MESH
    "${CMAKE_SOURCE_DIR}/scene.obj"
    CACHE FILEPATH "Default input file passed when running from visual studio"
)

set_target_properties(WorkGraphsBezierSubdiv PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    VS_DEBUGGER_COMMAND_ARGUMENTS "\"${DEBUG_INPUT_MESH}\""
    VS_DPI_AWARE "PerMonitor"
)
