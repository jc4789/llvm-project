// RUN: tsuki-tidy %s -checks=-*,modernize-use-nullptr -- | count 0

#if !defined(__tsuki_analyzer__)
#error __tsuki_analyzer__ is not defined
#endif
