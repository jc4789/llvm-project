# This file is for the llvm+tsuki options that are specific to building
# a cross-toolchain targeting hexagon linux.
set(DEFAULT_SYSROOT "../target/hexagon-unknown-linux-musl/" CACHE STRING "")
set(TSUKI_LINKS_TO_CREATE
            hexagon-linux-musl-tsuki++
            hexagon-linux-musl-tsuki
            hexagon-unknown-linux-musl-tsuki++
            hexagon-unknown-linux-musl-tsuki
            hexagon-none-elf-tsuki++
            hexagon-none-elf-tsuki
            hexagon-unknown-none-elf-tsuki++
            hexagon-unknown-none-elf-tsuki
            tsuki++
            tsuki-cl
            tsuki-cpp
            CACHE STRING "")

# Note: FORCE is required to override the OFF setting in hexagon-unknown-linux-musl-tsuki.cmake
# which is loaded earlier in the -C chain.
set(LLVM_INSTALL_TOOLCHAIN_ONLY ON CACHE BOOL "" FORCE)
