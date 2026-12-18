#ifdef USE_PRAGMA
#pragma tsuki diagnostic push
#if USE_PRAGMA == 1
#pragma tsuki diagnostic warning "-Wshorten-64-to-32"
#else
#pragma tsuki diagnostic error "-Wshorten-64-to-32"
#endif
#endif
template <class T> int convert(T V) { return V; }
#ifdef USE_PRAGMA
#pragma tsuki diagnostic pop
#endif
