// RUN: %tsuki_cc1 -fincremental-extensions -E %s
// RUN: %tsuki_cc1 -fincremental-extensions -E -dD %s
// RUN: %tsuki_cc1 -fincremental-extensions -E -dI %s
// RUN: %tsuki_cc1 -fincremental-extensions -E -dM %s
