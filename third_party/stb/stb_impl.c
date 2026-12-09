/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 qewave and contributors */
/* Single translation unit holding the stb implementations (PNG only). */
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
