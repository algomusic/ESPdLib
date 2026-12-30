#pragma once
// This file opts the sketch into the ESPdLib prebuild hook.
#if __has_include("../espd_patches.h")
#include "../espd_patches.h"
#elif __has_include("espd_patches.h")
#include "espd_patches.h"
#else
#error "Install the ESPdLib patch hook or run scripts/auto_patches.py on this sketch. See README.md."
#endif
