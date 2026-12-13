// HLSL -> SPIR-V 1.1 compiler for Android using NDK's libshaderc (glslang HLSL frontend)
#include "gpu/spirv.h"

#include <shaderc/shaderc.hpp>

#include <cstring>
#include <string>

#include "core/log.h"

namespace gpu {

namespace {

shaderc_shader_kind KindForProfile(const std::string& profile) {
    if (profile.rfind("vs", 0) == 0) return shaderc_vertex_shader;
    if (profile.rfind("ps", 0) == 0) return shaderc_fragment_shader;
    if (profile.rfind("gs", 0) == 0) return shaderc_geometry_shader;
    if (profile.rfind("cs", 0) == 0) return shaderc_compute_shader;
    return shaderc_fragment_shader;
}

}  // namespace

Microsoft::WRL::ComPtr<ID3DBlob> CompileSpirv(const std::string& src, const std::string& entry,
                                              const std::string& profile, std::string& errors) {
    thread_local shaderc::Compiler compiler;
    shaderc::CompileOptions opts;
    opts.SetSourceLanguage(shaderc_source_language_hlsl);
    opts.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_1);
    // Avoid running spirv-opt on mobile CPU during live gameplay: mobile Vulkan drivers (Mali/Adreno)
    // run their own optimizing compiler inside vkCreateGraphicsPipelines (cached via VkPipelineCache).
    opts.SetOptimizationLevel(shaderc_optimization_level_zero);
    opts.SetAutoMapLocations(true);
    // Do NOT enable SPV_GOOGLE_hlsl_functionality1: mobile Vulkan 1.1 drivers (Mali-G52/Adreno) reject or crash on it.
    // Match the descriptor layout: b0/b1 -> 0/1, t0..t3 -> 4..7, s0..s3 -> 8..11
    opts.SetBindingBase(shaderc_uniform_kind_buffer, 0);
    opts.SetBindingBase(shaderc_uniform_kind_texture, kSpirvTextureBinding);
    opts.SetBindingBase(shaderc_uniform_kind_sampler, kSpirvSamplerBinding);

    auto result = compiler.CompileGlslToSpv(src.data(), src.size(), KindForProfile(profile), "xbox_shader.hlsl",
                                            entry.c_str(), opts);
    if (result.GetCompilationStatus() != shaderc_compilation_status_success) {
        errors = result.GetErrorMessage();
        LOGE("spirv(%s/%s): %s", profile.c_str(), entry.c_str(), errors.c_str());
        return nullptr;
    }

    const size_t words = size_t(result.cend() - result.cbegin());
    const size_t bytes = words * sizeof(uint32_t);
    auto* blob = new ID3DBlob(bytes);
    if (bytes) std::memcpy(blob->GetBufferPointer(), result.cbegin(), bytes);
    return Microsoft::WRL::ComPtr<ID3DBlob>(blob);
}

}  // namespace gpu
