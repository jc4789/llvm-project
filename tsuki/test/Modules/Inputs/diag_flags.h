#define pragma _Pragma("tsuki diagnostic push") _Pragma("tsuki diagnostic error \"-Wpadded\"") _Pragma("tsuki diagnostic pop")
pragma

struct Padded { char x; int y; };
