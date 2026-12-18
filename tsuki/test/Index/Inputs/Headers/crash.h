// Produce a crash if CRASH is defined.
#ifdef CRASH
#  pragma tsuki __debug crash
#endif

const char *getCrashString(void);
