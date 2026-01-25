#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include "mgfx_dialogs.h"
#include "mgfx_resources.h"
#include "include/core/SkData.h"

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4996)  // Suppress CRT secure warnings
#endif
#include <cgltf.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <imgui.h>
#include <cmath>
#include <cstring>
#include <vector>
#include <string>
#include <filesystem>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/packing.hpp>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4244)  // Suppress conversion warnings
#endif
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

// Embedded Box.glb model data (from cgltf/fuzz/data/Box.glb)
static const unsigned char kBoxGlbData[] = {
  0x67, 0x6c, 0x54, 0x46, 0x02, 0x00, 0x00, 0x00, 0x80, 0x06, 0x00, 0x00,
  0xdc, 0x03, 0x00, 0x00, 0x4a, 0x53, 0x4f, 0x4e, 0x7b, 0x22, 0x61, 0x73,
  0x73, 0x65, 0x74, 0x22, 0x3a, 0x7b, 0x22, 0x67, 0x65, 0x6e, 0x65, 0x72,
  0x61, 0x74, 0x6f, 0x72, 0x22, 0x3a, 0x22, 0x43, 0x4f, 0x4c, 0x4c, 0x41,
  0x44, 0x41, 0x32, 0x47, 0x4c, 0x54, 0x46, 0x22, 0x2c, 0x22, 0x76, 0x65,
  0x72, 0x73, 0x69, 0x6f, 0x6e, 0x22, 0x3a, 0x22, 0x32, 0x2e, 0x30, 0x22,
  0x7d, 0x2c, 0x22, 0x73, 0x63, 0x65, 0x6e, 0x65, 0x22, 0x3a, 0x30, 0x2c,
  0x22, 0x73, 0x63, 0x65, 0x6e, 0x65, 0x73, 0x22, 0x3a, 0x5b, 0x7b, 0x22,
  0x6e, 0x6f, 0x64, 0x65, 0x73, 0x22, 0x3a, 0x5b, 0x30, 0x5d, 0x7d, 0x5d,
  0x2c, 0x22, 0x6e, 0x6f, 0x64, 0x65, 0x73, 0x22, 0x3a, 0x5b, 0x7b, 0x22,
  0x63, 0x68, 0x69, 0x6c, 0x64, 0x72, 0x65, 0x6e, 0x22, 0x3a, 0x5b, 0x31,
  0x5d, 0x2c, 0x22, 0x6d, 0x61, 0x74, 0x72, 0x69, 0x78, 0x22, 0x3a, 0x5b,
  0x31, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30, 0x2c,
  0x30, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30, 0x2c,
  0x2d, 0x31, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30,
  0x2c, 0x31, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30,
  0x2c, 0x30, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30, 0x2c, 0x30, 0x2e, 0x30,
  0x2c, 0x31, 0x2e, 0x30, 0x5d, 0x7d, 0x2c, 0x7b, 0x22, 0x6d, 0x65, 0x73,
  0x68, 0x22, 0x3a, 0x30, 0x7d, 0x5d, 0x2c, 0x22, 0x6d, 0x65, 0x73, 0x68,
  0x65, 0x73, 0x22, 0x3a, 0x5b, 0x7b, 0x22, 0x70, 0x72, 0x69, 0x6d, 0x69,
  0x74, 0x69, 0x76, 0x65, 0x73, 0x22, 0x3a, 0x5b, 0x7b, 0x22, 0x61, 0x74,
  0x74, 0x72, 0x69, 0x62, 0x75, 0x74, 0x65, 0x73, 0x22, 0x3a, 0x7b, 0x22,
  0x4e, 0x4f, 0x52, 0x4d, 0x41, 0x4c, 0x22, 0x3a, 0x31, 0x2c, 0x22, 0x50,
  0x4f, 0x53, 0x49, 0x54, 0x49, 0x4f, 0x4e, 0x22, 0x3a, 0x32, 0x7d, 0x2c,
  0x22, 0x69, 0x6e, 0x64, 0x69, 0x63, 0x65, 0x73, 0x22, 0x3a, 0x30, 0x2c,
  0x22, 0x6d, 0x6f, 0x64, 0x65, 0x22, 0x3a, 0x34, 0x2c, 0x22, 0x6d, 0x61,
  0x74, 0x65, 0x72, 0x69, 0x61, 0x6c, 0x22, 0x3a, 0x30, 0x7d, 0x5d, 0x2c,
  0x22, 0x6e, 0x61, 0x6d, 0x65, 0x22, 0x3a, 0x22, 0x4d, 0x65, 0x73, 0x68,
  0x22, 0x7d, 0x5d, 0x2c, 0x22, 0x61, 0x63, 0x63, 0x65, 0x73, 0x73, 0x6f,
  0x72, 0x73, 0x22, 0x3a, 0x5b, 0x7b, 0x22, 0x62, 0x75, 0x66, 0x66, 0x65,
  0x72, 0x56, 0x69, 0x65, 0x77, 0x22, 0x3a, 0x30, 0x2c, 0x22, 0x62, 0x79,
  0x74, 0x65, 0x4f, 0x66, 0x66, 0x73, 0x65, 0x74, 0x22, 0x3a, 0x30, 0x2c,
  0x22, 0x63, 0x6f, 0x6d, 0x70, 0x6f, 0x6e, 0x65, 0x6e, 0x74, 0x54, 0x79,
  0x70, 0x65, 0x22, 0x3a, 0x35, 0x31, 0x32, 0x33, 0x2c, 0x22, 0x63, 0x6f,
  0x75, 0x6e, 0x74, 0x22, 0x3a, 0x33, 0x36, 0x2c, 0x22, 0x6d, 0x61, 0x78,
  0x22, 0x3a, 0x5b, 0x32, 0x33, 0x5d, 0x2c, 0x22, 0x6d, 0x69, 0x6e, 0x22,
  0x3a, 0x5b, 0x30, 0x5d, 0x2c, 0x22, 0x74, 0x79, 0x70, 0x65, 0x22, 0x3a,
  0x22, 0x53, 0x43, 0x41, 0x4c, 0x41, 0x52, 0x22, 0x7d, 0x2c, 0x7b, 0x22,
  0x62, 0x75, 0x66, 0x66, 0x65, 0x72, 0x56, 0x69, 0x65, 0x77, 0x22, 0x3a,
  0x31, 0x2c, 0x22, 0x62, 0x79, 0x74, 0x65, 0x4f, 0x66, 0x66, 0x73, 0x65,
  0x74, 0x22, 0x3a, 0x30, 0x2c, 0x22, 0x63, 0x6f, 0x6d, 0x70, 0x6f, 0x6e,
  0x65, 0x6e, 0x74, 0x54, 0x79, 0x70, 0x65, 0x22, 0x3a, 0x35, 0x31, 0x32,
  0x36, 0x2c, 0x22, 0x63, 0x6f, 0x75, 0x6e, 0x74, 0x22, 0x3a, 0x32, 0x34,
  0x2c, 0x22, 0x6d, 0x61, 0x78, 0x22, 0x3a, 0x5b, 0x31, 0x2e, 0x30, 0x2c,
  0x31, 0x2e, 0x30, 0x2c, 0x31, 0x2e, 0x30, 0x5d, 0x2c, 0x22, 0x6d, 0x69,
  0x6e, 0x22, 0x3a, 0x5b, 0x2d, 0x31, 0x2e, 0x30, 0x2c, 0x2d, 0x31, 0x2e,
  0x30, 0x2c, 0x2d, 0x31, 0x2e, 0x30, 0x5d, 0x2c, 0x22, 0x74, 0x79, 0x70,
  0x65, 0x22, 0x3a, 0x22, 0x56, 0x45, 0x43, 0x33, 0x22, 0x7d, 0x2c, 0x7b,
  0x22, 0x62, 0x75, 0x66, 0x66, 0x65, 0x72, 0x56, 0x69, 0x65, 0x77, 0x22,
  0x3a, 0x31, 0x2c, 0x22, 0x62, 0x79, 0x74, 0x65, 0x4f, 0x66, 0x66, 0x73,
  0x65, 0x74, 0x22, 0x3a, 0x32, 0x38, 0x38, 0x2c, 0x22, 0x63, 0x6f, 0x6d,
  0x70, 0x6f, 0x6e, 0x65, 0x6e, 0x74, 0x54, 0x79, 0x70, 0x65, 0x22, 0x3a,
  0x35, 0x31, 0x32, 0x36, 0x2c, 0x22, 0x63, 0x6f, 0x75, 0x6e, 0x74, 0x22,
  0x3a, 0x32, 0x34, 0x2c, 0x22, 0x6d, 0x61, 0x78, 0x22, 0x3a, 0x5b, 0x30,
  0x2e, 0x35, 0x2c, 0x30, 0x2e, 0x35, 0x2c, 0x30, 0x2e, 0x35, 0x5d, 0x2c,
  0x22, 0x6d, 0x69, 0x6e, 0x22, 0x3a, 0x5b, 0x2d, 0x30, 0x2e, 0x35, 0x2c,
  0x2d, 0x30, 0x2e, 0x35, 0x2c, 0x2d, 0x30, 0x2e, 0x35, 0x5d, 0x2c, 0x22,
  0x74, 0x79, 0x70, 0x65, 0x22, 0x3a, 0x22, 0x56, 0x45, 0x43, 0x33, 0x22,
  0x7d, 0x5d, 0x2c, 0x22, 0x6d, 0x61, 0x74, 0x65, 0x72, 0x69, 0x61, 0x6c,
  0x73, 0x22, 0x3a, 0x5b, 0x7b, 0x22, 0x70, 0x62, 0x72, 0x4d, 0x65, 0x74,
  0x61, 0x6c, 0x6c, 0x69, 0x63, 0x52, 0x6f, 0x75, 0x67, 0x68, 0x6e, 0x65,
  0x73, 0x73, 0x22, 0x3a, 0x7b, 0x22, 0x62, 0x61, 0x73, 0x65, 0x43, 0x6f,
  0x6c, 0x6f, 0x72, 0x46, 0x61, 0x63, 0x74, 0x6f, 0x72, 0x22, 0x3a, 0x5b,
  0x30, 0x2e, 0x38, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x31, 0x31, 0x39,
  0x32, 0x30, 0x39, 0x32, 0x39, 0x2c, 0x30, 0x2e, 0x30, 0x2c, 0x30, 0x2e,
  0x30, 0x2c, 0x31, 0x2e, 0x30, 0x5d, 0x2c, 0x22, 0x6d, 0x65, 0x74, 0x61,
  0x6c, 0x6c, 0x69, 0x63, 0x46, 0x61, 0x63, 0x74, 0x6f, 0x72, 0x22, 0x3a,
  0x30, 0x2e, 0x30, 0x7d, 0x2c, 0x22, 0x6e, 0x61, 0x6d, 0x65, 0x22, 0x3a,
  0x22, 0x52, 0x65, 0x64, 0x22, 0x7d, 0x5d, 0x2c, 0x22, 0x62, 0x75, 0x66,
  0x66, 0x65, 0x72, 0x56, 0x69, 0x65, 0x77, 0x73, 0x22, 0x3a, 0x5b, 0x7b,
  0x22, 0x62, 0x75, 0x66, 0x66, 0x65, 0x72, 0x22, 0x3a, 0x30, 0x2c, 0x22,
  0x62, 0x79, 0x74, 0x65, 0x4f, 0x66, 0x66, 0x73, 0x65, 0x74, 0x22, 0x3a,
  0x35, 0x37, 0x36, 0x2c, 0x22, 0x62, 0x79, 0x74, 0x65, 0x4c, 0x65, 0x6e,
  0x67, 0x74, 0x68, 0x22, 0x3a, 0x37, 0x32, 0x2c, 0x22, 0x74, 0x61, 0x72,
  0x67, 0x65, 0x74, 0x22, 0x3a, 0x33, 0x34, 0x39, 0x36, 0x33, 0x7d, 0x2c,
  0x7b, 0x22, 0x62, 0x75, 0x66, 0x66, 0x65, 0x72, 0x22, 0x3a, 0x30, 0x2c,
  0x22, 0x62, 0x79, 0x74, 0x65, 0x4f, 0x66, 0x66, 0x73, 0x65, 0x74, 0x22,
  0x3a, 0x30, 0x2c, 0x22, 0x62, 0x79, 0x74, 0x65, 0x4c, 0x65, 0x6e, 0x67,
  0x74, 0x68, 0x22, 0x3a, 0x35, 0x37, 0x36, 0x2c, 0x22, 0x62, 0x79, 0x74,
  0x65, 0x53, 0x74, 0x72, 0x69, 0x64, 0x65, 0x22, 0x3a, 0x31, 0x32, 0x2c,
  0x22, 0x74, 0x61, 0x72, 0x67, 0x65, 0x74, 0x22, 0x3a, 0x33, 0x34, 0x39,
  0x36, 0x32, 0x7d, 0x5d, 0x2c, 0x22, 0x62, 0x75, 0x66, 0x66, 0x65, 0x72,
  0x73, 0x22, 0x3a, 0x5b, 0x7b, 0x22, 0x62, 0x79, 0x74, 0x65, 0x4c, 0x65,
  0x6e, 0x67, 0x74, 0x68, 0x22, 0x3a, 0x36, 0x34, 0x38, 0x7d, 0x5d, 0x7d,
  0x88, 0x02, 0x00, 0x00, 0x42, 0x49, 0x4e, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x00, 0x3f,
  0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0xbf, 0x00, 0x00, 0x01, 0x00,
  0x02, 0x00, 0x03, 0x00, 0x02, 0x00, 0x01, 0x00, 0x04, 0x00, 0x05, 0x00,
  0x06, 0x00, 0x07, 0x00, 0x06, 0x00, 0x05, 0x00, 0x08, 0x00, 0x09, 0x00,
  0x0a, 0x00, 0x0b, 0x00, 0x0a, 0x00, 0x09, 0x00, 0x0c, 0x00, 0x0d, 0x00,
  0x0e, 0x00, 0x0f, 0x00, 0x0e, 0x00, 0x0d, 0x00, 0x10, 0x00, 0x11, 0x00,
  0x12, 0x00, 0x13, 0x00, 0x12, 0x00, 0x11, 0x00, 0x14, 0x00, 0x15, 0x00,
  0x16, 0x00, 0x17, 0x00, 0x16, 0x00, 0x15, 0x00
};
static const size_t kBoxGlbSize = 1664;

