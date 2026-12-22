// The places in the HAL that call the Direct3D 7 back end (g_halDriverType 1) also serve the second one, RE_MODERN_RENDERER.
// Without the option these macros leave the original code.
#pragma once
#ifdef RE_MODERN_RENDERER
#include "bgfx_glue/modern.h"
#define MODERN(statement) do { if (g_halDriverType == HAL_DRIVER_MODERN) { statement; } } while (0)
// Texture records and palettes belong to d3d_texture.c with either driver.
#define HAL_HAS_TEXTURES (g_halDriverType == 1 || g_halDriverType == HAL_DRIVER_MODERN)
#else
#define MODERN(statement) ((void)0)
#define HAL_HAS_TEXTURES (g_halDriverType == 1)
#endif
