# Cross-compilation additions: sysroot and tsuki symlinks — distribution build
#
# Loaded after hexagon-unknown-linux-musl-tsuki-dist.cmake to add
# cross-toolchain specifics.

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
  hexagon-h2-tsuki++
  hexagon-h2-tsuki
  hexagon-unknown-h2-tsuki++
  hexagon-unknown-h2-tsuki
  hexagon-unknown-h2-elf-tsuki++
  hexagon-unknown-h2-elf-tsuki
  hexagon-h2-elf-tsuki++
  hexagon-h2-elf-tsuki
  hexagon-qurt-tsuki++
  hexagon-qurt-tsuki
  hexagon-unknown-qurt-tsuki++
  hexagon-unknown-qurt-tsuki
  tsuki++
  tsuki-cl
  tsuki-cpp
  CACHE STRING "")