// Simple GLTF model viewer using cgltf
// Demonstrates loading and rendering GLTF/GLB files with WebGPU
class GltfModelExample : public Example {
public:
    explicit GltfModelExample(mgfx::Context& ctx) : ctx_(ctx), window_(ctx.windows()[0]) {
        orbitControls_.setDistance(5.0f);
        orbitControls_.setPitch(0.4f);
        orbitControls_.setYaw(0.5f);

        // Create dialog context for file open dialog (nullptr = standalone dialogs)
        dialogCtx_ = std::make_unique<mgfx::dialogs::DialogContext>(nullptr);

        loadDefaultModel();
        createIBLResources();
        createSkyboxPipeline();
        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
    }

    ~GltfModelExample() override {
        releaseBlitResources();
        releaseSkyboxResources();
        releaseOffscreenResources();
        releaseModelResources();
        releaseIBLResources();
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "GLTF Model"; }

    const char* description() const override {
        return "GLTF/GLB model loading and PBR rendering:\n"
               "- Uses cgltf for parsing\n"
               "- PBR metallic-roughness workflow\n"
               "- Image-Based Lighting (IBL)\n"
               "- Cook-Torrance BRDF\n"
               "- Orbit camera controls\n"
               "- MSAA support";
    }

    void onUpdate(float deltaTime) override {
        (void)deltaTime;

        // Check if MSAA setting or window size changed
        uint32_t w = static_cast<uint32_t>(window_->pixelWidth());
        uint32_t h = static_cast<uint32_t>(window_->pixelHeight());
        if (pendingSampleCount_ != sampleCount_ || w != textureWidth_ || h != textureHeight_) {
            sampleCount_ = pendingSampleCount_;
            recreateForMSAA();
        }

        updateUniforms();
        renderOffscreen();
    }

    void onRender(WGPURenderPassEncoder encoder) override {
        // Blit offscreen texture to screen
        wgpuRenderPassEncoderSetPipeline(encoder, blitPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, blitBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 6, 1, 0, 0);
    }

    void onImGui() override {
#ifdef MGFX_HAS_IMGUI
        if (ImGui::Button("Open Model...")) {
            auto path = dialogCtx_->promptForFile(
                mgfx::dialogs::FileDialogMode::Open,
                "gltf;glb",
                std::filesystem::path{}
            );
            if (path.has_value()) {
                loadModelFromPath(path->string());
            }
        }

        ImGui::Separator();
        const char* msaaOptions[] = { "1x (Off)", "4x" };
        int msaaIndex = (pendingSampleCount_ == 4) ? 1 : 0;
        if (ImGui::Combo("MSAA", &msaaIndex, msaaOptions, 2)) {
            pendingSampleCount_ = (msaaIndex == 1) ? 4 : 1;
        }

        ImGui::Separator();
        if (!loadError_.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Error: %s", loadError_.c_str());
        } else {
            ImGui::Text("Model: %s", modelName_.c_str());
            ImGui::Text("Vertices: %zu", vertexCount_);
            ImGui::Text("Indices: %zu", indexCount_);
            ImGui::Text("Meshes: %zu", meshCount_);
        }

        ImGui::Separator();
        ImGui::Text("PBR Rendering");
        ImGui::ColorEdit3("Light Color", lightColor_);
        ImGui::Checkbox("Show Skybox", &showSkybox_);

        ImGui::Separator();
        ImGui::Text("Controls:");
        ImGui::Text("  Drag: Rotate camera");
        ImGui::Text("  Scroll: Zoom");
        ImGui::Text("  Right-drag: Pan");
#endif
    }

    bool onEvent(const mgfx::Event& event) override {
        return orbitControls_.onEvent(event);
    }

private:
    OrbitControls orbitControls_;
    mgfx::Context& ctx_;
    mgfx::Window* window_;
    std::unique_ptr<mgfx::dialogs::DialogContext> dialogCtx_;
    WGPUShaderModule shaderModule_ = nullptr;
    WGPURenderPipeline pipeline_ = nullptr;
    WGPUBuffer uniformBuffer_ = nullptr;
    WGPUBindGroupLayout bindGroupLayout_ = nullptr;
    WGPUBindGroup bindGroup_ = nullptr;

    // Model resources
    WGPUBuffer vertexBuffer_ = nullptr;
    WGPUBuffer indexBuffer_ = nullptr;
    size_t vertexCount_ = 0;
    size_t indexCount_ = 0;
    size_t meshCount_ = 0;
    std::string modelName_;
    std::string loadError_;
    std::string modelDir_;  // Directory containing the model
    bool hasTextures_ = false;
    mgfx::ResourceManager resources_;  // For loading embedded resources
    sk_sp<SkData> gltfData_;  // Keep alive for cgltf_parse
    sk_sp<SkData> binData_;   // Keep alive for cgltf buffer

    // Texture resources (PBR textures)
    WGPUTexture albedoTexture_ = nullptr;
    WGPUTextureView albedoTextureView_ = nullptr;
    WGPUTexture metallicRoughnessTexture_ = nullptr;
    WGPUTextureView metallicRoughnessTextureView_ = nullptr;
    WGPUTexture normalTexture_ = nullptr;
    WGPUTextureView normalTextureView_ = nullptr;
    WGPUTexture occlusionTexture_ = nullptr;
    WGPUTextureView occlusionTextureView_ = nullptr;
    WGPUTexture emissiveTexture_ = nullptr;
    WGPUTextureView emissiveTextureView_ = nullptr;
    WGPUSampler modelSampler_ = nullptr;

    // IBL resources
    WGPUTexture envCubemap_ = nullptr;
    WGPUTextureView envCubemapView_ = nullptr;
    WGPUTexture irradianceCubemap_ = nullptr;
    WGPUTextureView irradianceCubemapView_ = nullptr;
    WGPUTexture brdfLut_ = nullptr;
    WGPUTextureView brdfLutView_ = nullptr;
    WGPUSampler iblSampler_ = nullptr;
    static constexpr uint32_t kEnvMapSize = 256;
    static constexpr uint32_t kIrradianceMapSize = 32;
    static constexpr uint32_t kBrdfLutSize = 256;
    static constexpr uint32_t kEnvMapMipLevels = 6;  // For roughness levels

    // Offscreen resources
    WGPUTexture msaaTexture_ = nullptr;
    WGPUTextureView msaaTextureView_ = nullptr;
    WGPUTexture colorTexture_ = nullptr;
    WGPUTextureView colorTextureView_ = nullptr;
    WGPUTexture depthTexture_ = nullptr;
    WGPUTextureView depthTextureView_ = nullptr;
    WGPUSampler sampler_ = nullptr;

    // Blit resources
    WGPUShaderModule blitShader_ = nullptr;
    WGPURenderPipeline blitPipeline_ = nullptr;
    WGPUBindGroupLayout blitBindGroupLayout_ = nullptr;
    WGPUBindGroup blitBindGroup_ = nullptr;

    // Skybox resources
    WGPUShaderModule skyboxShader_ = nullptr;
    WGPURenderPipeline skyboxPipeline_ = nullptr;
    WGPUBindGroupLayout skyboxBindGroupLayout_ = nullptr;
    WGPUBindGroup skyboxBindGroup_ = nullptr;
    WGPUBuffer skyboxUniformBuffer_ = nullptr;
    bool showSkybox_ = true;

    // Settings
    float lightColor_[3] = {1.0f, 0.95f, 0.9f};

    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    // PBR Uniform data layout:
    // mat4 mvp (64), mat4 model (64), vec4 eyePos (16), vec4 lightPos (16),
    // vec4 lightColor (16), vec4 baseColorFactor (16), vec4 emissiveFactor (16), vec4 materialParams (16)
    static constexpr size_t kUniformSize = 224;

    struct Vertex {
        float position[3];
        float normal[3];
        float uv[2];
    };

    void releaseModelResources() {
        if (vertexBuffer_) { wgpuBufferRelease(vertexBuffer_); vertexBuffer_ = nullptr; }
        if (indexBuffer_) { wgpuBufferRelease(indexBuffer_); indexBuffer_ = nullptr; }
        // Release all PBR textures
        if (albedoTextureView_) { wgpuTextureViewRelease(albedoTextureView_); albedoTextureView_ = nullptr; }
        if (albedoTexture_) { wgpuTextureRelease(albedoTexture_); albedoTexture_ = nullptr; }
        if (metallicRoughnessTextureView_) { wgpuTextureViewRelease(metallicRoughnessTextureView_); metallicRoughnessTextureView_ = nullptr; }
        if (metallicRoughnessTexture_) { wgpuTextureRelease(metallicRoughnessTexture_); metallicRoughnessTexture_ = nullptr; }
        if (normalTextureView_) { wgpuTextureViewRelease(normalTextureView_); normalTextureView_ = nullptr; }
        if (normalTexture_) { wgpuTextureRelease(normalTexture_); normalTexture_ = nullptr; }
        if (occlusionTextureView_) { wgpuTextureViewRelease(occlusionTextureView_); occlusionTextureView_ = nullptr; }
        if (occlusionTexture_) { wgpuTextureRelease(occlusionTexture_); occlusionTexture_ = nullptr; }
        if (emissiveTextureView_) { wgpuTextureViewRelease(emissiveTextureView_); emissiveTextureView_ = nullptr; }
        if (emissiveTexture_) { wgpuTextureRelease(emissiveTexture_); emissiveTexture_ = nullptr; }
        if (modelSampler_) { wgpuSamplerRelease(modelSampler_); modelSampler_ = nullptr; }
    }

