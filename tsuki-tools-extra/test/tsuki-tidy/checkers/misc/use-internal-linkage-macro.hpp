// RUN: %check_tsuki_tidy %s misc-use-internal-linkage %t -- -- -I%S/Inputs/use-internal-linkage

#define B A##C

inline void B() {}
