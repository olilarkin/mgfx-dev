// cgltf implementation file
// This file contains the cgltf implementation. It should only be included once.

#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#pragma warning(push)
#pragma warning(disable: 4996)  // Suppress deprecation warnings
#endif

#ifdef __clang__
#pragma clang diagnostic push
// clang on Windows defines _MSC_VER, so cgltf uses the MSVC-only __int64
#pragma clang diagnostic ignored "-Wlanguage-extension-token"
#endif

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

#ifdef __clang__
#pragma clang diagnostic pop
#endif

#ifdef _MSC_VER
#pragma warning(pop)
#endif
