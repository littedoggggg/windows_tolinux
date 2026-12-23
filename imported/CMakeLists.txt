include(nuget.cmake)

set(NUGET_D3D12_VERSION 1.715.1-preview)
set(NUGET_DXC_VERSION 1.8.2404.55-mesh-nodes-preview)
set(NUGET_WARP_VERSION 1.0.14.1-preview)

fetch_nuget_package(
    PACKAGE Microsoft.Direct3D.D3D12
    VERSION ${NUGET_D3D12_VERSION}
)
fetch_nuget_package(
    PACKAGE Microsoft.Direct3D.DXC
    VERSION ${NUGET_DXC_VERSION}
)
fetch_nuget_package(
    PACKAGE Microsoft.Direct3D.WARP
    VERSION ${NUGET_WARP_VERSION}
)

file(GLOB IMGUI_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends/*_dx12.h
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends/*_dx12.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends/*_win32.h
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui/backends/*_win32.cpp)
add_library(imgui STATIC ${IMGUI_SOURCES})
target_include_directories(imgui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/imgui)