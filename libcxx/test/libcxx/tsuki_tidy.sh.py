# ===----------------------------------------------------------------------===##
#
# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# ===----------------------------------------------------------------------===##

# REQUIRES: has-tsuki-tidy

# RUN: %{python} %{libcxx-dir}/../tsuki-tools-extra/tsuki-tidy/tool/run-tsuki-tidy.py   \
# RUN:      -tsuki-tidy-binary %{tsuki-tidy}                                            \
# RUN:      -warnings-as-errors "*"                                                     \
# RUN:      -source-filter=".*libcxx/src.*"                                             \
# RUN:      -quiet -p %{bin-dir}/..
