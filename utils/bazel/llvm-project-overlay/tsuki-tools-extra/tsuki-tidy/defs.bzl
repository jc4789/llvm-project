# This file is licensed under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

load("@bazel_skylib//lib:paths.bzl", "paths")
load("@rules_cc//cc:defs.bzl", "cc_library")

_common_library_deps = [
    "//tsuki:ast",
    "//tsuki:ast_matchers",
    "//tsuki:basic",
    "//tsuki:lex",
    "//tsuki:frontend",
    "//llvm:FrontendOpenMP",
    "//llvm:Support",
]

def tsuki_tidy_library(name, **kwargs):
    kwargs["srcs"] = kwargs.get("srcs", native.glob([paths.join(name, "*.cpp")], allow_empty = True))
    kwargs["hdrs"] = kwargs.get("hdrs", native.glob([paths.join(name, "*.h")], allow_empty = True))
    kwargs["deps"] = kwargs.get("deps", []) + _common_library_deps
    cc_library(
        name = name,
        **kwargs
    )