    void releaseOffscreenResources() {
        if (depthTextureView_) { wgpuTextureViewRelease(depthTextureView_); depthTextureView_ = nullptr; }
        if (depthTexture_) { wgpuTextureRelease(depthTexture_); depthTexture_ = nullptr; }
        if (colorTextureView_) { wgpuTextureViewRelease(colorTextureView_); colorTextureView_ = nullptr; }
        if (colorTexture_) { wgpuTextureRelease(colorTexture_); colorTexture_ = nullptr; }
        if (msaaTextureView_) { wgpuTextureViewRelease(msaaTextureView_); msaaTextureView_ = nullptr; }
        if (msaaTexture_) { wgpuTextureRelease(msaaTexture_); msaaTexture_ = nullptr; }
        if (sampler_) { wgpuSamplerRelease(sampler_); sampler_ = nullptr; }
    }

    void releaseBlitResources() {
        if (blitBindGroup_) { wgpuBindGroupRelease(blitBindGroup_); blitBindGroup_ = nullptr; }
        if (blitBindGroupLayout_) { wgpuBindGroupLayoutRelease(blitBindGroupLayout_); blitBindGroupLayout_ = nullptr; }
        if (blitPipeline_) { wgpuRenderPipelineRelease(blitPipeline_); blitPipeline_ = nullptr; }
        if (blitShader_) { wgpuShaderModuleRelease(blitShader_); blitShader_ = nullptr; }
    }

    void releaseSkyboxResources() {
        if (skyboxBindGroup_) { wgpuBindGroupRelease(skyboxBindGroup_); skyboxBindGroup_ = nullptr; }
        if (skyboxBindGroupLayout_) { wgpuBindGroupLayoutRelease(skyboxBindGroupLayout_); skyboxBindGroupLayout_ = nullptr; }
        if (skyboxPipeline_) { wgpuRenderPipelineRelease(skyboxPipeline_); skyboxPipeline_ = nullptr; }
        if (skyboxShader_) { wgpuShaderModuleRelease(skyboxShader_); skyboxShader_ = nullptr; }
        if (skyboxUniformBuffer_) { wgpuBufferRelease(skyboxUniformBuffer_); skyboxUniformBuffer_ = nullptr; }
    }

    void releaseIBLResources() {
        if (envCubemapView_) { wgpuTextureViewRelease(envCubemapView_); envCubemapView_ = nullptr; }
        if (envCubemap_) { wgpuTextureRelease(envCubemap_); envCubemap_ = nullptr; }
        if (irradianceCubemapView_) { wgpuTextureViewRelease(irradianceCubemapView_); irradianceCubemapView_ = nullptr; }
        if (irradianceCubemap_) { wgpuTextureRelease(irradianceCubemap_); irradianceCubemap_ = nullptr; }
        if (brdfLutView_) { wgpuTextureViewRelease(brdfLutView_); brdfLutView_ = nullptr; }
        if (brdfLut_) { wgpuTextureRelease(brdfLut_); brdfLut_ = nullptr; }
        if (iblSampler_) { wgpuSamplerRelease(iblSampler_); iblSampler_ = nullptr; }
    }

    // Convert cubemap face index and UV to 3D direction
    static glm::vec3 cubemapDirection(uint32_t face, float u, float v) {
        // u, v in [-1, 1]
        float uc = 2.0f * u - 1.0f;
        float vc = 2.0f * v - 1.0f;
        switch (face) {
            case 0: return glm::normalize(glm::vec3( 1.0f,   -vc,   -uc)); // +X
            case 1: return glm::normalize(glm::vec3(-1.0f,   -vc,    uc)); // -X
            case 2: return glm::normalize(glm::vec3(   uc,  1.0f,    vc)); // +Y
            case 3: return glm::normalize(glm::vec3(   uc, -1.0f,   -vc)); // -Y
            case 4: return glm::normalize(glm::vec3(   uc,   -vc,  1.0f)); // +Z
            case 5: return glm::normalize(glm::vec3(  -uc,   -vc, -1.0f)); // -Z
            default: return glm::vec3(0.0f);
        }
    }

    // Generate procedural HDR sky environment
    glm::vec3 proceduralSky(const glm::vec3& dir) {
        // Sun direction
        glm::vec3 sunDir = glm::normalize(glm::vec3(0.5f, 0.7f, 0.3f));

        // Sky gradient (horizon to zenith)
        float horizon = 1.0f - std::abs(dir.y);
        glm::vec3 skyColor = glm::mix(
            glm::vec3(0.3f, 0.5f, 0.9f),  // Zenith (blue)
            glm::vec3(0.7f, 0.8f, 0.95f), // Horizon (light blue)
            horizon * horizon
        );

        // Ground color
        if (dir.y < 0.0f) {
            float groundBlend = std::min(1.0f, -dir.y * 4.0f);
            skyColor = glm::mix(skyColor, glm::vec3(0.2f, 0.2f, 0.2f), groundBlend);
        }

        // Sun
        float sunDot = std::max(0.0f, glm::dot(dir, sunDir));
        float sunIntensity = std::pow(sunDot, 256.0f) * 50.0f;  // Sharp bright sun
        sunIntensity += std::pow(sunDot, 8.0f) * 2.0f;          // Sun glow
        glm::vec3 sunColor = glm::vec3(1.0f, 0.95f, 0.8f);

        return skyColor + sunColor * sunIntensity;
    }

    void createIBLResources() {
        WGPUDevice device = ctx_.device();

        // Create IBL sampler with trilinear filtering for mip levels
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        iblSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);

        // Generate environment cubemap
        generateEnvironmentCubemap();

        // Generate irradiance cubemap
        generateIrradianceCubemap();

