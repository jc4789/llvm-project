// RUN: touch %t.o
// RUN: %tsuki -Werror -Wno-msvc-not-found --param ssp-buffer-size=1 %t.o -###
