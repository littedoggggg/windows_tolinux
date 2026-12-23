#pragma once

#include "Device.h"

#include <dxcapi.h>

#include <filesystem>
#include <unordered_map>
#include <vector>

// Helper function for dealing with wide string in DXC API
std::wstring ConvertStringToWString(std::string_view str);
std::string  ConvertWStringToString(std::wstring_view str);

class ShaderCompiler {
  public:
    using ShaderDefines = std::unordered_map<std::string, std::string>;
    ShaderCompiler(Device* device);

    // Return binary blob for compiled shader and list of library functions
    // (if shader is compiled with a "lib_*" target)
    std::pair<ComPtr<IDxcBlob>, std::vector<std::string>>
        CompileShader(const std::string& shaderFile, const wchar_t* target, const wchar_t* entryPoint, const ShaderDefines& defines);

    std::pair<ComPtr<IDxcBlob>, std::vector<std::string>>
        CompileShaderRetry(const std::string& shaderFile, const wchar_t* target, const wchar_t* entryPoint, const ShaderDefines& defines);

    // Checks shader source files for updates/changes
    bool CheckShaderSourceFiles();

  private:
    friend class FileTrackingIncludeHandler;

    std::filesystem::path GetShaderSourceFilePath(const std::string& shaderFile);
    std::filesystem::path GetShaderSourceFilePath(const std::wstring& shaderFile);

    Device* const device_;

    ComPtr<IDxcUtils>          utils_;
    ComPtr<IDxcCompiler3>      compiler_;
    ComPtr<IDxcIncludeHandler> includeHandler_;

    std::unordered_map<std::filesystem::path, std::filesystem::file_time_type> trackedFiles_;
};