        // Generate BRDF LUT
        generateBrdfLut();
    }

    void generateEnvironmentCubemap() {
        WGPUDevice device = ctx_.device();
        uint32_t size = kEnvMapSize;

        // Create cubemap texture with mip levels
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {size, size, 6};
        texDesc.mipLevelCount = kEnvMapMipLevels;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA16Float;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        envCubemap_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Generate each face and mip level
        for (uint32_t mip = 0; mip < kEnvMapMipLevels; mip++) {
            uint32_t mipSize = size >> mip;
            if (mipSize < 1) mipSize = 1;

            // Roughness increases with mip level (for pre-filtered env map)
            float roughness = static_cast<float>(mip) / static_cast<float>(kEnvMapMipLevels - 1);

            for (uint32_t face = 0; face < 6; face++) {
                std::vector<uint16_t> pixels(mipSize * mipSize * 4);

                for (uint32_t y = 0; y < mipSize; y++) {
                    for (uint32_t x = 0; x < mipSize; x++) {
                        float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(mipSize);
                        float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(mipSize);
                        glm::vec3 dir = cubemapDirection(face, u, v);

                        glm::vec3 color;
                        if (mip == 0) {
                            // Base mip: sharp environment
                            color = proceduralSky(dir);
                        } else {
                            // Higher mips: pre-filtered with importance sampling approximation
                            // Simple box blur approximation for roughness
                            color = glm::vec3(0.0f);
                            int samples = 16;
                            for (int s = 0; s < samples; s++) {
                                float angle = static_cast<float>(s) / static_cast<float>(samples) * 6.28318f;
                                float spread = roughness * 0.5f;
                                glm::vec3 tangent = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0.001f)));
                                glm::vec3 bitangent = glm::cross(dir, tangent);
                                glm::vec3 sampleDir = glm::normalize(
                                    dir + tangent * std::cos(angle) * spread + bitangent * std::sin(angle) * spread
                                );
                                color += proceduralSky(sampleDir);
                            }
                            color /= static_cast<float>(samples);
                        }

                        // Convert to half float
                        size_t idx = (y * mipSize + x) * 4;
                        pixels[idx + 0] = glm::packHalf1x16(color.r);
                        pixels[idx + 1] = glm::packHalf1x16(color.g);
                        pixels[idx + 2] = glm::packHalf1x16(color.b);
                        pixels[idx + 3] = glm::packHalf1x16(1.0f);
                    }
                }

                // Upload face
                WGPUTexelCopyTextureInfo destTexture = {};
                destTexture.texture = envCubemap_;
                destTexture.mipLevel = mip;
                destTexture.origin = {0, 0, face};

                WGPUTexelCopyBufferLayout dataLayout = {};
                dataLayout.bytesPerRow = mipSize * 4 * sizeof(uint16_t);
                dataLayout.rowsPerImage = mipSize;

                WGPUExtent3D writeSize = {mipSize, mipSize, 1};
                wgpuQueueWriteTexture(ctx_.queue(), &destTexture, pixels.data(),
                    pixels.size() * sizeof(uint16_t), &dataLayout, &writeSize);
            }
        }

        // Create cubemap view
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA16Float;
        viewDesc.dimension = WGPUTextureViewDimension_Cube;
        viewDesc.baseMipLevel = 0;
        viewDesc.mipLevelCount = kEnvMapMipLevels;
        viewDesc.baseArrayLayer = 0;
        viewDesc.arrayLayerCount = 6;
        envCubemapView_ = wgpuTextureCreateView(envCubemap_, &viewDesc);
    }

    void generateIrradianceCubemap() {
        WGPUDevice device = ctx_.device();
        uint32_t size = kIrradianceMapSize;

        // Create irradiance cubemap (single mip level)
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {size, size, 6};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA16Float;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        irradianceCubemap_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Convolve environment map for diffuse irradiance
        for (uint32_t face = 0; face < 6; face++) {
            std::vector<uint16_t> pixels(size * size * 4);

            for (uint32_t y = 0; y < size; y++) {
                for (uint32_t x = 0; x < size; x++) {
                    float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
                    float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
                    glm::vec3 normal = cubemapDirection(face, u, v);

                    // Compute irradiance by sampling hemisphere
                    glm::vec3 irradiance(0.0f);
                    glm::vec3 up = std::abs(normal.y) < 0.999f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
                    glm::vec3 right = glm::normalize(glm::cross(up, normal));
                    up = glm::cross(normal, right);

                    float sampleDelta = 0.1f;  // Coarse sampling for speed
                    int nrSamples = 0;
                    for (float phi = 0.0f; phi < 6.28318f; phi += sampleDelta) {
                        for (float theta = 0.0f; theta < 1.5708f; theta += sampleDelta) {
                            // Spherical to cartesian (tangent space)
                            glm::vec3 tangentSample(
                                std::sin(theta) * std::cos(phi),
                                std::sin(theta) * std::sin(phi),
                                std::cos(theta)
                            );
                            // Tangent to world
                            glm::vec3 sampleVec = tangentSample.x * right + tangentSample.y * up + tangentSample.z * normal;

                            irradiance += proceduralSky(sampleVec) * std::cos(theta) * std::sin(theta);
                            nrSamples++;
                        }
                    }
                    irradiance = 3.14159f * irradiance / static_cast<float>(nrSamples);

                    size_t idx = (y * size + x) * 4;
                    pixels[idx + 0] = glm::packHalf1x16(irradiance.r);
                    pixels[idx + 1] = glm::packHalf1x16(irradiance.g);
                    pixels[idx + 2] = glm::packHalf1x16(irradiance.b);
                    pixels[idx + 3] = glm::packHalf1x16(1.0f);
                }
            }

            WGPUTexelCopyTextureInfo destTexture = {};
            destTexture.texture = irradianceCubemap_;
            destTexture.origin = {0, 0, face};

            WGPUTexelCopyBufferLayout dataLayout = {};
            dataLayout.bytesPerRow = size * 4 * sizeof(uint16_t);
            dataLayout.rowsPerImage = size;

            WGPUExtent3D writeSize = {size, size, 1};
            wgpuQueueWriteTexture(ctx_.queue(), &destTexture, pixels.data(),
                pixels.size() * sizeof(uint16_t), &dataLayout, &writeSize);
        }

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA16Float;
        viewDesc.dimension = WGPUTextureViewDimension_Cube;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 6;
        irradianceCubemapView_ = wgpuTextureCreateView(irradianceCubemap_, &viewDesc);
    }

    void generateBrdfLut() {
        WGPUDevice device = ctx_.device();
        uint32_t size = kBrdfLutSize;

        // Create BRDF LUT texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {size, size, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RG16Float;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        brdfLut_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Generate BRDF integration LUT
        std::vector<uint16_t> pixels(size * size * 2);

        for (uint32_t y = 0; y < size; y++) {
            float roughness = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
            for (uint32_t x = 0; x < size; x++) {
                float NdotV = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
                NdotV = std::max(NdotV, 0.001f);

                glm::vec2 integratedBRDF = integrateBRDF(NdotV, roughness);

                size_t idx = (y * size + x) * 2;
                pixels[idx + 0] = glm::packHalf1x16(integratedBRDF.x);
                pixels[idx + 1] = glm::packHalf1x16(integratedBRDF.y);
            }
        }

        WGPUTexelCopyTextureInfo destTexture = {};
        destTexture.texture = brdfLut_;

        WGPUTexelCopyBufferLayout dataLayout = {};
        dataLayout.bytesPerRow = size * 2 * sizeof(uint16_t);
        dataLayout.rowsPerImage = size;

        WGPUExtent3D writeSize = {size, size, 1};
        wgpuQueueWriteTexture(ctx_.queue(), &destTexture, pixels.data(),
            pixels.size() * sizeof(uint16_t), &dataLayout, &writeSize);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RG16Float;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        brdfLutView_ = wgpuTextureCreateView(brdfLut_, &viewDesc);
    }

    // Hammersley sequence for quasi-random sampling
    static float radicalInverseVdC(uint32_t bits) {
        bits = (bits << 16u) | (bits >> 16u);
        bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
        bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
        bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
        bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
        return static_cast<float>(bits) * 2.3283064365386963e-10f;
    }

    static glm::vec2 hammersley(uint32_t i, uint32_t N) {
        return glm::vec2(static_cast<float>(i) / static_cast<float>(N), radicalInverseVdC(i));
    }

    // Importance sample GGX
    static glm::vec3 importanceSampleGGX(glm::vec2 Xi, glm::vec3 N, float roughness) {
        float a = roughness * roughness;
        float phi = 2.0f * 3.14159f * Xi.x;
        float cosTheta = std::sqrt((1.0f - Xi.y) / (1.0f + (a * a - 1.0f) * Xi.y));
        float sinTheta = std::sqrt(1.0f - cosTheta * cosTheta);

        glm::vec3 H(std::cos(phi) * sinTheta, std::sin(phi) * sinTheta, cosTheta);

        glm::vec3 up = std::abs(N.z) < 0.999f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
        glm::vec3 tangent = glm::normalize(glm::cross(up, N));
        glm::vec3 bitangent = glm::cross(N, tangent);

        return glm::normalize(tangent * H.x + bitangent * H.y + N * H.z);
    }

    static float geometrySchlickGGX(float NdotV, float roughness) {
        float k = (roughness * roughness) / 2.0f;
        return NdotV / (NdotV * (1.0f - k) + k);
    }

    static float geometrySmith(float NdotV, float NdotL, float roughness) {
        return geometrySchlickGGX(NdotV, roughness) * geometrySchlickGGX(NdotL, roughness);
    }

    // Integrate BRDF for split sum approximation
    glm::vec2 integrateBRDF(float NdotV, float roughness) {
        glm::vec3 V(std::sqrt(1.0f - NdotV * NdotV), 0.0f, NdotV);
        glm::vec3 N(0.0f, 0.0f, 1.0f);

        float A = 0.0f;
        float B = 0.0f;

        const uint32_t SAMPLE_COUNT = 256;
        for (uint32_t i = 0; i < SAMPLE_COUNT; i++) {
            glm::vec2 Xi = hammersley(i, SAMPLE_COUNT);
            glm::vec3 H = importanceSampleGGX(Xi, N, roughness);
            glm::vec3 L = glm::normalize(2.0f * glm::dot(V, H) * H - V);

            float NdotL = std::max(L.z, 0.0f);
            float NdotH = std::max(H.z, 0.0f);
            float VdotH = std::max(glm::dot(V, H), 0.0f);

            if (NdotL > 0.0f) {
                float G = geometrySmith(NdotV, NdotL, roughness);
                float G_Vis = (G * VdotH) / (NdotH * NdotV);
                float Fc = std::pow(1.0f - VdotH, 5.0f);

                A += (1.0f - Fc) * G_Vis;
                B += Fc * G_Vis;
            }
        }
        A /= static_cast<float>(SAMPLE_COUNT);
        B /= static_cast<float>(SAMPLE_COUNT);
        return glm::vec2(A, B);
    }

    void recreateForMSAA() {
        releaseBlitResources();
        releaseOffscreenResources();
        if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }

        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
    }

    void loadDefaultModel() {
        cgltf_options options = {};
        cgltf_data* data = nullptr;
        cgltf_result result;
        bool modelLoaded = false;

        // Try to load DamagedHelmet from embedded resources first
        gltfData_ = resources_.loadData("res://DamagedHelmet/DamagedHelmet.gltf");
        if (gltfData_) {
            result = cgltf_parse(&options, gltfData_->data(), gltfData_->size(), &data);
            if (result == cgltf_result_success) {
                // Load external .bin buffer from embedded resources
                binData_ = resources_.loadData("res://DamagedHelmet/DamagedHelmet.bin");
                if (binData_ && data->buffers_count > 0) {
                    data->buffers[0].data = const_cast<void*>(binData_->data());
                    data->buffers[0].data_free_method = cgltf_data_free_method_none;
                    modelName_ = "DamagedHelmet.gltf (embedded)";
                    modelDir_ = "res://DamagedHelmet/";
                    hasTextures_ = true;
                    modelLoaded = true;
                } else {
                    cgltf_free(data);
                    data = nullptr;
                }
            }
        }

        // Try filesystem as fallback
        if (!modelLoaded) {
            const char* modelPath = "examples/wgpu_demo/resources/DamagedHelmet/DamagedHelmet.gltf";
            modelDir_ = "examples/wgpu_demo/resources/DamagedHelmet/";
            result = cgltf_parse_file(&options, modelPath, &data);

            if (result == cgltf_result_success) {
                // Load external buffers (.bin file)
                result = cgltf_load_buffers(&options, data, modelPath);
                if (result == cgltf_result_success) {
                    modelName_ = "DamagedHelmet.gltf";
                    hasTextures_ = true;
                    modelLoaded = true;
                } else {
                    cgltf_free(data);
                    data = nullptr;
                }
            }
        }

        // Fall back to embedded Box.glb if all loading failed
        if (!modelLoaded) {
            result = cgltf_parse(&options, kBoxGlbData, kBoxGlbSize, &data);
            if (result != cgltf_result_success) {
                loadError_ = "Failed to parse embedded GLTF";
                createFallbackCube();
                return;
            }

            modelName_ = "Box.glb (embedded)";

            // For GLB files parsed from memory, set buffer data pointer to binary chunk
            if (data->buffers_count > 0 && data->buffers[0].data == nullptr) {
                const size_t binDataOffset = 1016;  // Pre-calculated for Box.glb
                data->buffers[0].data = const_cast<void*>(static_cast<const void*>(kBoxGlbData + binDataOffset));
                data->buffers[0].data_free_method = cgltf_data_free_method_none;
            }
        }

        // Extract geometry from the first mesh
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;

        meshCount_ = data->meshes_count;

        for (size_t mi = 0; mi < data->meshes_count; mi++) {
            const cgltf_mesh& mesh = data->meshes[mi];

            for (size_t pi = 0; pi < mesh.primitives_count; pi++) {
                const cgltf_primitive& prim = mesh.primitives[pi];

                // Get position, normal, and UV accessors
                const cgltf_accessor* posAccessor = nullptr;
                const cgltf_accessor* normAccessor = nullptr;
                const cgltf_accessor* uvAccessor = nullptr;

                for (size_t ai = 0; ai < prim.attributes_count; ai++) {
                    if (prim.attributes[ai].type == cgltf_attribute_type_position) {
                        posAccessor = prim.attributes[ai].data;
                    } else if (prim.attributes[ai].type == cgltf_attribute_type_normal) {
                        normAccessor = prim.attributes[ai].data;
                    } else if (prim.attributes[ai].type == cgltf_attribute_type_texcoord) {
                        uvAccessor = prim.attributes[ai].data;
                    }
                }

                if (!posAccessor) continue;

                size_t baseVertex = vertices.size();

                // Extract vertices
                for (size_t vi = 0; vi < posAccessor->count; vi++) {
                    Vertex v = {};

                    cgltf_accessor_read_float(posAccessor, vi, v.position, 3);

                    if (normAccessor) {
                        cgltf_accessor_read_float(normAccessor, vi, v.normal, 3);
                    } else {
                        // Default normal pointing up
                        v.normal[1] = 1.0f;
                    }

                    if (uvAccessor) {
                        cgltf_accessor_read_float(uvAccessor, vi, v.uv, 2);
                    } else {
                        v.uv[0] = 0.0f;
                        v.uv[1] = 0.0f;
                    }

                    vertices.push_back(v);
                }

                // Extract indices
                if (prim.indices) {
                    for (size_t ii = 0; ii < prim.indices->count; ii++) {
                        size_t idx = cgltf_accessor_read_index(prim.indices, ii);
                        indices.push_back(static_cast<uint32_t>(baseVertex + idx));
                    }
                } else {
                    // Non-indexed geometry
                    for (size_t vi = 0; vi < posAccessor->count; vi++) {
                        indices.push_back(static_cast<uint32_t>(baseVertex + vi));
                    }
                }
            }
        }

        cgltf_free(data);

        if (vertices.empty()) {
            loadError_ = "No geometry found in model";
            createFallbackCube();
            return;
        }

        // Calculate bounding box and center the model
        glm::vec3 minBounds(FLT_MAX);
        glm::vec3 maxBounds(-FLT_MAX);

        for (const auto& v : vertices) {
            minBounds.x = std::min(minBounds.x, v.position[0]);
            minBounds.y = std::min(minBounds.y, v.position[1]);
            minBounds.z = std::min(minBounds.z, v.position[2]);
            maxBounds.x = std::max(maxBounds.x, v.position[0]);
            maxBounds.y = std::max(maxBounds.y, v.position[1]);
            maxBounds.z = std::max(maxBounds.z, v.position[2]);
        }

        glm::vec3 center = (minBounds + maxBounds) * 0.5f;
        float maxExtent = std::max({maxBounds.x - minBounds.x,
                                    maxBounds.y - minBounds.y,
                                    maxBounds.z - minBounds.z});

        // Normalize model to fit in a unit cube centered at origin
        float scale = 2.0f / maxExtent;
        for (auto& v : vertices) {
            v.position[0] = (v.position[0] - center.x) * scale;
            v.position[1] = (v.position[1] - center.y) * scale;
            v.position[2] = (v.position[2] - center.z) * scale;
        }

        vertexCount_ = vertices.size();
        indexCount_ = indices.size();

        createBuffers(vertices, indices);

        // Load textures if available
        if (hasTextures_) {
            loadTextures();
        }
    }

    void loadModelFromPath(const std::string& filePath) {
        // Release current model and bind group
        releaseModelResources();
        if (bindGroup_) {
            wgpuBindGroupRelease(bindGroup_);
            bindGroup_ = nullptr;
        }

        // Reset state
        loadError_.clear();
        hasTextures_ = false;
        vertexCount_ = 0;
        indexCount_ = 0;
        meshCount_ = 0;

        // Extract directory from path for texture loading
        std::filesystem::path path(filePath);
        modelDir_ = path.parent_path().string();
        if (!modelDir_.empty() && modelDir_.back() != '/') {
            modelDir_ += '/';
        }

        cgltf_options options = {};
        cgltf_data* data = nullptr;
        cgltf_result result = cgltf_parse_file(&options, filePath.c_str(), &data);

        if (result != cgltf_result_success) {
            loadError_ = "Failed to parse GLTF file";
            createFallbackCube();
            createBindGroup();
            return;
        }

        // Load external buffers (.bin file)
        result = cgltf_load_buffers(&options, data, filePath.c_str());
        if (result != cgltf_result_success) {
            cgltf_free(data);
            loadError_ = "Failed to load GLTF buffers";
            createFallbackCube();
            createBindGroup();
            return;
        }

        modelName_ = path.filename().string();
        hasTextures_ = true;  // Assume textures exist, loadTextures will handle missing ones

        // Extract geometry
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;

        meshCount_ = data->meshes_count;

        for (size_t mi = 0; mi < data->meshes_count; mi++) {
            const cgltf_mesh& mesh = data->meshes[mi];

            for (size_t pi = 0; pi < mesh.primitives_count; pi++) {
                const cgltf_primitive& prim = mesh.primitives[pi];

                const cgltf_accessor* posAccessor = nullptr;
                const cgltf_accessor* normAccessor = nullptr;
                const cgltf_accessor* uvAccessor = nullptr;

                for (size_t ai = 0; ai < prim.attributes_count; ai++) {
                    if (prim.attributes[ai].type == cgltf_attribute_type_position) {
                        posAccessor = prim.attributes[ai].data;
                    } else if (prim.attributes[ai].type == cgltf_attribute_type_normal) {
                        normAccessor = prim.attributes[ai].data;
                    } else if (prim.attributes[ai].type == cgltf_attribute_type_texcoord) {
                        uvAccessor = prim.attributes[ai].data;
                    }
                }

                if (!posAccessor) continue;

                size_t baseVertex = vertices.size();

                for (size_t vi = 0; vi < posAccessor->count; vi++) {
                    Vertex v = {};
                    cgltf_accessor_read_float(posAccessor, vi, v.position, 3);
                    if (normAccessor) {
                        cgltf_accessor_read_float(normAccessor, vi, v.normal, 3);
                    } else {
                        v.normal[1] = 1.0f;
                    }
                    if (uvAccessor) {
                        cgltf_accessor_read_float(uvAccessor, vi, v.uv, 2);
                    }
                    vertices.push_back(v);
                }

                if (prim.indices) {
                    for (size_t ii = 0; ii < prim.indices->count; ii++) {
                        size_t idx = cgltf_accessor_read_index(prim.indices, ii);
                        indices.push_back(static_cast<uint32_t>(baseVertex + idx));
                    }
                } else {
                    for (size_t vi = 0; vi < posAccessor->count; vi++) {
                        indices.push_back(static_cast<uint32_t>(baseVertex + vi));
                    }
                }
            }
        }

        cgltf_free(data);

        if (vertices.empty()) {
            loadError_ = "No geometry found in model";
            createFallbackCube();
            createBindGroup();
            return;
        }

        // Normalize model
        glm::vec3 minBounds(FLT_MAX);
        glm::vec3 maxBounds(-FLT_MAX);

        for (const auto& v : vertices) {
            minBounds.x = std::min(minBounds.x, v.position[0]);
            minBounds.y = std::min(minBounds.y, v.position[1]);
            minBounds.z = std::min(minBounds.z, v.position[2]);
            maxBounds.x = std::max(maxBounds.x, v.position[0]);
            maxBounds.y = std::max(maxBounds.y, v.position[1]);
            maxBounds.z = std::max(maxBounds.z, v.position[2]);
        }

        glm::vec3 center = (minBounds + maxBounds) * 0.5f;
        float maxExtent = std::max({maxBounds.x - minBounds.x,
                                    maxBounds.y - minBounds.y,
                                    maxBounds.z - minBounds.z});

        float scale = 2.0f / maxExtent;
        for (auto& v : vertices) {
            v.position[0] = (v.position[0] - center.x) * scale;
            v.position[1] = (v.position[1] - center.y) * scale;
            v.position[2] = (v.position[2] - center.z) * scale;
        }

        vertexCount_ = vertices.size();
        indexCount_ = indices.size();

        createBuffers(vertices, indices);

        // Try to load textures
        loadTextures();

        // Create bind group with new textures
        createBindGroup();
    }

    void createBindGroup() {
        if (!uniformBuffer_) return;
        if (!envCubemapView_ || !irradianceCubemapView_ || !brdfLutView_ || !iblSampler_) return;

        // If no textures loaded, create placeholders
        if (!albedoTextureView_) {
            createPlaceholderTextures();
        }

        WGPUBindGroupEntry bgEntries[11] = {};

        bgEntries[0].binding = 0;
        bgEntries[0].buffer = uniformBuffer_;
        bgEntries[0].size = kUniformSize;

        bgEntries[1].binding = 1;
        bgEntries[1].textureView = albedoTextureView_;

        bgEntries[2].binding = 2;
        bgEntries[2].textureView = metallicRoughnessTextureView_;

        bgEntries[3].binding = 3;
        bgEntries[3].textureView = normalTextureView_;

        bgEntries[4].binding = 4;
        bgEntries[4].textureView = occlusionTextureView_;

        bgEntries[5].binding = 5;
        bgEntries[5].textureView = emissiveTextureView_;

        bgEntries[6].binding = 6;
        bgEntries[6].sampler = modelSampler_;

        bgEntries[7].binding = 7;
        bgEntries[7].textureView = envCubemapView_;

        bgEntries[8].binding = 8;
        bgEntries[8].textureView = irradianceCubemapView_;

        bgEntries[9].binding = 9;
        bgEntries[9].textureView = brdfLutView_;

        bgEntries[10].binding = 10;
        bgEntries[10].sampler = iblSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = bindGroupLayout_;
        bgDesc.entryCount = 11;
        bgDesc.entries = bgEntries;
        bindGroup_ = wgpuDeviceCreateBindGroup(ctx_.device(), &bgDesc);
    }

    void createFallbackCube() {
        // Create a simple cube as fallback (with UVs)
        std::vector<Vertex> vertices = {
            // Front face
            {{-1, -1,  1}, { 0,  0,  1}, {0, 1}}, {{ 1, -1,  1}, { 0,  0,  1}, {1, 1}},
            {{ 1,  1,  1}, { 0,  0,  1}, {1, 0}}, {{-1,  1,  1}, { 0,  0,  1}, {0, 0}},
            // Back face
            {{ 1, -1, -1}, { 0,  0, -1}, {0, 1}}, {{-1, -1, -1}, { 0,  0, -1}, {1, 1}},
            {{-1,  1, -1}, { 0,  0, -1}, {1, 0}}, {{ 1,  1, -1}, { 0,  0, -1}, {0, 0}},
            // Top face
            {{-1,  1,  1}, { 0,  1,  0}, {0, 1}}, {{ 1,  1,  1}, { 0,  1,  0}, {1, 1}},
            {{ 1,  1, -1}, { 0,  1,  0}, {1, 0}}, {{-1,  1, -1}, { 0,  1,  0}, {0, 0}},
            // Bottom face
            {{-1, -1, -1}, { 0, -1,  0}, {0, 1}}, {{ 1, -1, -1}, { 0, -1,  0}, {1, 1}},
            {{ 1, -1,  1}, { 0, -1,  0}, {1, 0}}, {{-1, -1,  1}, { 0, -1,  0}, {0, 0}},
            // Right face
            {{ 1, -1,  1}, { 1,  0,  0}, {0, 1}}, {{ 1, -1, -1}, { 1,  0,  0}, {1, 1}},
            {{ 1,  1, -1}, { 1,  0,  0}, {1, 0}}, {{ 1,  1,  1}, { 1,  0,  0}, {0, 0}},
            // Left face
            {{-1, -1, -1}, {-1,  0,  0}, {0, 1}}, {{-1, -1,  1}, {-1,  0,  0}, {1, 1}},
            {{-1,  1,  1}, {-1,  0,  0}, {1, 0}}, {{-1,  1, -1}, {-1,  0,  0}, {0, 0}},
        };

        std::vector<uint32_t> indices;
        for (uint32_t face = 0; face < 6; face++) {
            uint32_t base = face * 4;
            indices.push_back(base + 0);
            indices.push_back(base + 1);
            indices.push_back(base + 2);
            indices.push_back(base + 0);
            indices.push_back(base + 2);
            indices.push_back(base + 3);
        }

        vertexCount_ = vertices.size();
        indexCount_ = indices.size();
        meshCount_ = 1;
        modelName_ = "Fallback Cube";

        createBuffers(vertices, indices);
    }

    void createBuffers(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        WGPUDevice device = ctx_.device();

        // Vertex buffer
        WGPUBufferDescriptor vbDesc = {};
        vbDesc.size = vertices.size() * sizeof(Vertex);
        vbDesc.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        vertexBuffer_ = wgpuDeviceCreateBuffer(device, &vbDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), vertexBuffer_, 0, vertices.data(), vbDesc.size);

        // Index buffer
        WGPUBufferDescriptor ibDesc = {};
        ibDesc.size = indices.size() * sizeof(uint32_t);
        ibDesc.usage = WGPUBufferUsage_Index | WGPUBufferUsage_CopyDst;
        indexBuffer_ = wgpuDeviceCreateBuffer(device, &ibDesc);
        wgpuQueueWriteBuffer(ctx_.queue(), indexBuffer_, 0, indices.data(), ibDesc.size);

        // Uniform buffer
        WGPUBufferDescriptor ubDesc = {};
        ubDesc.size = kUniformSize;
        ubDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        uniformBuffer_ = wgpuDeviceCreateBuffer(device, &ubDesc);
    }

    // Helper to load a single texture and create view
    // Supports both filesystem paths and res:// resource paths
    bool loadTextureFromFile(const std::string& path, WGPUTexture* outTexture, WGPUTextureView* outView) {
        int width, height, channels;
        unsigned char* data = nullptr;

        // Check if this is a resource path
        if (path.rfind("res://", 0) == 0) {
            // Load from ResourceManager
            sk_sp<SkData> imageData = resources_.loadData(path);
            if (!imageData) return false;
            data = stbi_load_from_memory(
                static_cast<const unsigned char*>(imageData->data()),
                static_cast<int>(imageData->size()),
                &width, &height, &channels, 4);
        } else {
            // Load from filesystem
            data = stbi_load(path.c_str(), &width, &height, &channels, 4);
        }

        if (!data) return false;

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        *outTexture = wgpuDeviceCreateTexture(ctx_.device(), &texDesc);

        WGPUTexelCopyTextureInfo destTexture = {};
        destTexture.texture = *outTexture;

        WGPUTexelCopyBufferLayout dataLayout = {};
        dataLayout.bytesPerRow = static_cast<uint32_t>(width * 4);
        dataLayout.rowsPerImage = static_cast<uint32_t>(height);

        WGPUExtent3D writeSize = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
        wgpuQueueWriteTexture(ctx_.queue(), &destTexture, data, width * height * 4, &dataLayout, &writeSize);

        stbi_image_free(data);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        *outView = wgpuTextureCreateView(*outTexture, &viewDesc);

        return true;
    }

    // Helper to create a 1x1 placeholder texture with specific RGBA color
    void createSinglePixelTexture(uint8_t r, uint8_t g, uint8_t b, uint8_t a, WGPUTexture* outTexture, WGPUTextureView* outView) {
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {1, 1, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        *outTexture = wgpuDeviceCreateTexture(ctx_.device(), &texDesc);

        uint8_t pixel[4] = {r, g, b, a};
        WGPUTexelCopyTextureInfo destTexture = {};
        destTexture.texture = *outTexture;

        WGPUTexelCopyBufferLayout dataLayout = {};
        dataLayout.bytesPerRow = 4;
        dataLayout.rowsPerImage = 1;

        WGPUExtent3D writeSize = {1, 1, 1};
        wgpuQueueWriteTexture(ctx_.queue(), &destTexture, pixel, 4, &dataLayout, &writeSize);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        *outView = wgpuTextureCreateView(*outTexture, &viewDesc);
    }

    void loadTextures() {
        // Load all 5 PBR textures from DamagedHelmet
        // Albedo (base color)
        if (!loadTextureFromFile(modelDir_ + "Default_albedo.jpg", &albedoTexture_, &albedoTextureView_)) {
            hasTextures_ = false;
            return;
        }

        // Metallic-Roughness (G=roughness, B=metallic in glTF spec)
        if (!loadTextureFromFile(modelDir_ + "Default_metalRoughness.jpg", &metallicRoughnessTexture_, &metallicRoughnessTextureView_)) {
            // Create placeholder: non-metallic (B=0), medium roughness (G=128)
            createSinglePixelTexture(0, 128, 0, 255, &metallicRoughnessTexture_, &metallicRoughnessTextureView_);
        }

        // Normal map
        if (!loadTextureFromFile(modelDir_ + "Default_normal.jpg", &normalTexture_, &normalTextureView_)) {
            // Create placeholder: flat normal pointing up (128, 128, 255)
            createSinglePixelTexture(128, 128, 255, 255, &normalTexture_, &normalTextureView_);
        }

        // Ambient Occlusion
        if (!loadTextureFromFile(modelDir_ + "Default_AO.jpg", &occlusionTexture_, &occlusionTextureView_)) {
            // Create placeholder: no occlusion (white)
            createSinglePixelTexture(255, 255, 255, 255, &occlusionTexture_, &occlusionTextureView_);
        }

        // Emissive
        if (!loadTextureFromFile(modelDir_ + "Default_emissive.jpg", &emissiveTexture_, &emissiveTextureView_)) {
            // Create placeholder: no emission (black)
            createSinglePixelTexture(0, 0, 0, 255, &emissiveTexture_, &emissiveTextureView_);
        }

        // Create sampler (shared for all textures)
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        modelSampler_ = wgpuDeviceCreateSampler(ctx_.device(), &samplerDesc);
    }

    void createOffscreenResources() {
        WGPUDevice device = ctx_.device();

        textureWidth_ = static_cast<uint32_t>(window_->pixelWidth());
        textureHeight_ = static_cast<uint32_t>(window_->pixelHeight());
        if (textureWidth_ == 0) textureWidth_ = 1;
        if (textureHeight_ == 0) textureHeight_ = 1;

        // MSAA texture
        if (sampleCount_ > 1) {
            WGPUTextureDescriptor msaaDesc = {};
            msaaDesc.size = {textureWidth_, textureHeight_, 1};
            msaaDesc.mipLevelCount = 1;
            msaaDesc.sampleCount = sampleCount_;
            msaaDesc.dimension = WGPUTextureDimension_2D;
            msaaDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaDesc.usage = WGPUTextureUsage_RenderAttachment;
            msaaTexture_ = wgpuDeviceCreateTexture(device, &msaaDesc);

            WGPUTextureViewDescriptor msaaViewDesc = {};
            msaaViewDesc.format = WGPUTextureFormat_BGRA8Unorm;
            msaaViewDesc.dimension = WGPUTextureViewDimension_2D;
            msaaViewDesc.mipLevelCount = 1;
            msaaViewDesc.arrayLayerCount = 1;
            msaaTextureView_ = wgpuTextureCreateView(msaaTexture_, &msaaViewDesc);
        }

        // Color texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {textureWidth_, textureHeight_, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_BGRA8Unorm;
        texDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        colorTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_BGRA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        colorTextureView_ = wgpuTextureCreateView(colorTexture_, &viewDesc);

        // Depth texture
        WGPUTextureDescriptor depthDesc = {};
        depthDesc.size = {textureWidth_, textureHeight_, 1};
        depthDesc.mipLevelCount = 1;
        depthDesc.sampleCount = sampleCount_;
        depthDesc.dimension = WGPUTextureDimension_2D;
        depthDesc.format = WGPUTextureFormat_Depth24Plus;
        depthDesc.usage = WGPUTextureUsage_RenderAttachment;
        depthTexture_ = wgpuDeviceCreateTexture(device, &depthDesc);

        WGPUTextureViewDescriptor depthViewDesc = {};
        depthViewDesc.format = WGPUTextureFormat_Depth24Plus;
        depthViewDesc.dimension = WGPUTextureViewDimension_2D;
        depthViewDesc.mipLevelCount = 1;
        depthViewDesc.arrayLayerCount = 1;
        depthTextureView_ = wgpuTextureCreateView(depthTexture_, &depthViewDesc);

        // Sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
        samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        sampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void updateUniforms() {
        // Model matrix (identity for now)
        glm::mat4 model = glm::mat4(1.0f);

        // View from orbit controls
        glm::mat4 view = orbitControls_.getViewMatrix();

        // Projection
        float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
        if (aspect == 0.0f) aspect = 1.0f;
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);

        // MVP
        glm::mat4 mvp = proj * view * model;

        // Get camera position from orbit controls
        glm::vec3 eyePos = orbitControls_.getPosition();

        // Point light position (slightly above and to the right of camera)
        glm::vec3 lightPos = eyePos + glm::vec3(2.0f, 3.0f, 1.0f);

        // Pack PBR uniforms (must match shader layout exactly - 224 bytes)
        struct {
            glm::mat4 mvp;              // 64 bytes
            glm::mat4 model;            // 64 bytes
            glm::vec4 eyePos;           // 16 bytes
            glm::vec4 lightPos;         // 16 bytes
            glm::vec4 lightColor;       // 16 bytes (rgb=color, w=intensity)
            glm::vec4 baseColorFactor;  // 16 bytes
            glm::vec4 emissiveFactor;   // 16 bytes
            glm::vec4 materialParams;   // 16 bytes (x=metallic, y=roughness, z=lightRange, w=unused)
        } uniforms;

        uniforms.mvp = mvp;
        uniforms.model = model;
        uniforms.eyePos = glm::vec4(eyePos, 1.0f);
        uniforms.lightPos = glm::vec4(lightPos, 1.0f);
        uniforms.lightColor = glm::vec4(lightColor_[0], lightColor_[1], lightColor_[2], 3.0f);  // intensity = 3.0
        uniforms.baseColorFactor = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);  // Use texture colors as-is
        uniforms.emissiveFactor = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);   // Use emissive texture as-is
        uniforms.materialParams = glm::vec4(1.0f, 1.0f, 10.0f, 0.0f);  // metallic=1, roughness=1, lightRange=10

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));
    }

    void renderOffscreen() {
        if (!vertexBuffer_ || !indexBuffer_ || !bindGroup_) return;

        WGPURenderPassColorAttachment colorAttachment = {};
        colorAttachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        colorAttachment.loadOp = WGPULoadOp_Clear;
        colorAttachment.clearValue = {0.15f, 0.15f, 0.2f, 1.0f};

        if (sampleCount_ > 1) {
            colorAttachment.view = msaaTextureView_;
            colorAttachment.resolveTarget = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Discard;
        } else {
            colorAttachment.view = colorTextureView_;
            colorAttachment.storeOp = WGPUStoreOp_Store;
        }

        WGPURenderPassDepthStencilAttachment depthAttachment = {};
        depthAttachment.view = depthTextureView_;
        depthAttachment.depthLoadOp = WGPULoadOp_Clear;
        depthAttachment.depthStoreOp = WGPUStoreOp_Discard;
        depthAttachment.depthClearValue = 1.0f;

        WGPURenderPassDescriptor renderPassDesc = {};
        renderPassDesc.colorAttachmentCount = 1;
        renderPassDesc.colorAttachments = &colorAttachment;
        renderPassDesc.depthStencilAttachment = &depthAttachment;

        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(ctx_.device(), nullptr);
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &renderPassDesc);

        // Render model first
        wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, vertexCount_ * sizeof(Vertex));
        wgpuRenderPassEncoderSetIndexBuffer(pass, indexBuffer_, WGPUIndexFormat_Uint32, 0, indexCount_ * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(pass, static_cast<uint32_t>(indexCount_), 1, 0, 0, 0);

        // Render skybox (at far plane, behind everything)
        renderSkybox(pass);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    void createPlaceholderTextures() {
        // Create placeholder textures for models without PBR textures
        // Albedo: light gray
        createSinglePixelTexture(180, 180, 180, 255, &albedoTexture_, &albedoTextureView_);
        // Metallic-Roughness: non-metallic (B=0), medium roughness (G=128)
        createSinglePixelTexture(0, 128, 0, 255, &metallicRoughnessTexture_, &metallicRoughnessTextureView_);
        // Normal: flat normal pointing up (128, 128, 255)
        createSinglePixelTexture(128, 128, 255, 255, &normalTexture_, &normalTextureView_);
        // Occlusion: no occlusion (white)
        createSinglePixelTexture(255, 255, 255, 255, &occlusionTexture_, &occlusionTextureView_);
        // Emissive: no emission (black)
        createSinglePixelTexture(0, 0, 0, 255, &emissiveTexture_, &emissiveTextureView_);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Nearest;
        samplerDesc.minFilter = WGPUFilterMode_Nearest;
        samplerDesc.maxAnisotropy = 1;
        modelSampler_ = wgpuDeviceCreateSampler(ctx_.device(), &samplerDesc);
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        // Full PBR shader with Cook-Torrance BRDF
        const char* shaderSource = R"(
const PI: f32 = 3.14159265359;

struct Uniforms {
    mvp: mat4x4f,
    model: mat4x4f,
    eyePos: vec4f,
    lightPos: vec4f,
    lightColor: vec4f,
    baseColorFactor: vec4f,
    emissiveFactor: vec4f,
    materialParams: vec4f,  // x=metallic, y=roughness, z=lightRange, w=unused
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var albedoTexture: texture_2d<f32>;
@group(0) @binding(2) var metallicRoughnessTexture: texture_2d<f32>;
@group(0) @binding(3) var normalTexture: texture_2d<f32>;
@group(0) @binding(4) var occlusionTexture: texture_2d<f32>;
@group(0) @binding(5) var emissiveTexture: texture_2d<f32>;
@group(0) @binding(6) var texSampler: sampler;
// IBL textures
@group(0) @binding(7) var envCubemap: texture_cube<f32>;
@group(0) @binding(8) var irradianceCubemap: texture_cube<f32>;
@group(0) @binding(9) var brdfLut: texture_2d<f32>;
@group(0) @binding(10) var iblSampler: sampler;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldPos: vec3f,
    @location(1) worldNormal: vec3f,
    @location(2) uv: vec2f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    let worldPos4 = uniforms.model * vec4f(in.position, 1.0);
    output.worldPos = worldPos4.xyz;
    output.position = uniforms.mvp * vec4f(in.position, 1.0);
    output.worldNormal = normalize((uniforms.model * vec4f(in.normal, 0.0)).xyz);
    output.uv = in.uv;
    return output;
}

// sRGB to linear color space
fn srgb_to_linear(srgb: vec4f) -> vec4f {
    let cutoff = srgb.rgb < vec3f(0.04045);
    let higher = pow((srgb.rgb + vec3f(0.055)) / 1.055, vec3f(2.4));
    let lower = srgb.rgb / 12.92;
    return vec4f(select(higher, lower, cutoff), srgb.a);
}

// Linear to sRGB color space
fn linear_to_srgb(linear: vec3f) -> vec3f {
    let cutoff = linear < vec3f(0.0031308);
    let higher = 1.055 * pow(linear, vec3f(1.0/2.4)) - 0.055;
    let lower = linear * 12.92;
    return select(higher, lower, cutoff);
}

// Uncharted 2 tone mapping operator
fn uncharted2_tonemap_partial(x: vec3f) -> vec3f {
    let A = 0.15;  // Shoulder Strength
    let B = 0.50;  // Linear Strength
    let C = 0.10;  // Linear Angle
    let D = 0.20;  // Toe Strength
    let E = 0.02;  // Toe Numerator
    let F = 0.30;  // Toe Denominator
    return ((x*(A*x+C*B)+D*E)/(x*(A*x+B)+D*F))-E/F;
}

fn uncharted2_tonemap(v: vec3f) -> vec3f {
    let exposure_bias = 2.0;
    let curr = uncharted2_tonemap_partial(v * exposure_bias);
    let W = vec3f(11.2);  // Linear White Point Value
    let white_scale = vec3f(1.0) / uncharted2_tonemap_partial(W);
    return curr * white_scale;
}

// Normal mapping - compute perturbed normal from normal map
fn get_normal(worldPos: vec3f, worldNormal: vec3f, uv: vec2f) -> vec3f {
    // Sample normal map
    let normalMapSample = textureSample(normalTexture, texSampler, uv).rgb;
    let tangentNormal = normalMapSample * 2.0 - 1.0;

    // Compute TBN matrix from screen-space derivatives
    let dPdx = dpdx(worldPos);
    let dPdy = dpdy(worldPos);
    let dUVdx = dpdx(vec2f(uv.x, uv.y));
    let dUVdy = dpdy(vec2f(uv.x, uv.y));

    let N = normalize(worldNormal);
    let T = normalize(dPdx * dUVdy.y - dPdy * dUVdx.y);
    let B = normalize(cross(N, T));

    let TBN = mat3x3f(T, B, N);
    return normalize(TBN * tangentNormal);
}

// Fresnel-Schlick approximation
fn fresnel_schlick(cosTheta: f32, F0: vec3f) -> vec3f {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Fresnel-Schlick with roughness for IBL
fn fresnel_schlick_roughness(cosTheta: f32, F0: vec3f, roughness: f32) -> vec3f {
    return F0 + (max(vec3f(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// GGX/Trowbridge-Reitz normal distribution function
fn distribution_ggx(N: vec3f, H: vec3f, roughness: f32) -> f32 {
    let a = roughness * roughness;
    let a2 = a * a;
    let NdotH = max(dot(N, H), 0.0);
    let NdotH2 = NdotH * NdotH;

    let num = a2;
    var denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

    return num / denom;
}

// Smith's geometry function (Schlick-GGX)
fn geometry_schlick_ggx(NdotV: f32, roughness: f32) -> f32 {
    let r = roughness + 1.0;
    let k = (r * r) / 8.0;
    let num = NdotV;
    let denom = NdotV * (1.0 - k) + k;
    return num / denom;
}

fn geometry_smith(N: vec3f, V: vec3f, L: vec3f, roughness: f32) -> f32 {
    let NdotV = max(dot(N, V), 0.0);
    let NdotL = max(dot(N, L), 0.0);
    let ggx2 = geometry_schlick_ggx(NdotV, roughness);
    let ggx1 = geometry_schlick_ggx(NdotL, roughness);
    return ggx1 * ggx2;
}

@fragment
fn fs_main(in: VertexOutput) -> @location(0) vec4f {
    // Sample textures
    let albedoSample = srgb_to_linear(textureSample(albedoTexture, texSampler, in.uv));
    let albedo = albedoSample.rgb * uniforms.baseColorFactor.rgb;

    let mrSample = textureSample(metallicRoughnessTexture, texSampler, in.uv);
    let metallic = mrSample.b * uniforms.materialParams.x;
    let roughness = mrSample.g * uniforms.materialParams.y;

    let ao = textureSample(occlusionTexture, texSampler, in.uv).r;

    let emissiveSample = srgb_to_linear(textureSample(emissiveTexture, texSampler, in.uv));
    let emissive = emissiveSample.rgb * uniforms.emissiveFactor.rgb;

    // Get perturbed normal from normal map
    let N = get_normal(in.worldPos, in.worldNormal, in.uv);
    let V = normalize(uniforms.eyePos.xyz - in.worldPos);

    // Calculate reflectance at normal incidence (F0)
    // Dielectrics use 0.04, metals use albedo
    let F0 = mix(vec3f(0.04), albedo, metallic);

    // Point light
    let lightPos = uniforms.lightPos.xyz;
    let L = normalize(lightPos - in.worldPos);
    let H = normalize(V + L);

    let lightDistance = length(lightPos - in.worldPos);
    let lightRange = uniforms.materialParams.z;
    let attenuation = clamp(1.0 - lightDistance / lightRange, 0.0, 1.0);
    let radiance = uniforms.lightColor.rgb * uniforms.lightColor.w * attenuation * attenuation;

    // Cook-Torrance BRDF
    let NDF = distribution_ggx(N, H, roughness);
    let G = geometry_smith(N, V, L, roughness);
    let F = fresnel_schlick(max(dot(H, V), 0.0), F0);

    let numerator = NDF * G * F;
    let denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    let specular = numerator / denominator;

    // Energy conservation: kS + kD = 1
    let kS = F;
    var kD = vec3f(1.0) - kS;
    kD *= 1.0 - metallic;  // Metals have no diffuse

    let NdotL = max(dot(N, L), 0.0);

    // Outgoing light from point light
    var Lo = (kD * albedo / PI + specular) * radiance * NdotL;

    // IBL ambient lighting
    let NdotV = max(dot(N, V), 0.0);
    let F_ibl = fresnel_schlick_roughness(NdotV, F0, roughness);

    // Diffuse IBL - sample irradiance cubemap
    let kS_ibl = F_ibl;
    var kD_ibl = 1.0 - kS_ibl;
    kD_ibl *= 1.0 - metallic;
    let irradiance = textureSample(irradianceCubemap, iblSampler, N).rgb;
    let diffuse_ibl = irradiance * albedo;

    // Specular IBL - sample prefiltered environment map + BRDF LUT
    let R = reflect(-V, N);
    let MAX_REFLECTION_LOD = 5.0;
    let prefilteredColor = textureSampleLevel(envCubemap, iblSampler, R, roughness * MAX_REFLECTION_LOD).rgb;
    let brdf = textureSample(brdfLut, texSampler, vec2f(NdotV, roughness)).rg;
    let specular_ibl = prefilteredColor * (F_ibl * brdf.x + brdf.y);

    // Combine IBL ambient
    let ambient = (kD_ibl * diffuse_ibl + specular_ibl) * ao;

    var color = ambient + Lo;

    // Add emissive
    color += emissive;

    // Tone mapping
    color = uncharted2_tonemap(color);

    // Gamma correction (linear to sRGB)
    color = linear_to_srgb(color);

    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(shaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("GLTF Model Shader");

        if (!shaderModule_) {
            shaderModule_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);
        }

        // Bind group layout - includes uniform buffer, 5 PBR textures, IBL textures, and samplers
        if (!bindGroupLayout_) {
            WGPUBindGroupLayoutEntry bglEntries[11] = {};

            // Binding 0: Uniform buffer
            bglEntries[0].binding = 0;
            bglEntries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
            bglEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
            bglEntries[0].buffer.minBindingSize = kUniformSize;

            // Binding 1: Albedo texture
            bglEntries[1].binding = 1;
            bglEntries[1].visibility = WGPUShaderStage_Fragment;
            bglEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

            // Binding 2: Metallic-Roughness texture
            bglEntries[2].binding = 2;
            bglEntries[2].visibility = WGPUShaderStage_Fragment;
            bglEntries[2].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[2].texture.viewDimension = WGPUTextureViewDimension_2D;

            // Binding 3: Normal texture
            bglEntries[3].binding = 3;
            bglEntries[3].visibility = WGPUShaderStage_Fragment;
            bglEntries[3].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[3].texture.viewDimension = WGPUTextureViewDimension_2D;

            // Binding 4: Occlusion texture
            bglEntries[4].binding = 4;
            bglEntries[4].visibility = WGPUShaderStage_Fragment;
            bglEntries[4].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[4].texture.viewDimension = WGPUTextureViewDimension_2D;

            // Binding 5: Emissive texture
            bglEntries[5].binding = 5;
            bglEntries[5].visibility = WGPUShaderStage_Fragment;
            bglEntries[5].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[5].texture.viewDimension = WGPUTextureViewDimension_2D;

            // Binding 6: PBR Sampler
            bglEntries[6].binding = 6;
            bglEntries[6].visibility = WGPUShaderStage_Fragment;
            bglEntries[6].sampler.type = WGPUSamplerBindingType_Filtering;

            // Binding 7: Environment cubemap (pre-filtered for specular)
            bglEntries[7].binding = 7;
            bglEntries[7].visibility = WGPUShaderStage_Fragment;
            bglEntries[7].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[7].texture.viewDimension = WGPUTextureViewDimension_Cube;

            // Binding 8: Irradiance cubemap (for diffuse IBL)
            bglEntries[8].binding = 8;
            bglEntries[8].visibility = WGPUShaderStage_Fragment;
            bglEntries[8].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[8].texture.viewDimension = WGPUTextureViewDimension_Cube;

            // Binding 9: BRDF LUT
            bglEntries[9].binding = 9;
            bglEntries[9].visibility = WGPUShaderStage_Fragment;
            bglEntries[9].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[9].texture.viewDimension = WGPUTextureViewDimension_2D;

            // Binding 10: IBL Sampler
            bglEntries[10].binding = 10;
            bglEntries[10].visibility = WGPUShaderStage_Fragment;
            bglEntries[10].sampler.type = WGPUSamplerBindingType_Filtering;

            WGPUBindGroupLayoutDescriptor bglDesc = {};
            bglDesc.entryCount = 11;
            bglDesc.entries = bglEntries;
            bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);
        }

        // Create bind group with all PBR and IBL textures
        if (!bindGroup_ && uniformBuffer_ && albedoTextureView_ && modelSampler_ && envCubemapView_) {
            WGPUBindGroupEntry bgEntries[11] = {};

            bgEntries[0].binding = 0;
            bgEntries[0].buffer = uniformBuffer_;
            bgEntries[0].size = kUniformSize;

            bgEntries[1].binding = 1;
            bgEntries[1].textureView = albedoTextureView_;

            bgEntries[2].binding = 2;
            bgEntries[2].textureView = metallicRoughnessTextureView_;

            bgEntries[3].binding = 3;
            bgEntries[3].textureView = normalTextureView_;

            bgEntries[4].binding = 4;
            bgEntries[4].textureView = occlusionTextureView_;

            bgEntries[5].binding = 5;
            bgEntries[5].textureView = emissiveTextureView_;

            bgEntries[6].binding = 6;
            bgEntries[6].sampler = modelSampler_;

            bgEntries[7].binding = 7;
            bgEntries[7].textureView = envCubemapView_;

            bgEntries[8].binding = 8;
            bgEntries[8].textureView = irradianceCubemapView_;

            bgEntries[9].binding = 9;
            bgEntries[9].textureView = brdfLutView_;

            bgEntries[10].binding = 10;
            bgEntries[10].sampler = iblSampler_;

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = bindGroupLayout_;
            bgDesc.entryCount = 11;
            bgDesc.entries = bgEntries;
            bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
        } else if (!bindGroup_ && uniformBuffer_) {
            // Fallback: no textures loaded, create placeholder textures for PBR
            createPlaceholderTextures();
            // Also create IBL resources
            createIBLResources();
            createSkyboxPipeline();

            WGPUBindGroupEntry bgEntries[11] = {};

            bgEntries[0].binding = 0;
            bgEntries[0].buffer = uniformBuffer_;
            bgEntries[0].size = kUniformSize;

            bgEntries[1].binding = 1;
            bgEntries[1].textureView = albedoTextureView_;

            bgEntries[2].binding = 2;
            bgEntries[2].textureView = metallicRoughnessTextureView_;

            bgEntries[3].binding = 3;
            bgEntries[3].textureView = normalTextureView_;

            bgEntries[4].binding = 4;
            bgEntries[4].textureView = occlusionTextureView_;

            bgEntries[5].binding = 5;
            bgEntries[5].textureView = emissiveTextureView_;

            bgEntries[6].binding = 6;
            bgEntries[6].sampler = modelSampler_;

            // IBL textures
            bgEntries[7].binding = 7;
            bgEntries[7].textureView = envCubemapView_;

            bgEntries[8].binding = 8;
            bgEntries[8].textureView = irradianceCubemapView_;

            bgEntries[9].binding = 9;
            bgEntries[9].textureView = brdfLutView_;

            bgEntries[10].binding = 10;
            bgEntries[10].sampler = iblSampler_;

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = bindGroupLayout_;
            bgDesc.entryCount = 11;
            bgDesc.entries = bgEntries;
            bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
        }

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &bindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Vertex attributes (position, normal, uv)
        WGPUVertexAttribute attrs[3] = {};
        attrs[0].format = WGPUVertexFormat_Float32x3;
        attrs[0].offset = offsetof(Vertex, position);
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x3;
        attrs[1].offset = offsetof(Vertex, normal);
        attrs[1].shaderLocation = 1;
        attrs[2].format = WGPUVertexFormat_Float32x2;
        attrs[2].offset = offsetof(Vertex, uv);
        attrs[2].shaderLocation = 2;

        WGPUVertexBufferLayout vertexLayout = {};
        vertexLayout.arrayStride = sizeof(Vertex);
        vertexLayout.stepMode = WGPUVertexStepMode_Vertex;
        vertexLayout.attributeCount = 3;
        vertexLayout.attributes = attrs;

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = shaderModule_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24Plus;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_True;
        depthStencil.depthCompare = WGPUCompareFunction_Less;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("GLTF Model Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = shaderModule_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.vertex.bufferCount = 1;
        pipelineDesc.vertex.buffers = &vertexLayout;
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.frontFace = WGPUFrontFace_CCW;
        pipelineDesc.primitive.cullMode = WGPUCullMode_Back;
        pipelineDesc.multisample.count = sampleCount_;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;
        pipelineDesc.depthStencil = &depthStencil;

        pipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void createBlitPipeline() {
        WGPUDevice device = ctx_.device();

        const char* blitShaderSource = R"(
@group(0) @binding(0) var blitTexture: texture_2d<f32>;
@group(0) @binding(1) var blitSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var positions = array<vec2f, 6>(
        vec2f(-1.0, -1.0), vec2f(1.0, -1.0), vec2f(1.0, 1.0),
        vec2f(-1.0, -1.0), vec2f(1.0, 1.0), vec2f(-1.0, 1.0)
    );
    var uvs = array<vec2f, 6>(
        vec2f(0.0, 1.0), vec2f(1.0, 1.0), vec2f(1.0, 0.0),
        vec2f(0.0, 1.0), vec2f(1.0, 0.0), vec2f(0.0, 0.0)
    );

    var output: VertexOutput;
    output.position = vec4f(positions[vertexIndex], 0.0, 1.0);
    output.uv = uvs[vertexIndex];
    return output;
}

@fragment
fn fs_main(@location(0) uv: vec2f) -> @location(0) vec4f {
    return textureSample(blitTexture, blitSampler, uv);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(blitShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Blit Shader");
        blitShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entries[2] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Float;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 2;
        bglDesc.entries = entries;
        blitBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &blitBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        WGPUColorTargetState colorTarget = {};
        colorTarget.format = window_->surfaceFormat();
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = blitShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Blit Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = blitShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.multisample.count = 1;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;

        blitPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);

        // Blit bind group
        WGPUBindGroupEntry bgEntries[2] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].textureView = colorTextureView_;

        bgEntries[1].binding = 1;
        bgEntries[1].sampler = sampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = blitBindGroupLayout_;
        bgDesc.entryCount = 2;
        bgDesc.entries = bgEntries;
        blitBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
    }

    void createSkyboxPipeline() {
        if (skyboxPipeline_) return;  // Already created
        if (!envCubemapView_) return;  // Need IBL resources first

        WGPUDevice device = ctx_.device();

        const char* skyboxShaderSource = R"(
struct Uniforms {
    invViewProj: mat4x4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var envMap: texture_cube<f32>;
@group(0) @binding(2) var envSampler: sampler;

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) localPos: vec3f,
}

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    // Fullscreen triangle
    var positions = array<vec2f, 3>(
        vec2f(-1.0, -1.0),
        vec2f(3.0, -1.0),
        vec2f(-1.0, 3.0)
    );

    var output: VertexOutput;
    let pos = positions[vertexIndex];
    output.position = vec4f(pos, 0.9999, 1.0);  // At far plane

    // Compute world direction from clip space
    let clipPos = vec4f(pos, 1.0, 1.0);
    let worldPos = uniforms.invViewProj * clipPos;
    output.localPos = worldPos.xyz;

    return output;
}

// Uncharted 2 tone mapping
fn uncharted2_partial(x: vec3f) -> vec3f {
    let A = 0.15; let B = 0.50; let C = 0.10;
    let D = 0.20; let E = 0.02; let F = 0.30;
    return ((x*(A*x+C*B)+D*E)/(x*(A*x+B)+D*F))-E/F;
}

fn tonemap(v: vec3f) -> vec3f {
    let curr = uncharted2_partial(v * 2.0);
    let white_scale = vec3f(1.0) / uncharted2_partial(vec3f(11.2));
    return curr * white_scale;
}

fn linear_to_srgb(linear: vec3f) -> vec3f {
    let cutoff = linear < vec3f(0.0031308);
    let higher = 1.055 * pow(linear, vec3f(1.0/2.4)) - 0.055;
    let lower = linear * 12.92;
    return select(higher, lower, cutoff);
}

@fragment
fn fs_main(@location(0) localPos: vec3f) -> @location(0) vec4f {
    let dir = normalize(localPos);
    var color = textureSample(envMap, envSampler, dir).rgb;

    // Tone mapping and gamma correction
    color = tonemap(color);
    color = linear_to_srgb(color);

    return vec4f(color, 1.0);
}
)";

        WGPUShaderSourceWGSL wgslSource = {};
        wgslSource.chain.sType = WGPUSType_ShaderSourceWGSL;
        wgslSource.code = toStringView(skyboxShaderSource);

        WGPUShaderModuleDescriptor shaderDesc = {};
        shaderDesc.nextInChain = &wgslSource.chain;
        shaderDesc.label = toStringView("Skybox Shader");
        skyboxShader_ = wgpuDeviceCreateShaderModule(device, &shaderDesc);

        // Uniform buffer for inverse view-projection matrix
        WGPUBufferDescriptor bufDesc = {};
        bufDesc.size = 64;  // mat4x4
        bufDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        skyboxUniformBuffer_ = wgpuDeviceCreateBuffer(device, &bufDesc);

        // Bind group layout
        WGPUBindGroupLayoutEntry entries[3] = {};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Vertex;
        entries[0].buffer.type = WGPUBufferBindingType_Uniform;
        entries[0].buffer.minBindingSize = 64;

        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_Float;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_Cube;

        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].sampler.type = WGPUSamplerBindingType_Filtering;

        WGPUBindGroupLayoutDescriptor bglDesc = {};
        bglDesc.entryCount = 3;
        bglDesc.entries = entries;
        skyboxBindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);

        // Bind group
        WGPUBindGroupEntry bgEntries[3] = {};
        bgEntries[0].binding = 0;
        bgEntries[0].buffer = skyboxUniformBuffer_;
        bgEntries[0].size = 64;

        bgEntries[1].binding = 1;
        bgEntries[1].textureView = envCubemapView_;

        bgEntries[2].binding = 2;
        bgEntries[2].sampler = iblSampler_;

        WGPUBindGroupDescriptor bgDesc = {};
        bgDesc.layout = skyboxBindGroupLayout_;
        bgDesc.entryCount = 3;
        bgDesc.entries = bgEntries;
        skyboxBindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);

        // Pipeline layout
        WGPUPipelineLayoutDescriptor plDesc = {};
        plDesc.bindGroupLayoutCount = 1;
        plDesc.bindGroupLayouts = &skyboxBindGroupLayout_;
        WGPUPipelineLayout pipelineLayout = wgpuDeviceCreatePipelineLayout(device, &plDesc);

        // Pipeline
        WGPUColorTargetState colorTarget = {};
        colorTarget.format = WGPUTextureFormat_BGRA8Unorm;
        colorTarget.writeMask = WGPUColorWriteMask_All;

        WGPUFragmentState fragmentState = {};
        fragmentState.module = skyboxShader_;
        fragmentState.entryPoint = toStringView("fs_main");
        fragmentState.targetCount = 1;
        fragmentState.targets = &colorTarget;

        WGPUDepthStencilState depthStencil = {};
        depthStencil.format = WGPUTextureFormat_Depth24Plus;
        depthStencil.depthWriteEnabled = WGPUOptionalBool_False;  // Don't write depth
        depthStencil.depthCompare = WGPUCompareFunction_LessEqual;  // Draw at far plane

        WGPURenderPipelineDescriptor pipelineDesc = {};
        pipelineDesc.label = toStringView("Skybox Pipeline");
        pipelineDesc.layout = pipelineLayout;
        pipelineDesc.vertex.module = skyboxShader_;
        pipelineDesc.vertex.entryPoint = toStringView("vs_main");
        pipelineDesc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pipelineDesc.primitive.cullMode = WGPUCullMode_None;
        pipelineDesc.multisample.count = sampleCount_;
        pipelineDesc.multisample.mask = ~0u;
        pipelineDesc.fragment = &fragmentState;
        pipelineDesc.depthStencil = &depthStencil;

        skyboxPipeline_ = wgpuDeviceCreateRenderPipeline(device, &pipelineDesc);
        wgpuPipelineLayoutRelease(pipelineLayout);
    }

    void renderSkybox(WGPURenderPassEncoder encoder) {
        if (!showSkybox_ || !skyboxPipeline_) return;

        // Update inverse view-projection matrix
        float aspect = static_cast<float>(textureWidth_) / static_cast<float>(textureHeight_);
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);
        glm::mat4 view = orbitControls_.getViewMatrix();

        // Remove translation from view matrix for skybox
        glm::mat4 viewNoTranslate = glm::mat4(glm::mat3(view));
        glm::mat4 viewProj = proj * viewNoTranslate;
        glm::mat4 invViewProj = glm::inverse(viewProj);

        wgpuQueueWriteBuffer(ctx_.queue(), skyboxUniformBuffer_, 0,
            glm::value_ptr(invViewProj), 64);

        wgpuRenderPassEncoderSetPipeline(encoder, skyboxPipeline_);
        wgpuRenderPassEncoderSetBindGroup(encoder, 0, skyboxBindGroup_, 0, nullptr);
        wgpuRenderPassEncoderDraw(encoder, 3, 1, 0, 0);  // Fullscreen triangle
    }
};
