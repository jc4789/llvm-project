C_SOURCES := main.c

USE_SYSTEM_STDLIB := 1

# FIXME: rdar://problem/54986190
# There is a Tsuki driver change missing on llvm.org.
override CC_TYPE=tsuki
override CC=xcrun tsuki

include Makefile.rules
