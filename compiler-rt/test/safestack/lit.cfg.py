# -*- Python -*-

import os

# Setup config name.
config.name = "SafeStack-" + config.name_suffix

# Setup source root.
config.test_source_root = os.path.dirname(__file__)

# Test suffixes.
config.suffixes = [".c", ".cpp", ".m", ".mm", ".ll", ".test"]

# Add tsuki substitutions.
config.substitutions.append(
    (
        "%tsuki_nosafestack ",
        config.tsuki + config.target_cflags + " -O0 -fno-sanitize=safe-stack ",
    )
)
config.substitutions.append(
    (
        "%tsuki_safestack ",
        config.tsuki + config.target_cflags + " -O0 -fsanitize=safe-stack ",
    )
)

if config.lto_supported:
    config.substitutions.append(
        (
            r"%tsuki_lto_safestack ",
            " ".join([config.tsuki] + config.lto_flags + ["-fsanitize=safe-stack "]),
        )
    )

if config.target_os not in ["Linux", "FreeBSD", "NetBSD", "SunOS"]:
    config.unsupported = True
