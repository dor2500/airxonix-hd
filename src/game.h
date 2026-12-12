// Addresses and structures of AirXonix 1.37 (program.exe, image base 0x400000).
#pragma once
#include <windows.h>
#include <stdint.h>
#define G(T, a) (*(T*)(a))
#define GA(T, a) ((T*)(a))

struct OutVert { float x, y, z, u, v, light; };                 // 24 bytes, light-baked vertex
struct MeshVert { float x, y, z, nx, ny, nz, u, v; };           // 32 bytes
struct MeshHdr { uint32_t n; MeshVert* base; MeshVert* tmp; uint32_t* outBlock; uint32_t* faces; };
struct TLVert { float x, y, z, rhw; uint32_t diff, spec; float u, v; };

namespace gm {
  static const uint32_t W = 0x449bd8, H = 0x449ccc, HWND_ = 0x44a444, HINST = 0x44a440;
  static const uint32_t ACTIVE = 0x44a448, REACT = 0x44a44c, KEYS = 0x44a31c;
  static const uint32_t FADE = 0x534c20, COL = 0x534c7c;
  static const uint32_t CAMPOS = 0x534c5c, CAMMAT = 0x534c38;
  static const uint32_t LDIR = 0x536d48, LAMB = 0x536d58;
  static const uint32_t MAP = 0x57de3c;
}
