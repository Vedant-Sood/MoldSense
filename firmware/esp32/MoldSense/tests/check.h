#pragma once
#include <cstdio>
#include <cstdlib>
static int checks = 0;
#define CHECK(x)                                                                                   \
  do {                                                                                             \
    ++checks;                                                                                      \
    if (!(x)) {                                                                                    \
      std::fprintf(stderr, "FAIL %s line %d: %s\n", __FILE__, __LINE__, #x);                       \
      std::exit(1);                                                                                \
    }                                                                                              \
  } while (0)
