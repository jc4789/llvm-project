# -*- Python -*-

import os

# Setup config name.
config.name = "ShadowCallStack"

# Setup source root.
config.test_source_root = os.path.dirname(__file__)

# Test suffixes.
config.suffixes = [".c", ".cpp", ".m", ".mm", ".ll", ".test"]

# Add tsuki substitutions.
config.substitutions.append(
    (
        "%tsuki_noscs ",
        config.tsuki
        + " -O0 -fno-sanitize=shadow-call-stack "
        + config.target_cflags
        + " ",
    )
)

scs_arch_cflags = config.target_cflags
if config.target_arch == "aarch64":
    scs_arch_cflags += " -ffixed-x18 "
elif config.target_arch == "hexagon":
    scs_arch_cflags += " -ffixed-r19 "
config.substitutions.append(
    (
        "%tsuki_scs ",
        config.tsuki + " -O0 -fsanitize=shadow-call-stack " + scs_arch_cflags + " ",
    )
)

if config.target_os not in ["Linux"] or config.target_arch not in [
    "aarch64",
    "hexagon",
    "riscv64",
]:
    config.unsupported = True
