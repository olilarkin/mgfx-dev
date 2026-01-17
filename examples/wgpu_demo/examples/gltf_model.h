#pragma once

#include "../example.h"
#include "../orbit_controls.h"
#include <cgltf.h>
#include <imgui.h>
#include <cmath>
#include <cstring>
#include <vector>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include "../stb_image.h"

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

        loadModel();
        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
    }

    ~GltfModelExample() override {
        releaseBlitResources();
        releaseOffscreenResources();
        releaseModelResources();
        if (bindGroup_) wgpuBindGroupRelease(bindGroup_);
        if (bindGroupLayout_) wgpuBindGroupLayoutRelease(bindGroupLayout_);
        if (uniformBuffer_) wgpuBufferRelease(uniformBuffer_);
        if (pipeline_) wgpuRenderPipelineRelease(pipeline_);
        if (shaderModule_) wgpuShaderModuleRelease(shaderModule_);
    }

    const char* name() const override { return "GLTF Model"; }

    const char* description() const override {
        return "GLTF/GLB model loading and rendering:\n"
               "- Uses cgltf for parsing\n"
               "- Extracts mesh geometry\n"
               "- Basic diffuse lighting\n"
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
        ImGui::ColorEdit3("Light Color", lightColor_);
        ImGui::SliderFloat3("Light Dir", lightDir_, -1.0f, 1.0f);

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

    // Texture resources
    WGPUTexture albedoTexture_ = nullptr;
    WGPUTextureView albedoTextureView_ = nullptr;
    WGPUSampler modelSampler_ = nullptr;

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

    // Settings
    float lightColor_[3] = {1.0f, 0.95f, 0.9f};
    float lightDir_[3] = {0.5f, 1.0f, 0.3f};

    uint32_t sampleCount_ = 4;
    uint32_t pendingSampleCount_ = 4;
    uint32_t textureWidth_ = 0;
    uint32_t textureHeight_ = 0;

    // Uniform data layout: mat4 mvp, mat4 model, vec4 lightDir, vec4 lightColor
    static constexpr size_t kUniformSize = 64 + 64 + 16 + 16;

    struct Vertex {
        float position[3];
        float normal[3];
        float uv[2];
    };

    void releaseModelResources() {
        if (vertexBuffer_) { wgpuBufferRelease(vertexBuffer_); vertexBuffer_ = nullptr; }
        if (indexBuffer_) { wgpuBufferRelease(indexBuffer_); indexBuffer_ = nullptr; }
        if (albedoTextureView_) { wgpuTextureViewRelease(albedoTextureView_); albedoTextureView_ = nullptr; }
        if (albedoTexture_) { wgpuTextureRelease(albedoTexture_); albedoTexture_ = nullptr; }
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

    void recreateForMSAA() {
        releaseBlitResources();
        releaseOffscreenResources();
        if (pipeline_) { wgpuRenderPipelineRelease(pipeline_); pipeline_ = nullptr; }

        createOffscreenResources();
        createPipeline();
        createBlitPipeline();
    }

    void loadModel() {
        cgltf_options options = {};
        cgltf_data* data = nullptr;
        cgltf_result result;
        bool fromFile = false;

        // Try to load DamagedHelmet from resources directory
        const char* modelPath = "examples/wgpu_demo/resources/DamagedHelmet/DamagedHelmet.gltf";
        modelDir_ = "examples/wgpu_demo/resources/DamagedHelmet/";
        result = cgltf_parse_file(&options, modelPath, &data);

        if (result == cgltf_result_success) {
            // Load external buffers (.bin file)
            result = cgltf_load_buffers(&options, data, modelPath);
            if (result == cgltf_result_success) {
                modelName_ = "DamagedHelmet.gltf";
                fromFile = true;
                hasTextures_ = true;
            } else {
                cgltf_free(data);
                data = nullptr;
            }
        }

        // Fall back to embedded Box.glb if file loading failed
        if (!fromFile) {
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

    void loadTextures() {
        WGPUDevice device = ctx_.device();

        // Load albedo texture
        std::string albedoPath = modelDir_ + "Default_albedo.jpg";
        int width, height, channels;
        unsigned char* data = stbi_load(albedoPath.c_str(), &width, &height, &channels, 4);

        if (!data) {
            hasTextures_ = false;
            return;
        }

        // Create texture
        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        albedoTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Upload texture data
        WGPUTexelCopyTextureInfo destTexture = {};
        destTexture.texture = albedoTexture_;

        WGPUTexelCopyBufferLayout dataLayout = {};
        dataLayout.bytesPerRow = static_cast<uint32_t>(width * 4);
        dataLayout.rowsPerImage = static_cast<uint32_t>(height);

        WGPUExtent3D writeSize = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
        wgpuQueueWriteTexture(ctx_.queue(), &destTexture, data, width * height * 4, &dataLayout, &writeSize);

        stbi_image_free(data);

        // Create texture view
        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        albedoTextureView_ = wgpuTextureCreateView(albedoTexture_, &viewDesc);

        // Create sampler
        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Linear;
        samplerDesc.minFilter = WGPUFilterMode_Linear;
        samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
        samplerDesc.maxAnisotropy = 1;
        modelSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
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

        // Normalize light direction
        glm::vec3 lightDirNorm = glm::normalize(glm::vec3(lightDir_[0], lightDir_[1], lightDir_[2]));

        // Pack uniforms
        struct {
            glm::mat4 mvp;
            glm::mat4 model;
            glm::vec4 lightDir;
            glm::vec4 lightColor;
        } uniforms;

        uniforms.mvp = mvp;
        uniforms.model = model;
        uniforms.lightDir = glm::vec4(lightDirNorm, 0.0f);
        uniforms.lightColor = glm::vec4(lightColor_[0], lightColor_[1], lightColor_[2], 1.0f);

        wgpuQueueWriteBuffer(ctx_.queue(), uniformBuffer_, 0, &uniforms, sizeof(uniforms));
    }

    void renderOffscreen() {
        if (!vertexBuffer_ || !indexBuffer_) return;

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

        wgpuRenderPassEncoderSetPipeline(pass, pipeline_);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, bindGroup_, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer_, 0, vertexCount_ * sizeof(Vertex));
        wgpuRenderPassEncoderSetIndexBuffer(pass, indexBuffer_, WGPUIndexFormat_Uint32, 0, indexCount_ * sizeof(uint32_t));
        wgpuRenderPassEncoderDrawIndexed(pass, static_cast<uint32_t>(indexCount_), 1, 0, 0, 0);

        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);

        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
        wgpuCommandEncoderRelease(encoder);

        wgpuQueueSubmit(ctx_.queue(), 1, &cmd);
        wgpuCommandBufferRelease(cmd);
    }

    void createPlaceholderTexture() {
        // Create a 1x1 white texture for models without textures
        WGPUDevice device = ctx_.device();

        WGPUTextureDescriptor texDesc = {};
        texDesc.size = {1, 1, 1};
        texDesc.mipLevelCount = 1;
        texDesc.sampleCount = 1;
        texDesc.dimension = WGPUTextureDimension_2D;
        texDesc.format = WGPUTextureFormat_RGBA8Unorm;
        texDesc.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
        albedoTexture_ = wgpuDeviceCreateTexture(device, &texDesc);

        // Upload white pixel
        uint8_t white[4] = {180, 180, 180, 255};  // Light gray
        WGPUTexelCopyTextureInfo destTexture = {};
        destTexture.texture = albedoTexture_;

        WGPUTexelCopyBufferLayout dataLayout = {};
        dataLayout.bytesPerRow = 4;
        dataLayout.rowsPerImage = 1;

        WGPUExtent3D writeSize = {1, 1, 1};
        wgpuQueueWriteTexture(ctx_.queue(), &destTexture, white, 4, &dataLayout, &writeSize);

        WGPUTextureViewDescriptor viewDesc = {};
        viewDesc.format = WGPUTextureFormat_RGBA8Unorm;
        viewDesc.dimension = WGPUTextureViewDimension_2D;
        viewDesc.mipLevelCount = 1;
        viewDesc.arrayLayerCount = 1;
        albedoTextureView_ = wgpuTextureCreateView(albedoTexture_, &viewDesc);

        WGPUSamplerDescriptor samplerDesc = {};
        samplerDesc.addressModeU = WGPUAddressMode_Repeat;
        samplerDesc.addressModeV = WGPUAddressMode_Repeat;
        samplerDesc.magFilter = WGPUFilterMode_Nearest;
        samplerDesc.minFilter = WGPUFilterMode_Nearest;
        samplerDesc.maxAnisotropy = 1;
        modelSampler_ = wgpuDeviceCreateSampler(device, &samplerDesc);
    }

    void createPipeline() {
        WGPUDevice device = ctx_.device();

        const char* shaderSource = R"(
struct Uniforms {
    mvp: mat4x4f,
    model: mat4x4f,
    lightDir: vec4f,
    lightColor: vec4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;
@group(0) @binding(1) var albedoTexture: texture_2d<f32>;
@group(0) @binding(2) var albedoSampler: sampler;

struct VertexInput {
    @location(0) position: vec3f,
    @location(1) normal: vec3f,
    @location(2) uv: vec2f,
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) worldNormal: vec3f,
    @location(1) uv: vec2f,
}

@vertex
fn vs_main(in: VertexInput) -> VertexOutput {
    var output: VertexOutput;
    output.position = uniforms.mvp * vec4f(in.position, 1.0);
    // Transform normal by model matrix (simplified - assumes uniform scaling)
    output.worldNormal = (uniforms.model * vec4f(in.normal, 0.0)).xyz;
    output.uv = in.uv;
    return output;
}

@fragment
fn fs_main(@location(0) worldNormal: vec3f, @location(1) uv: vec2f) -> @location(0) vec4f {
    let normal = normalize(worldNormal);
    let lightDir = normalize(uniforms.lightDir.xyz);

    // Ambient
    let ambient = 0.3;

    // Diffuse (Lambert)
    let ndotl = max(dot(normal, lightDir), 0.0);
    let diffuse = ndotl * 0.7;

    // Sample albedo texture
    let albedo = textureSample(albedoTexture, albedoSampler, uv).rgb;

    let finalColor = albedo * (ambient + diffuse) * uniforms.lightColor.rgb;
    return vec4f(finalColor, 1.0);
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

        // Bind group layout - includes uniform buffer, texture, and sampler
        if (!bindGroupLayout_) {
            WGPUBindGroupLayoutEntry bglEntries[3] = {};

            // Uniform buffer
            bglEntries[0].binding = 0;
            bglEntries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
            bglEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
            bglEntries[0].buffer.minBindingSize = kUniformSize;

            // Albedo texture
            bglEntries[1].binding = 1;
            bglEntries[1].visibility = WGPUShaderStage_Fragment;
            bglEntries[1].texture.sampleType = WGPUTextureSampleType_Float;
            bglEntries[1].texture.viewDimension = WGPUTextureViewDimension_2D;

            // Sampler
            bglEntries[2].binding = 2;
            bglEntries[2].visibility = WGPUShaderStage_Fragment;
            bglEntries[2].sampler.type = WGPUSamplerBindingType_Filtering;

            WGPUBindGroupLayoutDescriptor bglDesc = {};
            bglDesc.entryCount = 3;
            bglDesc.entries = bglEntries;
            bindGroupLayout_ = wgpuDeviceCreateBindGroupLayout(device, &bglDesc);
        }

        // Create bind group
        if (!bindGroup_ && uniformBuffer_ && albedoTextureView_ && modelSampler_) {
            WGPUBindGroupEntry bgEntries[3] = {};

            bgEntries[0].binding = 0;
            bgEntries[0].buffer = uniformBuffer_;
            bgEntries[0].size = kUniformSize;

            bgEntries[1].binding = 1;
            bgEntries[1].textureView = albedoTextureView_;

            bgEntries[2].binding = 2;
            bgEntries[2].sampler = modelSampler_;

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = bindGroupLayout_;
            bgDesc.entryCount = 3;
            bgDesc.entries = bgEntries;
            bindGroup_ = wgpuDeviceCreateBindGroup(device, &bgDesc);
        } else if (!bindGroup_ && uniformBuffer_) {
            // Fallback: no textures, create placeholder white texture
            createPlaceholderTexture();

            WGPUBindGroupEntry bgEntries[3] = {};

            bgEntries[0].binding = 0;
            bgEntries[0].buffer = uniformBuffer_;
            bgEntries[0].size = kUniformSize;

            bgEntries[1].binding = 1;
            bgEntries[1].textureView = albedoTextureView_;

            bgEntries[2].binding = 2;
            bgEntries[2].sampler = modelSampler_;

            WGPUBindGroupDescriptor bgDesc = {};
            bgDesc.layout = bindGroupLayout_;
            bgDesc.entryCount = 3;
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
};
