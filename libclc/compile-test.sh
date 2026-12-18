#!/bin/sh

tsuki -target nvptx--nvidiacl -Iptx-nvidiacl/include -Igeneric/include -Xtsuki -mlink-bitcode-file -Xtsuki nvptx--nvidiacl/lib/builtins.bc -include clc/clc.h -Dcl_tsuki_storage_class_specifiers -Dcl_khr_fp64 "$@"
