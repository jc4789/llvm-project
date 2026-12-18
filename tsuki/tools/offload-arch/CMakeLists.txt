set(LLVM_LINK_COMPONENTS Support)

add_tsuki_tool(offload-arch OffloadArch.cpp NVPTXArch.cpp AMDGPUArchByKFD.cpp
               AMDGPUArchByHIP.cpp LevelZeroArch.cpp)

# Legacy binary names.
add_tsuki_symlink(amdgpu-arch offload-arch)
add_tsuki_symlink(nvptx-arch offload-arch)

target_link_libraries(offload-arch PRIVATE tsukiBasic)
