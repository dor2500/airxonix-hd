// Direct3D 11 renderer that replaces the game's original DirectX 7 output.
#include "render.h"
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wincodec.h>
#include <math.h>
#include <string.h>
#include <algorithm>
#include <future>
#include <map>
#include <unordered_map>
#pragma comment(lib, "d3d11")
#pragma comment(lib, "dxgi")
#pragma comment(lib, "d3dcompiler")
#pragma comment(lib, "ole32")
#pragma comment(lib, "windowscodecs")
extern const char* kShaderSrc;
typedef unsigned char u8;
typedef ID3D11ShaderResourceView SRV;
#define REL(x) do { if (x) { (x)->Release(); (x) = 0; } } while (0)
#define HR(x) do { HRESULT h_ = (x); if (FAILED(h_)) logf("D3D error %08x at %s:%d", (unsigned)h_, __FILE__, __LINE__); } while (0)

static ID3D11Device* D;
static ID3D11DeviceContext* C;
static IDXGISwapChain1* SC;
static int RW, RH;
static int MS = 4, lite = 0; static bool away = false; static const float kScale[] = {1, .75f, .8f, .65f, .6f}; static bool soft = false; static bool cheap() { return lite >= 2; }      // lite: how far the picture was lightened for a slow PC
static int fullW, fullH;      // RH is smaller while the overview on the second screen is drawn
static HWND wnd1;

struct RT { ID3D11Texture2D* t = 0; ID3D11RenderTargetView* r = 0; SRV* s = 0; ID3D11DepthStencilView* d = 0; int w = 0, h = 0; };
static RT rtBack, rtMS, rtHDR, rtDepthMS, rtDepth, rtAO, rtAO2, rtShadow, rtRefl, rtReflD, bloom[7], rtEye[2];
static ID3D11Texture2D* cubeT;
static SRV* cubeS;
static ID3D11Buffer *cbF, *cbO, *cbC, *vbDyn;
static UINT vbCap = 0;
static ID3D11InputLayout* IL;
static std::map<std::string, ID3D11VertexShader*> VS;
static std::map<std::string, ID3D11PixelShader*> PS;
static ID3D11SamplerState *sAniso, *sLin, *sCmp, *sWrap, *sWrapL;
static ID3D11RasterizerState *rsNo, *rsShadow;
static ID3D11DepthStencilState *dsZ, *dsTest, *dsAlways, *dsOff;
static ID3D11BlendState *bsOff, *bsAdd, *bsAlpha;

static Tex atlAlb[4], atlNrm[4], texWhite, texFlat;
static std::string atlName[3];

struct GpuMesh { ID3D11Buffer* vb = 0; UINT n = 0; uint32_t stamp = 0; };
static std::unordered_map<MeshHdr*, GpuMesh> gmesh;
static std::vector<GpuMesh> ownMesh;

enum { C_MESH, C_VTX, C_SPR, C_2D, C_TEXT };
struct Cmd {
  int type, z, blend, atlas, lit;
  float col[3], baked;
  GpuMesh* m; UINT v0, n; M34 w; SRV* tex; bool cast; float mat[4];
};
// The game switches camera and light inside a frame; every switch starts a new view.
struct View { float cam[3], m[9], f, cam0[3], m0[9], f0, sun[3], amb; int first, last; bool floor; };
static std::vector<View> views;
static bool zCleared = false;
static std::vector<Cmd> cmds;
static std::vector<Vtx> dyn;
bool R_inLevel = false; float R_levelMsg = 0;
static bool v0(float u, float v, float a, float b, float c, float d) { return u > a-.004f && u < c-.004f && v > b-.004f && v < d-.004f; }
// the flying "Level 1" of the game (word and digits) is replaced by a translated one
static bool levelSign(float u, float v, float bright) { if (!v0(u, v, .5f, .125f, .75f, .22f) && !v0(u, v, .25f, 0, 1, .094f)) return false; R_levelMsg = std::max(R_levelMsg, bright); return true; }
static int curTex = 0, curZ = 1, curBlend = 0, dumpN = 0;
static LARGE_INTEGER qf, q0;
float R_Time() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return (float)((q.QuadPart - q0.QuadPart) / (double)qf.QuadPart); }
M34 M34::id() { M34 r; memset(&r, 0, sizeof r); r.m[0] = r.m[4] = r.m[8] = 1; return r; }
bool R_Soft() { return soft; }
int R_W() { return RW; }
int R_H() { return RH; }

// ---------------------------------------------------------------- device helpers
static RT mkRT(int w, int h, DXGI_FORMAT f, int ms = 1, bool depth = false, int mips = 1) {
  RT r; r.w = w; r.h = h;
  D3D11_TEXTURE2D_DESC d = {};
  d.Width = w; d.Height = h; d.MipLevels = mips; d.ArraySize = 1; d.SampleDesc.Count = ms; d.Usage = D3D11_USAGE_DEFAULT;
  d.Format = depth ? DXGI_FORMAT_R32_TYPELESS : f;
  d.BindFlags = (depth ? D3D11_BIND_DEPTH_STENCIL : D3D11_BIND_RENDER_TARGET) | D3D11_BIND_SHADER_RESOURCE;
  if (mips != 1) d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
  HR(D->CreateTexture2D(&d, 0, &r.t));
  if (!r.t) return r;
  D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
  sv.Format = depth ? DXGI_FORMAT_R32_FLOAT : f;
  sv.ViewDimension = ms > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
  if (ms <= 1) sv.Texture2D.MipLevels = (UINT)-1;
  HR(D->CreateShaderResourceView(r.t, &sv, &r.s));
  if (depth) {
    D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
    dv.Format = DXGI_FORMAT_D32_FLOAT;
    dv.ViewDimension = ms > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
    HR(D->CreateDepthStencilView(r.t, &dv, &r.d));
  } else HR(D->CreateRenderTargetView(r.t, 0, &r.r));
  return r;
}
static void mkTargets(int W, int H) {      // everything that is drawn at screen size
  const int ms = MS; const DXGI_FORMAT hdr = DXGI_FORMAT_R16G16B16A16_FLOAT;
  rtMS = mkRT(W, H, soft ? DXGI_FORMAT_R11G11B10_FLOAT : hdr, ms); rtHDR = ms > 1 ? mkRT(W, H, hdr) : rtMS; rtDepthMS = mkRT(W, H, hdr, ms, true);
  rtDepth = mkRT(W/2, H/2, DXGI_FORMAT_R32_FLOAT); rtAO = mkRT(W/2, H/2, DXGI_FORMAT_R8_UNORM); rtAO2 = mkRT(W/2, H/2, DXGI_FORMAT_R8_UNORM);
  rtRefl = mkRT(W/2, H/2, hdr, 1, false, 5); rtReflD = mkRT(W/2, H/2, hdr, 1, true);
  for (int i = 0, bw = W/2, bh = H/2; i < 7; i++, bw /= 2, bh /= 2) bloom[i] = mkRT(std::max(bw, 2), std::max(bh, 2), DXGI_FORMAT_R11G11B10_FLOAT);
}
static void freeRT(RT& r) { REL(r.t); REL(r.s); REL(r.r); REL(r.d); r = RT(); }
static void mkLite() {      // (re)creates the targets for the current step; goes on to the next step if the card has no room for them
  for (;; lite++) {
    C->OMSetRenderTargets(0, 0, 0); SRV* n[8] = {}; C->PSSetShaderResources(0, 8, n);
    if (rtHDR.t == rtMS.t) rtHDR = RT(); for (RT* r : {&rtMS, &rtHDR, &rtDepthMS, &rtDepth, &rtAO, &rtAO2, &rtRefl, &rtReflD, &rtShadow}) freeRT(*r); for (RT& r : bloom) freeRT(r); C->Flush();
    MS = lite ? 1 : g_set.msaa; int sm = g_set.quality >= 2 && !lite ? 4096 : cheap() ? 1024 : 2048; rtShadow = mkRT(sm, sm, DXGI_FORMAT_R16G16B16A16_FLOAT, 1, true);
    mkTargets((int)(fullW*kScale[lite]) & ~1, (int)(fullH*kScale[lite]) & ~1);
    if ((rtMS.r && rtHDR.r && rtHDR.s && rtDepthMS.d && rtShadow.d && rtRefl.r && bloom[6].r) || lite >= 4) return; logf("not enough graphics memory, step %d", lite+1);
  }
}
static ID3D11Buffer* mkCB(int sz) {
  D3D11_BUFFER_DESC b = {(UINT)sz, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE};
  ID3D11Buffer* r = 0; HR(D->CreateBuffer(&b, 0, &r)); return r;
}
static void upCB(ID3D11Buffer* b, const void* p, int sz) {
  D3D11_MAPPED_SUBRESOURCE m;
  if (SUCCEEDED(C->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, p, sz); C->Unmap(b, 0); }
}
static ID3DBlob* compile(const char* fn, const char* tgt) {
  ID3DBlob *b = 0, *e = 0; std::string n = fn; const bool l = n.back() == 'L'; if (l) n.pop_back(); const D3D_SHADER_MACRO lm[] = {{"LITE", "1"}, {0, 0}};      // psMeshL = psMesh, light version
  HRESULT h = D3DCompile(kShaderSrc, strlen(kShaderSrc), "hd.hlsl", l ? lm : 0, 0, n.c_str(), tgt, D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_IEEE_STRICTNESS, 0, &b, &e);
  if (FAILED(h)) logf("shader %s: %s", fn, e ? (char*)e->GetBufferPointer() : "?");
  REL(e); return b;
}
static std::map<std::string, std::future<ID3DBlob*>> early;      // all shaders are compiled at the same time, the start was black for a while on slow PCs
static ID3DBlob* comp(const char* fn, const char* tgt) { auto i = early.find(fn); if (i == early.end()) return compile(fn, tgt); ID3DBlob* r = i->second.get(); early.erase(i); return r; }
static void mkVS(const char* fn) {
  ID3DBlob* b = comp(fn, "vs_5_0"); if (!b) return;
  ID3D11VertexShader* s = 0; HR(D->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &s)); VS[fn] = s;
  if (!IL && !strcmp(fn, "vsMesh")) {
    D3D11_INPUT_ELEMENT_DESC e[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0}, {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12},
                                    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24}, {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32}};
    HR(D->CreateInputLayout(e, 4, b->GetBufferPointer(), b->GetBufferSize(), &IL));
  }
  b->Release();
}
static void mkPS(const char* fn) {
  ID3DBlob* b = comp(fn, "ps_5_0"); if (!b) return;
  ID3D11PixelShader* s = 0; HR(D->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &s)); PS[fn] = s; b->Release();
}

// ---------------------------------------------------------------- images
static IWICImagingFactory* wic;
static bool wicInit() {
  if (!wic) { CoInitializeEx(0, COINIT_MULTITHREADED); CoCreateInstance(CLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)); }
  return wic != 0;
}
bool loadImg(const std::wstring& f, Img& o) {
  if (!wicInit()) return false;
  IWICBitmapDecoder* d = 0;
  if (FAILED(wic->CreateDecoderFromFilename(f.c_str(), 0, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d))) return false;
  IWICBitmapFrameDecode* fr = 0; IWICFormatConverter* c = 0; UINT w = 0, h = 0;
  d->GetFrame(0, &fr); wic->CreateFormatConverter(&c);
  c->Initialize(fr, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, 0, 0, WICBitmapPaletteTypeCustom);
  c->GetSize(&w, &h); o.w = w; o.h = h; o.p.resize(w * h);
  bool ok = w && SUCCEEDED(c->CopyPixels(0, w * 4, w * h * 4, (BYTE*)o.p.data()));
  REL(c); REL(fr); REL(d); return ok;
}
static uint32_t rgba(int r, int g, int b, int a = 255) {
  auto k = [](int v) { return (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v); };
  return k(r) | k(g) << 8 | k(b) << 16 | k(a) << 24;
}
static float cubic(float x) { x = fabsf(x); return x < 1 ? 1.5f*x*x*x - 2.5f*x*x + 1 : x < 2 ? -.5f*x*x*x + 2.5f*x*x - 4*x + 2 : 0; }
static Img resize(const Img& s, int W, int H, bool wrap, bool nearest) {
  Img o; o.w = W; o.h = H; o.p.resize(W * H);
  if (s.w == W && s.h == H) { o.p = s.p; return o; }
  if (nearest) { for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) o.p[y*W + x] = s.p[(y*s.h/H)*s.w + x*s.w/W]; return o; }
  if (W < s.w) {   // box filter
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      int x0 = x*s.w/W, x1 = std::max(x0+1, (x+1)*s.w/W), y0 = y*s.h/H, y1 = std::max(y0+1, (y+1)*s.h/H), c[4] = {}, n = 0;
      for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) { uint32_t q = s.p[j*s.w + i]; for (int k = 0; k < 4; k++) c[k] += (q >> (8*k)) & 255; n++; }
      o.p[y*W + x] = rgba(c[0]/n, c[1]/n, c[2]/n, c[3]/n);
    }
    return o;
  }
  std::vector<float> t(W * s.h * 3);
  auto ix = [&](int i, int n) { return wrap ? ((i % n) + n) % n : std::min(std::max(i, 0), n-1); };
  for (int y = 0; y < s.h; y++) for (int x = 0; x < W; x++) {
    float f = (x+.5f)*s.w/W - .5f; int b = (int)floorf(f);
    for (int k = -1; k < 3; k++) { float w = cubic(f-(b+k)); uint32_t q = s.p[y*s.w + ix(b+k, s.w)]; for (int c = 0; c < 3; c++) t[(y*W+x)*3+c] += w*((q >> (8*c)) & 255); }
  }
  for (int y = 0; y < H; y++) {
    float f = (y+.5f)*s.h/H - .5f; int b = (int)floorf(f); float w[4]; int r[4];
    for (int k = 0; k < 4; k++) { w[k] = cubic(f-(b+k-1)); r[k] = ix(b+k-1, s.h); }
    for (int x = 0; x < W; x++) { float c[3] = {}; for (int k = 0; k < 4; k++) for (int j = 0; j < 3; j++) c[j] += w[k]*t[(r[k]*W+x)*3+j]; o.p[y*W+x] = rgba((int)(c[0]+.5f), (int)(c[1]+.5f), (int)(c[2]+.5f)); }
  }
  return o;
}
Tex mkTex(const Img& i, int mips) {
  Tex t; t.w = i.w; t.h = i.h;
  D3D11_TEXTURE2D_DESC d = {};
  d.Width = i.w; d.Height = i.h; d.MipLevels = mips; d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
  d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  if (mips != 1) d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
  ID3D11Texture2D* x = 0; HR(D->CreateTexture2D(&d, 0, &x)); if (!x) return t;
  C->UpdateSubresource(x, 0, 0, i.p.data(), i.w*4, 0); HR(D->CreateShaderResourceView(x, 0, &t.s));
  if (mips != 1) C->GenerateMips(t.s);
  x->Release(); return t;
}
static Img normalFrom(const Img& a, float s) {
  Img o; o.w = a.w; o.h = a.h; o.p.resize(a.p.size());
  std::vector<float> L(a.p.size());
  for (size_t i = 0; i < L.size(); i++) { uint32_t q = a.p[i]; L[i] = ((q & 255)*.3f + ((q >> 8) & 255)*.59f + ((q >> 16) & 255)*.11f)/255; }
  auto g = [&](int x, int y) { return L[((y + a.h) % a.h)*a.w + (x + a.w) % a.w]; };
  for (int y = 0; y < a.h; y++) for (int x = 0; x < a.w; x++) {
    float dx = (g(x+1,y)-g(x-1,y))*.7f + (g(x+3,y)-g(x-3,y))*.3f, dy = (g(x,y+1)-g(x,y-1))*.7f + (g(x,y+3)-g(x,y-3))*.3f;
    float nx = -dx*s, ny = -dy*s, l = 1/sqrtf(nx*nx + ny*ny + 1);
    o.p[y*a.w + x] = rgba((int)((nx*l*.5f+.5f)*255), (int)((ny*l*.5f+.5f)*255), (int)((l*.5f+.5f)*255));
  }
  return o;
}

// ---------------------------------------------------------------- textures
// The game keeps its own images as 16-bit bitmaps; they are read from the player's copy at run time.
static bool gameTex(uint32_t name, Img& o) {
  uint32_t* e = ((uint32_t*(__cdecl*)(uint32_t))0x409a40)(name); if (!e) return false;
  uint16_t* p = (uint16_t*)e[1]; o.w = e[2]; o.h = e[3];
  if (!p || o.w <= 0 || o.w > 1024 || o.h <= 0 || o.h > 1024) return false;
  o.p.resize(o.w*o.h);
  for (int i = 0; i < o.w*o.h; i++) { int c = p[i], r = c >> 11, g = (c >> 5) & 63, b = c & 31; o.p[i] = rgba((r << 3)|(r >> 2), (g << 2)|(g >> 4), (b << 3)|(b >> 2)); }
  return true;
}
static std::string nm(uint32_t n) {
  char b[5] = {(char)(n >> 24), (char)(n >> 16), (char)(n >> 8), (char)n, 0};
  for (char* c = b; *c; c++) if (*c == '+') *c = 'p'; else if (*c == '$') *c = 'd';
  return b;
}
static bool hdTex(const std::string& n, Img& o, const wchar_t* suf = L"") {
  std::wstring b = g_dir + L"tex\\" + std::wstring(n.begin(), n.end()) + suf;
  if (g_set.hebrew && loadImg(b + L"_he.png", o)) return true;
  return loadImg(b + L".png", o) || loadImg(b + L".jpg", o);
}
static std::map<std::string, Tex> cacheA, cacheN;
static void loadMaterial(const std::string& n, uint32_t raw, Tex& a, Tex& nr) {
  if (!cacheA.count(n)) {
    Img i, h; bool hd = hdTex(n, i);
    if (!hd) { Img s; if (!gameTex(raw, s)) return; i = resize(s, 1024, 1024, true, false); }
    cacheA[n] = mkTex(i, 0);
    if (!hdTex(n, h, L"_h")) h = i;
    cacheN[n] = mkTex(normalFrom(h, hd ? 6.f : 4.f), 0);
    logf("texture %s %s %dx%d", n.c_str(), hd ? "HD" : "upscaled", i.w, i.h);
  }
  // keep only the last few: all of them together are half a gigabyte, a lot for a 32-bit program on a PC without its own graphics memory
  static std::vector<std::string> used; used.erase(std::remove(used.begin(), used.end(), n), used.end()); used.push_back(n); a = cacheA[n]; nr = cacheN[n];
  for (size_t i = 0; used.size() > 8 && i < used.size()-3;) {
    const std::string o = used[i]; bool on = false; for (int k = 0; k < 3; k++) on |= atlAlb[k].s == cacheA[o].s; if (on) { i++; continue; }
    REL(cacheA[o].s); REL(cacheN[o].s); cacheA.erase(o); cacheN.erase(o); used.erase(used.begin()+i);
  }
}
const int AS = 16;   // enlargement of the 256x256 sprite atlas
void R_LoadAtlas(const uint32_t* l) {
  bool has3 = false; for (const uint32_t* q = l; *q; q += 4) has3 |= q[1] == 3;
  static Img big; static std::map<std::string, Img> sprites;      // the game draws new sprites over the old sheet, so the sheet persists
  if (big.p.empty()) { big.w = big.h = 256*AS; big.p.assign(big.w*big.h, 0xff000000); }
  for (const uint32_t* q = l; *q; q += 4) {
    std::string n = nm(q[0]); int a = q[1];
    if (a < 3) { loadMaterial(n, q[0], atlAlb[a], atlNrm[a]); atlName[a] = n; continue; }
    Img& i = sprites[n];
    if (i.p.empty()) {
      Img s, f; if (!gameTex(q[0], s)) { logf("missing %s", n.c_str()); continue; }
      bool hd = hdTex(n, f); i = resize(hd ? f : s, s.w*AS, s.h*AS, false, !hd && (n == "ball" || n == "xoni")); if (g_test) logf(" sprite %s %dx%d at %u,%u%s", n.c_str(), s.w, s.h, q[2], q[3], hd ? " HD" : "");
    }
    for (int y = 0; y < i.h; y++) { int Y = q[3]*AS + y; if (Y >= big.h) break; memcpy(&big.p[Y*big.w + q[2]*AS], &i.p[y*i.w], std::min(i.w, big.w - (int)q[2]*AS)*4); }
  }
  if (has3) { REL(atlAlb[3].s); atlAlb[3] = mkTex(big, 6); }
  logf("atlas: 0=%s 1=%s 2=%s", atlName[0].c_str(), atlName[1].c_str(), atlName[2].c_str());
}
const char* R_AtlasName(int i) { return atlName[i].c_str(); }

// ---------------------------------------------------------------- smooth meshes (PN triangles)
struct P3 { float x, y, z; bool operator<(const P3& o) const { return x != o.x ? x < o.x : y != o.y ? y < o.y : z < o.z; } };
static P3 q3(const float* p) { auto r = [](float v) { return floorf(v*2000000.f + .5f); }; return {r(p[0]), r(p[1]), r(p[2])}; }
static void v3sub(float* o, const float* a, const float* b) { for (int i = 0; i < 3; i++) o[i] = a[i]-b[i]; }
static float dot3(const float* a, const float* b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
static void norm3(float* a) { float l = sqrtf(dot3(a, a)); if (l > 1e-20f) for (int i = 0; i < 3; i++) a[i] /= l; }
static void upload(GpuMesh& g, const std::vector<Vtx>& v) {
  g.n = (UINT)v.size(); if (!g.n) return;
  D3D11_BUFFER_DESC bd = {g.n*(UINT)sizeof(Vtx), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER}; D3D11_SUBRESOURCE_DATA sd = {v.data()};
  HR(D->CreateBuffer(&bd, &sd, &g.vb));
}
static GpuMesh* getMesh(MeshHdr* h) {
  uint32_t st = h->n; const uint32_t* raw = (uint32_t*)h->base;
  for (uint32_t i = 0; i < h->n*8; i += 7) st = st*16777619u ^ raw[i];
  auto it = gmesh.find(h);
  if (it != gmesh.end() && it->second.stamp == st) return &it->second;
  GpuMesh& g = gmesh[h]; REL(g.vb); g.n = 0; g.stamp = st;
  struct T { int v[3]; }; std::vector<T> tr; uint32_t* f = h->faces; int guard = 0, N = (int)h->n;
  while (*f && guard++ < 4000) {
    int a = f[1]/44, b = f[2]/44, c = f[3]/44;
    if (a < N && b < N && c < N) tr.push_back({{a, b, c}});
    if (*f == 3) f += 4; else { int d = f[4]/44; if (a < N && c < N && d < N) tr.push_back({{a, c, d}}); f += 5; }
  }
  // edge control points are averaged over the faces that share an edge, so hard edges stay closed
  typedef std::pair<P3, P3> E; struct CP { float p[3] = {0,0,0}; int n = 0; }; std::map<E, CP> ec; MeshVert* v = h->base;
  auto add = [&](int a, int b) {
    float d[3], n[3] = {v[a].nx, v[a].ny, v[a].nz}; v3sub(d, &v[b].x, &v[a].x); norm3(n); float w = dot3(d, n);
    CP& x = ec[E(q3(&v[a].x), q3(&v[b].x))]; for (int k = 0; k < 3; k++) x.p[k] += (2*(&v[a].x)[k]+(&v[b].x)[k]-w*n[k])/3; x.n++;
  };
  for (auto& t : tr) for (int e = 0; e < 3; e++) { add(t.v[e], t.v[(e+1)%3]); add(t.v[(e+1)%3], t.v[e]); }
  auto get = [&](int a, int b, float* o) { CP& c = ec[E(q3(&v[a].x), q3(&v[b].x))]; for (int k = 0; k < 3; k++) o[k] = c.p[k]/std::max(c.n, 1); };
  int S = soft ? tr.size() > 400 ? 1 : tr.size() > 120 ? 2 : 3 : tr.size() > 400 ? 4 : tr.size() > 120 ? 6 : 8; std::vector<Vtx> out; out.reserve(tr.size()*S*S*3);
  for (auto& t : tr) {
    int i = t.v[0], j = t.v[1], k = t.v[2]; const MeshVert &A = v[i], &B = v[j], &Q = v[k]; float c[10][3];
    memcpy(c[0], &A.x, 12); memcpy(c[1], &B.x, 12); memcpy(c[2], &Q.x, 12);
    get(i,j,c[3]); get(j,i,c[4]); get(j,k,c[5]); get(k,j,c[6]); get(k,i,c[7]); get(i,k,c[8]);
    for (int q = 0; q < 3; q++) { float e = (c[3][q]+c[4][q]+c[5][q]+c[6][q]+c[7][q]+c[8][q])/6, m = (c[0][q]+c[1][q]+c[2][q])/3; c[9][q] = e+(e-m)/2; }
    auto ev = [&](int a, int b) {
      float u = a/(float)S, w = b/(float)S, r = 1-u-w; Vtx o;
      const float B0[10] = {r*r*r, u*u*u, w*w*w, 3*r*r*u, 3*r*u*u, 3*u*u*w, 3*u*w*w, 3*w*w*r, 3*w*r*r, 6*r*u*w};
      for (int q = 0; q < 3; q++) { o.p[q] = 0; for (int z = 0; z < 10; z++) o.p[q] += B0[z]*c[z][q]; o.n[q] = r*(&A.nx)[q]+u*(&B.nx)[q]+w*(&Q.nx)[q]; }
      norm3(o.n); o.uv[0] = r*A.u+u*B.u+w*Q.u; o.uv[1] = r*A.v+u*B.v+w*Q.v; o.c[0] = o.c[1] = o.c[2] = o.c[3] = 1; return o;
    };
    for (int a = 0; a < S; a++) for (int b = 0; a+b < S; b++) {
      out.push_back(ev(a,b)); out.push_back(ev(a+1,b)); out.push_back(ev(a,b+1));
      if (a+b < S-1) { out.push_back(ev(a+1,b)); out.push_back(ev(a+1,b+1)); out.push_back(ev(a,b+1)); }
    }
  }
  upload(g, out);
  float lo[3] = {9,9,9}, hi[3] = {-9,-9,-9};
  for (int i = 0; i < N; i++) for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], (&v[i].x)[k]); hi[k] = std::max(hi[k], (&v[i].x)[k]); }
  logf("mesh %p verts %u tris %u -> %u size %.4f %.4f %.4f uv %.3f %.3f", h, h->n, (unsigned)tr.size(), g.n/3, hi[0]-lo[0], hi[1]-lo[1], hi[2]-lo[2], v[0].u, v[0].v);
  return &g;
}

// ---------------------------------------------------------------- recording
void R_ClearZ() { zCleared = true; }
static void noteView() {
  View v = {}; memcpy(v.cam, GA(float, gm::CAMPOS), 12); memcpy(v.m, GA(float, gm::CAMMAT), 36); v.f = G(float, 0x534c70); memcpy(v.cam0, v.cam, sizeof v.cam0); memcpy(v.m0, v.m, sizeof v.m0); v.f0 = v.f; G_Camera(v.cam, v.m, &v.f);
  for (int i = 0; i < 3; i++) v.sun[i] = -GA(float, gm::LDIR)[i]; v.amb = G(float, gm::LAMB);
  if (views.size() && !zCleared && !memcmp(&v, &views.back(), offsetof(View, sun))) return;   // a light change alone keeps the view
  zCleared = false; v.first = (int)cmds.size(); if (views.size()) views.back().last = v.first-1; views.push_back(v);
}
static Cmd base(int type) {
  if (type <= C_SPR) noteView();
  Cmd c; memset(&c, 0, sizeof c); c.type = type; c.z = curZ; c.blend = curBlend; c.atlas = curTex;
  float* k = GA(float, gm::COL); for (int i = 0; i < 3; i++) c.col[i] = k[i]/255.f;
  c.baked = 1; c.w = M34::id(); c.mat[0] = .3f; c.mat[3] = 1; return c;
}
void R_Bind(int i) { curTex = i & 3; }
void R_ZFunc(int i) { curZ = i; }
void R_Blend(int i) { curBlend = i; }
void R_DrawMesh(MeshHdr* h, const M34& w, uint32_t*, float x, float y, float z) {
  if (R_inLevel && curBlend && !curZ && curTex == 3 && h->n == 32) { R_levelMsg = std::max(R_levelMsg, std::min(1.f, GA(float, gm::COL)[0]/255)); return; }     // the flat "Level" plate
  Cmd c = base(C_MESH); c.m = getMesh(h); if (!c.m->n) return;
  c.lit = 1; c.w = w; c.w.m[9] = x; c.w.m[10] = y; c.w.m[11] = z; c.cast = curZ && !curBlend && (!R_inLevel || y < .06f);     // pick-ups wait high above the field
  c.mat[0] = .26f; c.mat[1] = 0; c.mat[3] = 0;
  if (G_MeshMaterial(h, c.mat, c.col)) return;      // the mod draws something else instead
  cmds.push_back(c);
}
int R_CreateMesh(const std::vector<Vtx>& v) { if (ownMesh.capacity() < 256) ownMesh.reserve(256); GpuMesh g; upload(g, v); ownMesh.push_back(g); return (int)ownMesh.size()-1; }
static bool badMatrix(const M34& w, const char* what, int id) {     // an invalid transform would poison the depth buffer
  float s = 0; for (float f : w.m) s += fabsf(f); if (s < 1000) return false;
  static int once = 0; if (once++ < 8) logf("bad matrix %s %d: %f %f %f | %f %f %f | %f %f %f | %f %f %f", what, id, w.m[0], w.m[1], w.m[2], w.m[3], w.m[4], w.m[5], w.m[6], w.m[7], w.m[8], w.m[9], w.m[10], w.m[11]); return true;
}
void R_DrawOwn(int id, const M34& w, const float* col, float emis) {
  if (badMatrix(w, "own", id)) return;
  if (id < 0 || id >= (int)ownMesh.size()) return;
  Cmd c = base(C_MESH); c.m = &ownMesh[id]; if (!c.m->n) return;
  c.atlas = 4; c.lit = 1; c.w = w; c.z = 1; c.blend = 0; c.cast = emis < .9f; memcpy(c.col, col, 12);
  c.mat[0] = -1; c.mat[1] = 0; c.mat[2] = emis; c.mat[3] = 0; cmds.push_back(c);
}
static void tri(const OutVert& a, const OutVert& b, const OutVert& c, float x, float y, float z, bool flat) {
  float e1[3], e2[3], n[3]; v3sub(e1, &b.x, &a.x); v3sub(e2, &c.x, &a.x);
  n[0] = e1[1]*e2[2]-e1[2]*e2[1]; n[1] = e1[2]*e2[0]-e1[0]*e2[2]; n[2] = e1[0]*e2[1]-e1[1]*e2[0]; norm3(n);
  float v[3] = {a.x+x-G(float, gm::CAMPOS), a.y+y-G(float, gm::CAMPOS+4), a.z+z-G(float, gm::CAMPOS+8)};
  if (dot3(v, n) > 0) for (int k = 0; k < 3; k++) n[k] = -n[k];
  for (const OutVert* o : {&a, &b, &c}) {
    Vtx q; q.p[0] = o->x+x; q.p[1] = o->y+y; q.p[2] = o->z+z; memcpy(q.n, n, 12); q.uv[0] = o->u; q.uv[1] = o->v;
    q.c[0] = q.c[1] = q.c[2] = flat ? 1 : o->light; q.c[3] = 1; dyn.push_back(q);
  }
}
// The sea / sky / ground around the field: one plane reaching the horizon, with the texture mapping of the original quad.
static bool ground(const OutVert* v, int n, float y) {
  if (curTex != 1 || curZ || n < 4) return false;
  const OutVert *a = v, *bx = 0, *bz = 0;
  for (int i = 1; i < n; i++) { if (fabsf(v[i].y-a->y) > 1e-4f) return false; if (fabsf(v[i].z-a->z) < 1e-4f && fabsf(v[i].x-a->x) > .1f) bx = v+i; if (fabsf(v[i].x-a->x) < 1e-4f && fabsf(v[i].z-a->z) > .1f) bz = v+i; }
  if (!bx || !bz) return false;
  float ux = (bx->u-a->u)/(bx->x-a->x), vx = (bx->v-a->v)/(bx->x-a->x), uz = (bz->u-a->u)/(bz->z-a->z), vz = (bz->v-a->v)/(bz->z-a->z);
  static const float xs[] = {-30, -6, -1, 0, 1, 2, 7, 31}; OutVert g[4]; Cmd c = base(C_VTX); c.v0 = (UINT)dyn.size(); const std::string& t = atlName[1];
  c.lit = 1; c.z = 1; c.mat[2] = t == "vol2" || t == "vol0" || t == "vol9" ? -1.f : t.compare(0, 2, "sk") == 0 ? -2.f : -3.f; c.mat[0] = .7f;
  for (int i = 0; i < 7; i++) for (int j = 0; j < 7; j++) {
    for (int k = 0; k < 4; k++) { float X = xs[i+(k == 1 || k == 2)], Z = xs[j+(k > 1)]; g[k].x = X; g[k].y = a->y; g[k].z = Z; g[k].u = a->u+ux*(X-a->x)+uz*(Z-a->z); g[k].v = a->v+vx*(X-a->x)+vz*(Z-a->z); g[k].light = 1; }
    tri(g[0], g[1], g[2], 0, y, 0, true); tri(g[0], g[2], g[3], 0, y, 0, true);
  }
  c.n = (UINT)dyn.size()-c.v0; cmds.push_back(c); return true;
}
void R_DrawBlock(uint32_t* b, float x, float y, float z) {
  uint32_t n = *b; if (!n || n > 4000) return;
  OutVert* v = (OutVert*)(b+1); uint32_t* f = b+1+n*6; int g = 0;
  if (R_inLevel && ground(v, n, y)) return;
  if (R_inLevel && curTex == 3 && curBlend && !curZ && levelSign(std::min(v[0].u, v[2].u), std::min(v[0].v, v[2].v), v[0].light*GA(float, gm::COL)[0]/255)) return;
  Cmd c = base(C_VTX); c.v0 = (UINT)dyn.size(); c.lit = (curZ || R_inLevel) && !curBlend; c.cast = c.lit;
  while (*f && g++ < 4000) {
    int k = *f; if (k != 3 && k != 4) break;
    uint32_t a = f[1]/44, p = f[2]/44, q = f[3]/44, r = k == 4 ? f[4]/44 : 0;
    if (a < n && p < n && q < n && r < n) { tri(v[a], v[p], v[q], x, y, z, c.lit); if (k == 4) tri(v[a], v[q], v[r], x, y, z, c.lit); }
    f += k+1;
  }
  c.n = (UINT)dyn.size()-c.v0; if (c.n) cmds.push_back(c);
}
void R_DrawQuads(const OutVert* v, float x, float y, float z, int n) {
  if (R_inLevel && curTex == 3 && curBlend && !curZ && n >= 4 && levelSign(std::min(v[0].u, v[2].u), std::min(v[0].v, v[2].v), v[0].light*GA(float, gm::COL)[0]/255)) return;
  Cmd c = base(C_VTX); c.v0 = (UINT)dyn.size(); c.lit = (curZ || R_inLevel) && !curBlend; c.cast = c.lit;
  for (int i = 0; i+3 < n; i += 4) { tri(v[i], v[i+1], v[i+2], x, y, z, c.lit); tri(v[i], v[i+2], v[i+3], x, y, z, c.lit); }
  c.n = (UINT)dyn.size()-c.v0; if (c.n) cmds.push_back(c);
}
void R_DrawSprites(const float* p, int n) {
  Cmd c = base(C_SPR); c.blend = 1; c.v0 = (UINT)dyn.size();      // sparks always add light
  float sz = G(float, 0x43c11c), u0 = G(float, 0x43c124), u1 = G(float, 0x43c128), v0 = G(float, 0x43c12c), v1 = G(float, 0x43c130);
  uint32_t col = G(uint32_t, 0x43c13c);
  for (int i = 0; i < n; i++, p += 6) {
    if (!(fabsf(p[0])+fabsf(p[1])+fabsf(p[2]) < 100)) { static int once = 0; if (!once++) logf("bad sprite %d of %d: %f %f %f", i, n, p[0], p[1], p[2]); continue; }
    static const float q[4][2] = {{0,0},{1,0},{1,1},{0,1}}; Vtx v[4];
    for (int k = 0; k < 4; k++) {
      for (int a = 0; a < 3; a++) v[k].p[a] = p[a];
      v[k].n[0] = q[k][0]*sz; v[k].n[1] = q[k][1]*sz; v[k].n[2] = 0; v[k].uv[0] = q[k][0] ? u1 : u0; v[k].uv[1] = q[k][1] ? v1 : v0;
      v[k].c[0] = ((col >> 16) & 255)/255.f; v[k].c[1] = ((col >> 8) & 255)/255.f; v[k].c[2] = (col & 255)/255.f; v[k].c[3] = 1;
    }
    for (int k : {0,1,2,0,2,3}) dyn.push_back(v[k]);
  }
  c.col[0] = c.col[1] = c.col[2] = 1; c.mat[2] = 3; c.n = (UINT)dyn.size()-c.v0; if (c.n) cmds.push_back(c);
}
void R_Walls(const unsigned char* mp) {
  Cmd c = base(C_VTX); c.atlas = 2; c.z = 1; c.blend = 0; c.lit = 1; c.cast = true; c.col[0] = c.col[1] = c.col[2] = 1; c.v0 = (UINT)dyn.size(); const float S = .003125f, H = .008f, E = .00002f;
  auto face = [&](float x0, float z0, float x1, float z1, float nx, float nz, float yb, float out) {     // along x0,z0 - x1,z1, bottom edge pushed outwards
    Vtx v[4]; for (int k = 0; k < 4; k++) { bool b = k == 1 || k == 2, t = k > 1; v[k].p[0] = (b ? x1 : x0)+(t ? 0 : nx*out); v[k].p[1] = t ? H : yb; v[k].p[2] = (b ? z1 : z0)+(t ? 0 : nz*out); v[k].n[0] = nx; v[k].n[1] = out > 0 ? .3f : 0; v[k].n[2] = nz; v[k].uv[0] = ((nx != 0 ? v[k].p[2] : v[k].p[0])-.4f)*20; v[k].uv[1] = v[k].p[1]*31.25f; for (float& q : v[k].c) q = 1; }
    for (int k : {0,1,2,0,2,3}) dyn.push_back(v[k]);
  };
  auto land = [&](int x, int z) { return x < 0 || z < 0 || x > 63 || z > 63 || (mp[z*64+x] & 0x3f); };
  for (int d = 0; d < 4; d++) { int dx = d == 0 ? 1 : d == 1 ? -1 : 0, dz = d == 2 ? 1 : d == 3 ? -1 : 0;
    for (int a = 0; a < 64; a++) for (int b = 0; b < 64;) {
      auto edge = [&](int i) { int x = dx ? a : i, z = dx ? i : a; return land(x, z) && !land(x+dx, z+dz); }; if (!edge(b)) { b++; continue; } int e = b; while (e < 64 && edge(e)) e++;
      float w = .4f+(a+((dx+dz) > 0 ? 1 : 0))*S-(dx+dz)*E, p = .4f+b*S, q = .4f+e*S; if (dx) face(w, p, w, q, (float)dx, 0, 0, 0); else face(p, w, q, w, 0, (float)dz, 0, 0); b = e;
    } }
  face(.3875f, .3875f, .3875f, .6125f, -1, 0, -.004f, .0035f); face(.6125f, .3875f, .6125f, .6125f, 1, 0, -.004f, .0035f); face(.3875f, .6125f, .6125f, .6125f, 0, 1, -.004f, .0035f);
  c.n = (UINT)dyn.size()-c.v0; if (c.n) cmds.push_back(c);
}
void R_Sparks(const Spark* s, int n) {
  if (n <= 0) return; Cmd c = base(C_SPR); c.blend = 1; c.z = 2; c.v0 = (UINT)dyn.size();
  for (int i = 0; i < n; i++) {
    static const float q[4][2] = {{0,0},{1,0},{1,1},{0,1}}; Vtx v[4];
    for (int k = 0; k < 4; k++) { for (int a = 0; a < 3; a++) { v[k].p[a] = s[i].p[a]; v[k].c[a] = s[i].c[a]; } v[k].n[0] = (q[k][0]-.5f)*s[i].size; v[k].n[1] = (q[k][1]-.5f)*s[i].size; v[k].n[2] = 0; v[k].uv[0] = q[k][0]; v[k].uv[1] = q[k][1]; v[k].c[3] = 1; }
    for (int k : {0,1,2,0,2,3}) dyn.push_back(v[k]);
  }
  c.col[0] = c.col[1] = c.col[2] = 1; c.mat[2] = 1; c.mat[3] = 2; c.n = (UINT)dyn.size()-c.v0; cmds.push_back(c);
}
// xy and uv are x0,y0,x1,y1; xy in real pixels
static void quad2D(Cmd& c, const float* xy, const float* uv, uint32_t col, float alpha = 1) {
  Vtx v[4]; float X[4] = {xy[0],xy[2],xy[2],xy[0]}, Y[4] = {xy[1],xy[1],xy[3],xy[3]}, U[4] = {uv[0],uv[2],uv[2],uv[0]}, V[4] = {uv[1],uv[1],uv[3],uv[3]};
  for (int k = 0; k < 4; k++) {
    v[k].p[0] = X[k]/RW*2-1; v[k].p[1] = 1-Y[k]/RH*2; v[k].p[2] = 0; v[k].uv[0] = U[k]; v[k].uv[1] = V[k]; v[k].n[0] = v[k].n[1] = v[k].n[2] = 0;
    v[k].c[0] = ((col >> 16) & 255)/255.f; v[k].c[1] = ((col >> 8) & 255)/255.f; v[k].c[2] = (col & 255)/255.f; v[k].c[3] = alpha;
  }
  for (int k : {0,1,2,0,2,3}) dyn.push_back(v[k]); c.n += 6;
}
void R_FullQuad(float u, float v, float du, float dv, uint32_t col) {
  Cmd c = base(C_2D); c.v0 = (UINT)dyn.size(); c.lit = 1; float ex = (RW*3.f/(RH*4.f)-1)*du*.5f;
  float xy[4] = {0, 0, (float)RW, (float)RH}, uv[4] = {u-ex, v, u+du+ex, v+dv}; quad2D(c, xy, uv, col); cmds.push_back(c);
}
static float sideX(float x, float, float VW) { return x+(RW-VW)*.5f; }
int R_hudSeen = 0;
void R_TLQuads(const TLVert* v, int n) {
  Cmd c = base(C_2D); c.atlas = 3; c.blend = 1; c.v0 = (UINT)dyn.size(); float VW = (float)G(int, gm::W);
  for (int i = 0; i+3 < n; i += 4) {
    float x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9, u0 = 0, u1 = 0, t0 = 0, t1 = 0;
    for (int k = 0; k < 4; k++) { const TLVert& q = v[i+k]; if (q.x < x0) { x0 = q.x; u0 = q.u; } if (q.x > x1) { x1 = q.x; u1 = q.u; } if (q.y < y0) { y0 = q.y; t0 = q.v; } if (q.y > y1) { y1 = q.y; t1 = q.v; } }
    float cx = (x0+x1)/2, H = (float)RH;
    if ((y1 < H*.09f || y0 > H*.91f) && (cx < VW*.32f || cx > VW*.68f)) { R_hudSeen++; continue; }     // corner read-outs are redrawn by the mod
    if (R_inLevel && levelSign(u0, t0, (v[i].diff & 255)/255.f)) continue;
    float xy[4] = {sideX(x0, cx, VW), y0, sideX(x1, cx, VW), y1}, uv[4] = {u0, t0, u1, t1}; quad2D(c, xy, uv, v[i].diff);
  }
  if (c.n) cmds.push_back(c);
}

// ---------------------------------------------------------------- text
static std::map<std::wstring, Tex> txt;
static std::map<std::wstring, uint64_t> txtAge;
static uint64_t txtFrame = 0;
static std::map<int, HFONT> fonts;
static Tex* textTex(const std::wstring& s, int h) {
  std::wstring key = s + L"|" + std::to_wstring(h); auto it = txt.find(key); if (it != txt.end()) { txtAge[key] = txtFrame; return &it->second; }
  HFONT& f = fonts[h]; if (!f) f = CreateFontW(-(int)(h*.74f), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
  HDC dc = CreateCompatibleDC(0); HGDIOBJ of = SelectObject(dc, f); RECT r = {}; UINT fl = DT_SINGLELINE|DT_NOPREFIX|DT_LEFT;
  for (wchar_t ch : s) if (ch >= 0x590 && ch < 0x600) { fl |= DT_RTLREADING; break; }
  DrawTextW(dc, s.c_str(), -1, &r, fl|DT_CALCRECT); int w = r.right+h/2, H = h+h/4;
  BITMAPINFO bi = {}; bi.bmiHeader.biSize = 40; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
  uint32_t* px = 0; HBITMAP bm = CreateDIBSection(dc, &bi, 0, (void**)&px, 0, 0); HGDIOBJ ob = SelectObject(dc, bm);
  SetBkMode(dc, TRANSPARENT); SetTextColor(dc, 0xffffff); RECT q = {h/4, h/8, w, H}; DrawTextW(dc, s.c_str(), -1, &q, fl|DT_NOCLIP); GdiFlush();
  Img i; i.w = w; i.h = H; i.p.resize(w*H); for (int k = 0; k < w*H; k++) i.p[k] = 0xffffff | (px[k] & 255) << 24;
  SelectObject(dc, ob); SelectObject(dc, of); DeleteObject(bm); DeleteDC(dc);
  txtAge[key] = txtFrame;
  return &(txt[key] = mkTex(i, 1));
}
void R_TextAt(const std::wstring& s, float x, float y, int h, uint32_t col, int align, float alpha) {
  Tex* t = textTex(s, h); if (!t->s) return; float w = (float)t->w, H = (float)t->h, sc = std::min(1.f, RW*.94f/w); w *= sc; H *= sc;
  float px = align == 0 ? x-h/4.f : align == 2 ? x-w+h/4.f : x-w/2, off = std::max(1.f, h*.05f);
  for (int p = 0; p < 2; p++) {
    Cmd c = base(C_TEXT); c.tex = t->s; c.lit = 0; c.v0 = (UINT)dyn.size(); float d = p ? 0 : off, xy[4] = {px+d, y+d, px+w+d, y+H+d}, uv[4] = {0,0,1,1};
    quad2D(c, xy, uv, p ? col : 0, p ? alpha : alpha*.85f); cmds.push_back(c);
  }
}
static std::map<std::wstring, Tex> images;
static void image(Tex& t, float x, float y, float w, float h, uint32_t col, float alpha, float u1 = 1) {
  if (!t.s) return; Cmd c = base(C_TEXT); c.tex = t.s; c.lit = 1; c.v0 = (UINT)dyn.size(); float xy[4] = {x, y, x+w, y+h}, uv[4] = {0, 0, u1, 1}; quad2D(c, xy, uv, col, alpha); cmds.push_back(c);
}
void R_Icon(const wchar_t* name, float x, float y, float s, float alpha) {     // sprites on black: the black background becomes transparent
  auto it = images.find(name);
  if (it == images.end()) {
    Img i; Tex t; if (loadImg(g_dir + L"tex\\" + std::wstring(name) + L".png", i)) { for (auto& q : i.p) { int m = std::max(std::max(q & 255, (q >> 8) & 255), (q >> 16) & 255); q = (q & 0xffffff) | (uint32_t)std::min(255, m*4) << 24; } t = mkTex(i, 0); }
    it = images.emplace(name, t).first;
  }
  image(it->second, x, y, s, s, 0xffffff, alpha);
}
void R_Map(const uint32_t* px, int n, float x, float y, float size, float alpha) {
  static Tex t; if (!t.s) { Img i; i.w = i.h = n; i.p.assign(n*n, 0); t = mkTex(i, 1); if (!t.s) return; }
  ID3D11Resource* q = 0; t.s->GetResource(&q); C->UpdateSubresource(q, 0, 0, px, n*4, 0); q->Release(); image(t, x, y, size, size, 0xffffff, alpha);
}
void R_Panel(float x, float y, float w, float h, float rad, uint32_t col, float alpha) {
  int W = std::max(2, (int)(w+.5f)), H = std::max(2, (int)(h+.5f)); wchar_t k[64]; swprintf(k, 64, L"#%d,%d,%d", W, H, (int)rad); auto it = images.find(k);
  if (it == images.end()) {
    Img i; i.w = W; i.h = H; i.p.resize(W*H); rad = std::min(rad, std::min(W, H)*.5f);
    for (int b = 0; b < H; b++) for (int a = 0; a < W; a++) {
      float dx = fabsf(a+.5f-W*.5f)-(W*.5f-rad), dy = fabsf(b+.5f-H*.5f)-(H*.5f-rad), d = sqrtf(std::max(dx, 0.f)*std::max(dx, 0.f)+std::max(dy, 0.f)*std::max(dy, 0.f))+std::min(std::max(dx, dy), 0.f)-rad;
      float al = std::min(std::max(.5f-d, 0.f), 1.f), sh = 1-.35f*b/H; if (d > -2.5f*RH/1080) sh = 1.6f; int v = (int)std::min(255.f, 160*sh); i.p[b*W+a] = rgba(v, v, v, (int)(al*255));
    }
    it = images.emplace(k, mkTex(i, 1)).first;
  }
  image(it->second, x, y, (float)W, (float)H, col, alpha);
}
static bool rowText(const uint32_t* g, const uint32_t* tb, int r, int h, float ch) {     // whole translated lines
  std::string s; uint32_t col = 0; int a = -1, b = 0;
  for (int c = 0; c < 40; c++) { uint32_t q = g[r*40+c], x = q >> 24; if (!x || x == ' ') { if (s.size() && s.back() != ' ') s += ' '; continue; } if (a < 0) { a = c; col = q & 0xffffff; } b = c; s += (char)(x < 0x60 ? x+0x20 : x+0x60); }
  while (s.size() && s.back() == ' ') s.pop_back(); if (s.empty()) return false;
  int align = 1; std::wstring t; if (!T_Row(s, t, align)) return false;
  uint32_t cc = (tb[(col >> 16) & 255] << 16) | (tb[(col >> 8) & 255] << 8) | tb[col & 255]; float cw = RH*4.f/3/40, ox = (RW-RH*4.f/3)/2;
  if (cc && t.size()) R_TextAt(t, align == 1 ? RW*.5f : align == 2 ? ox+36.5f*cw : ox+a*cw, r*ch+(ch-h*1.25f)/2, h, cc, align, 1);
  return true;
}
void R_Text(const uint32_t* g, const uint32_t* tb) {
  T_Begin(g);
  float cw = RH*4.f/3/40, ox = (RW-RH*4.f/3)/2, ch = RH/15.f; int h = (int)(ch*.92f);
  for (int r = 0; r < 15; r++) { if (rowText(g, tb, r, h, ch)) continue; for (int c = 0; c < 40;) {
    uint32_t q = g[r*40+c]; if (!(q >> 24)) { c++; continue; }
    int e = c, last = c; std::string s; uint32_t col = q & 0xffffff;
    while (e < 40) {
      uint32_t k = g[r*40+e], x = k >> 24;
      if (!x) { if (e+1 < 40 && (g[r*40+e+1] >> 24) && (g[r*40+e+1] & 0xffffff) == col) { s += ' '; e++; continue; } break; }
      if ((k & 0xffffff) != col) break;
      s += (char)(x < 0x60 ? x+0x20 : x+0x60); last = e; e++;
    }
    uint32_t cc = (tb[(col >> 16) & 255] << 16) | (tb[(col >> 8) & 255] << 8) | tb[col & 255];
    if (cc) {
      int align = abs(c+last+1-40) <= 3 ? 1 : 0, c0 = c, c1 = last+1; std::wstring t = T_Translate(s, r, c0, c1, align);
      if (t.size()) R_TextAt(t, ox+(align == 0 ? c0 : align == 2 ? c1 : (c0+c1)/2.f)*cw, r*ch+(ch-h*1.25f)/2, h, cc, align, 1);
    }
    c = e;
  } }
}

// ---------------------------------------------------------------- init
static ID3D11DepthStencilState* mkDS(bool en, D3D11_COMPARISON_FUNC f, bool wr = true) {
  D3D11_DEPTH_STENCIL_DESC d = {}; d.DepthEnable = en; d.DepthWriteMask = en && wr ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO; d.DepthFunc = f;
  ID3D11DepthStencilState* s = 0; D->CreateDepthStencilState(&d, &s); return s;
}
static ID3D11BlendState* mkBS(int k) {
  D3D11_BLEND_DESC d = {}; auto& r = d.RenderTarget[0]; r.RenderTargetWriteMask = 15; r.BlendOp = r.BlendOpAlpha = D3D11_BLEND_OP_ADD; r.BlendEnable = k != 0;
  r.SrcBlend = k == 2 ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_ONE; r.DestBlend = k == 1 ? D3D11_BLEND_ONE : k == 2 ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_ZERO;
  r.SrcBlendAlpha = k ? D3D11_BLEND_ZERO : D3D11_BLEND_ONE; r.DestBlendAlpha = k ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO;
  ID3D11BlendState* s = 0; D->CreateBlendState(&d, &s); return s;
}
static void vp(int w, int h) { D3D11_VIEWPORT v = {0, 0, (float)w, (float)h, 0, 1}; C->RSSetViewports(1, &v); }
static SRV* const nul[8] = {};
static void fs(const char* ps, ID3D11RenderTargetView* r, int w, int h, std::initializer_list<SRV*> t) {
  C->PSSetShaderResources(0, 8, nul); C->OMSetRenderTargets(1, &r, 0); vp(w, h);
  if (t.size()) C->PSSetShaderResources(0, (UINT)t.size(), t.begin());
  C->VSSetShader(VS["vsFS"], 0, 0); C->PSSetShader(PS[ps], 0, 0); C->IASetInputLayout(0); C->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  C->Draw(3, 0); C->PSSetShaderResources(0, 8, nul);
}
struct FrameCB { float VP[16], SVP[16], IVP[16], Cam[4], Sun[4], Screen[4], Opt[4], Fx[4], Mood[4], CamR[4], CamD[4], LPos[8], LCol[8]; };
static FrameCB F;
float R_focus[3] = {.5f, 0, .5f};
void R_Lamp(int i, const float* p, float rad, float r, float g, float b) { float* q = F.LPos+i*4; q[0] = p[0]; q[1] = p[1]; q[2] = p[2]; q[3] = rad; q = F.LCol+i*4; q[0] = r; q[1] = g; q[2] = b; }
static int moodNow = 0, moodNew = 0;
void R_Mood(int m) { moodNew = m; }
static void setSamplers() { ID3D11SamplerState* ss[4] = {cheap() ? sLin : sAniso, sLin, sCmp, cheap() ? sWrapL : sWrap}; C->PSSetSamplers(0, 4, ss); ID3D11Buffer* cb[3] = {cbF, cbO, cbC}; C->VSSetConstantBuffers(0, 3, cb); C->PSSetConstantBuffers(0, 3, cb); }

static void drawCube() {
    const DXGI_FORMAT hdr = DXGI_FORMAT_R16G16B16A16_FLOAT; F.Mood[0] = (float)moodNow; F.Sun[0] = -.5f; F.Sun[1] = .707f; F.Sun[2] = -.5f; F.Sun[3] = .2f; upCB(cbF, &F, sizeof F); setSamplers();
    C->RSSetState(rsNo); C->OMSetDepthStencilState(dsOff, 0); C->OMSetBlendState(bsOff, 0, ~0u);
    for (int i = 0; i < 6; i++) {
      D3D11_RENDER_TARGET_VIEW_DESC rv = {}; rv.Format = hdr; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY; rv.Texture2DArray.FirstArraySlice = i; rv.Texture2DArray.ArraySize = 1;
      ID3D11RenderTargetView* v = 0; D->CreateRenderTargetView(cubeT, &rv, &v); float f4[4] = {(float)i}; upCB(cbC, f4, 16); fs("psCube", v, 512, 512, {}); REL(v);
    }
    C->OMSetRenderTargets(0, 0, 0); C->GenerateMips(cubeS);
}

bool R_Init(HWND w, int W, int H) {
  QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&q0); RW = W; RH = H; wnd1 = w; D3D_FEATURE_LEVEL fl;
  HRESULT h = E_FAIL;
  if (!GetEnvironmentVariableW(L"AXHD_WARP", 0, 0)) {      // the variable forces the software device, to try a very slow PC
    IDXGIFactory6* f6 = 0; IDXGIAdapter1* a = 0; if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f6))) && SUCCEEDED(f6->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&a)))) h = D3D11CreateDevice(a, D3D_DRIVER_TYPE_UNKNOWN, 0, 0, 0, 0, D3D11_SDK_VERSION, &D, &fl, &C);      // laptops: the fast card
    REL(a); REL(f6); if (FAILED(h) || fl < D3D_FEATURE_LEVEL_11_0) { REL(C); REL(D); h = D3D11CreateDevice(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &D, &fl, &C); }
  }
  if (FAILED(h) || fl < D3D_FEATURE_LEVEL_11_0) { REL(C); REL(D); h = D3D11CreateDevice(0, D3D_DRIVER_TYPE_WARP, 0, 0, 0, 0, D3D11_SDK_VERSION, &D, &fl, &C); }
  if (FAILED(h) || fl < D3D_FEATURE_LEVEL_11_0) { logf("no Direct3D 11 device %08x", (unsigned)h); return false; }
  IDXGIDevice1* dd = 0; IDXGIAdapter* ad = 0; IDXGIFactory2* f2 = 0; DXGI_ADAPTER_DESC de;
  D->QueryInterface(IID_PPV_ARGS(&dd)); dd->SetMaximumFrameLatency(1); dd->GetAdapter(&ad); ad->GetDesc(&de); ad->GetParent(IID_PPV_ARGS(&f2));
  soft = de.VendorId == 0x1414 && de.DeviceId == 0x8c;      // no graphics card: Windows draws with the processor
  DWORD_PTR pm = 0, sm0 = 0; GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm0); int cores = 0; for (; pm; pm &= pm-1) cores++;
  if (soft) { const int top = cores <= 4 ? 540 : 720; if (H > top) { W = W*top/H & ~1; H = top; RW = W; RH = H; } }
  logf("GPU: %ls, %dx%d", de.Description, W, H);
  DXGI_SWAP_CHAIN_DESC1 sd = {}; sd.Width = W; sd.Height = H; sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 3; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.Scaling = DXGI_SCALING_STRETCH;
  h = f2->CreateSwapChainForHwnd(D, w, &sd, 0, 0, &SC);
  if (FAILED(h)) { sd.BufferCount = 2; h = f2->CreateSwapChainForHwnd(D, w, &sd, 0, 0, &SC); }
  if (FAILED(h)) { sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; sd.BufferCount = 1; h = f2->CreateSwapChainForHwnd(D, w, &sd, 0, 0, &SC); }
  if (FAILED(h)) { logf("swap chain %08x", (unsigned)h); return false; }
  f2->MakeWindowAssociation(w, DXGI_MWA_NO_ALT_ENTER); REL(f2); REL(ad); REL(dd);
  SC->GetBuffer(0, IID_PPV_ARGS(&rtBack.t)); D->CreateRenderTargetView(rtBack.t, 0, &rtBack.r);
  int ms = std::max(1, g_set.msaa); UINT ql = 0;
  while (ms > 1) { D->CheckMultisampleQualityLevels(DXGI_FORMAT_R16G16B16A16_FLOAT, ms, &ql); if (ql) break; ms /= 2; }
  g_set.msaa = ms; const DXGI_FORMAT hdr = DXGI_FORMAT_R16G16B16A16_FLOAT;
  fullW = W; fullH = H; lite = std::max(soft ? cores <= 2 ? 4 : cores <= 4 ? 3 : 2 : 0, std::min(4, g_set.lite)); mkLite(); logf("targets ready, step %d, %.1f s", lite, R_Time());
  { std::map<std::string, std::future<ID3DBlob*>> m; for (const char* s : {"vsMesh", "vsSpr", "vsShadow", "vs2D", "vsFS", "psMesh", "psGlow", "ps2D", "ps2DWrap", "psText", "psImg", "psCube", "psDown", "psUp", "psDepthRes", "psDepth1", "psAO", "psAOBlur", "psFinal", "psSky", "psStereo", "psMeshL", "psSkyL"}) m[s] = std::async(std::launch::async, compile, s, s[0] == 'v' ? "vs_5_0" : "ps_5_0"); early = std::move(m); }
  for (const char* s : {"vsMesh", "vsSpr", "vsShadow", "vs2D", "vsFS"}) mkVS(s);
  for (const char* s : {"psMesh", "psGlow", "ps2D", "ps2DWrap", "psText", "psImg", "psCube", "psDown", "psUp", "psDepthRes", "psDepth1", "psAO", "psAOBlur", "psFinal", "psSky", "psStereo", "psMeshL", "psSkyL"}) mkPS(s);
  cbF = mkCB(sizeof F); cbO = mkCB(112); cbC = mkCB(16);
  D3D11_SAMPLER_DESC s = {}; s.Filter = D3D11_FILTER_ANISOTROPIC; s.MaxAnisotropy = 16; s.MaxLOD = 99;
  s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; D->CreateSamplerState(&s, &sAniso);
  s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; D->CreateSamplerState(&s, &sWrap);
  s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; D->CreateSamplerState(&s, &sWrapL); s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; D->CreateSamplerState(&s, &sLin);
  s.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT; s.ComparisonFunc = D3D11_COMPARISON_GREATER_EQUAL; D->CreateSamplerState(&s, &sCmp);
  D3D11_RASTERIZER_DESC r = {}; r.FillMode = D3D11_FILL_SOLID; r.CullMode = D3D11_CULL_NONE; r.DepthClipEnable = 1; r.MultisampleEnable = 1;
  D->CreateRasterizerState(&r, &rsNo); r.DepthClipEnable = 0; D->CreateRasterizerState(&r, &rsShadow);
  dsZ = mkDS(1, D3D11_COMPARISON_GREATER_EQUAL); dsTest = mkDS(1, D3D11_COMPARISON_GREATER_EQUAL, false); dsAlways = mkDS(1, D3D11_COMPARISON_ALWAYS); dsOff = mkDS(0, D3D11_COMPARISON_ALWAYS);
  bsOff = mkBS(0); bsAdd = mkBS(1); bsAlpha = mkBS(2);
  Img wi; wi.w = wi.h = 4; wi.p.assign(16, 0xffffffff); texWhite = mkTex(wi, 1); wi.p.assign(16, rgba(128, 128, 255)); texFlat = mkTex(wi, 1); atlNrm[3] = texFlat;
  { // procedural sky cube used for reflections and ambient light
    D3D11_TEXTURE2D_DESC d = {}; d.Width = d.Height = 512; d.MipLevels = 9; d.ArraySize = 6; d.Format = hdr; d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE; d.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE|D3D11_RESOURCE_MISC_GENERATE_MIPS;
    HR(D->CreateTexture2D(&d, 0, &cubeT)); HR(D->CreateShaderResourceView(cubeT, 0, &cubeS));
    drawCube();
  }
  logf("renderer ready, msaa %d, %.1f s", MS, R_Time()); return true;
}

// ---------------------------------------------------------------- frame
static const int txtMax = GetEnvironmentVariableW(L"AXHD_TEXT", 0, 0) ? 12 : 800;      // the variable makes it happen all the time, for a test
void R_Begin() {
  txtFrame++;
  // evict only stale text entries between frames so active HUD labels never stutter
  if ((int)txt.size() > txtMax) {
    SRV* n[8] = {}; C->PSSetShaderResources(0, 8, n);
    for (auto it = txt.begin(); it != txt.end();) {
      if (txtFrame - txtAge[it->first] > 120 || (int)txt.size() > txtMax + 200) { REL(it->second.s); txtAge.erase(it->first); it = txt.erase(it); }
      else ++it;
    }
    if (g_test) logf("text cache trimmed to %d", (int)txt.size());
  }
  cmds.clear(); dyn.clear(); views.clear(); zCleared = false; }
static void mul4(const float* a, const float* b, float* o) { float r[16]; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { r[i*4+j] = 0; for (int k = 0; k < 4; k++) r[i*4+j] += a[i*4+k]*b[k*4+j]; } memcpy(o, r, 64); }
static bool inv4(const float* m, float* o) {
  double a[4][8]; for (int i = 0; i < 4; i++) for (int j = 0; j < 8; j++) a[i][j] = j < 4 ? m[i*4+j] : (j-4 == i);
  for (int i = 0; i < 4; i++) {
    int p = i; for (int r = i; r < 4; r++) if (fabs(a[r][i]) > fabs(a[p][i])) p = r; if (fabs(a[p][i]) < 1e-30) return false;
    for (int j = 0; j < 8; j++) std::swap(a[i][j], a[p][j]); double d = a[i][i]; for (int j = 0; j < 8; j++) a[i][j] /= d;
    for (int r = 0; r < 4; r++) if (r != i) { double f = a[r][i]; for (int j = 0; j < 8; j++) a[r][j] -= f*a[i][j]; }
  }
  for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) o[i*4+j] = (float)a[i][j+4]; return true;
}
static void setObj(const Cmd& c) {
  struct { float W[16], Col[4], P[4], Mat[4]; } o; memset(&o, 0, sizeof o);
  for (int r = 0; r < 4; r++) for (int k = 0; k < 3; k++) o.W[r*4+k] = c.w.m[r*3+k];
  o.W[15] = 1; memcpy(o.Col, c.col, 12); o.Col[3] = 1; o.P[0] = (float)c.lit; o.P[1] = (float)c.atlas; o.P[2] = (float)c.blend; o.P[3] = c.baked; memcpy(o.Mat, c.mat, 16); upCB(cbO, &o, sizeof o);
}
static void drawCmd(const Cmd& c) { UINT st = sizeof(Vtx), of = 0; C->IASetVertexBuffers(0, 1, c.type == C_MESH ? &c.m->vb : &vbDyn, &st, &of); if (c.type == C_MESH) C->Draw(c.m->n, 0); else C->Draw(c.n, c.v0); }
static void texFor(const Cmd& c) { SRV* t[3] = {c.atlas < 4 && atlAlb[c.atlas].s ? atlAlb[c.atlas].s : texWhite.s, texWhite.s, c.atlas < 3 && atlNrm[c.atlas].s ? atlNrm[c.atlas].s : texFlat.s}; C->PSSetShaderResources(0, 3, t); }
static void scene3D(int first, int last, bool refl) {
  SRV* t[3] = {rtShadow.s, cubeS, refl ? 0 : rtRefl.s}; C->PSSetShaderResources(3, 3, t); C->IASetInputLayout(IL); C->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  for (int i = first; i <= last; i++) {
    const Cmd& c = cmds[i]; if (c.type == C_TEXT) continue; if (refl && ((c.type != C_MESH && c.type != C_SPR) || !c.z)) continue;
    texFor(c); setObj(c); C->OMSetBlendState(c.blend ? bsAdd : bsOff, 0, ~0u);
    if (c.type == C_2D) { C->VSSetShader(VS["vs2D"], 0, 0); C->PSSetShader(PS["ps2DWrap"], 0, 0); C->OMSetDepthStencilState(dsOff, 0); }
    else { C->VSSetShader(VS[c.type == C_SPR ? "vsSpr" : "vsMesh"], 0, 0); C->PSSetShader(PS[c.type == C_SPR ? "psGlow" : cheap() ? "psMeshL" : "psMesh"], 0, 0); C->OMSetDepthStencilState(c.z == 2 ? dsTest : c.z ? dsZ : dsAlways, 0); }
    drawCmd(c);
  }
}
static std::wstring shotPath;
void R_Screenshot(const wchar_t* p) { shotPath = p; }
static void saveShot(ID3D11Texture2D* from, const std::wstring& path) {
  D3D11_TEXTURE2D_DESC d; from->GetDesc(&d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
  ID3D11Texture2D* s = 0; if (FAILED(D->CreateTexture2D(&d, 0, &s)) || !wicInit()) return; C->CopyResource(s, from);
  D3D11_MAPPED_SUBRESOURCE m;
  if (SUCCEEDED(C->Map(s, 0, D3D11_MAP_READ, 0, &m))) {
    std::vector<u8> b(d.Width*d.Height*3);
    for (UINT y = 0; y < d.Height; y++) for (UINT x = 0; x < d.Width; x++) { u8 *p = (u8*)m.pData+y*m.RowPitch+x*4, *q = &b[(y*d.Width+x)*3]; q[0] = p[2]; q[1] = p[1]; q[2] = p[0]; }
    IWICStream* st = 0; IWICBitmapEncoder* e = 0; IWICBitmapFrameEncode* f = 0; wic->CreateStream(&st);
    if (SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) {
      wic->CreateEncoder(GUID_ContainerFormatPng, 0, &e); e->Initialize(st, WICBitmapEncoderNoCache); e->CreateNewFrame(&f, 0); f->Initialize(0); f->SetSize(d.Width, d.Height);
      WICPixelFormatGUID g = GUID_WICPixelFormat24bppBGR; f->SetPixelFormat(&g); f->WritePixels(d.Height, d.Width*3, (UINT)b.size(), b.data()); f->Commit(); e->Commit();
    }
    REL(f); REL(e); REL(st); C->Unmap(s, 0);
  }
  s->Release(); logf("screenshot %ls", path.c_str());
}
void R_DumpFrame() { dumpN = 1; }

static void shadowMatrix(const float* sd, int first, int last) {
  float lo[3] = {9,9,9}, hi[3] = {-9,-9,-9}; int nc = 0;
  auto add = [&](const float* p) { if (fabsf(p[0]-.5f) > .3f || fabsf(p[2]-.5f) > .3f) return; for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); } nc++; };
  for (int i = first; i <= last; i++) { const Cmd& c = cmds[i]; if (!c.cast) continue; if (c.type == C_MESH) add(c.w.m+9); else for (UINT j = c.v0; j < c.v0+c.n; j += 3) add(dyn[j].p); }
  float ctr[3] = {.5f, 0, .5f}, rad = .25f;
  if (nc) { float d[3]; v3sub(d, hi, lo); rad = std::min(sqrtf(dot3(d, d))/2+.015f, .25f); for (int k = 0; k < 3; k++) ctr[k] = (lo[k]+hi[k])/2; }
  float f[3] = {-sd[0],-sd[1],-sd[2]}, r[3] = {f[1], -f[0], 0}; norm3(r);
  float u[3] = {r[1]*f[2]-r[2]*f[1], r[2]*f[0]-r[0]*f[2], r[0]*f[1]-r[1]*f[0]}, s = 1/rad, tz = 1/(4*rad);
  float S[16] = {r[0]*s,u[0]*s,-f[0]*tz,0, r[1]*s,u[1]*s,-f[1]*tz,0, r[2]*s,u[2]*s,-f[2]*tz,0, -dot3(ctr,r)*s,-dot3(ctr,u)*s,dot3(ctr,f)*tz+.5f,1};
  memcpy(F.SVP, S, 64); F.Fx[3] = 1/(tz*rad*4);
}
static bool pass2 = false; static float aspect2 = 16/9.f, side2 = 1, slide = 0; static bool twoNow = false;      // the second screen
static float eyeSide = 0;      // -1 left, 1 right, 0 one picture
static void setView(const View& v) {
  const float* m = v.m; float cv[3] = {v.cam[0], v.cam[1], v.cam[2]}, shear = 0; const float* cp = cv;
  if (eyeSide != 0) {      // off-axis pair of cameras, converging on the player (in menus: on the things shown)
    float z = 0; int n = 0; auto add = [&](const float* p) { float d[3]; v3sub(d, p, v.cam); float q = dot3(d, m+6); if (q > .004f && q < 4) { z += q; n++; } };
    if (R_inLevel && (v.cam[0] || v.cam[1] || v.cam[2])) add(R_focus);
    if (!n) for (int i = v.first; i <= v.last && i < (int)cmds.size(); i++) { if (cmds[i].type == C_MESH) add(cmds[i].w.m+9); else if (cmds[i].type == C_VTX && cmds[i].n < 200) add(dyn[cmds[i].v0].p); }
    if (n) { z /= n; float e = z*.017f*g_set.depth/100*eyeSide; for (int k = 0; k < 3; k++) cv[k] += m[k]*e; shear = e/z; }
  } float fy = v.f/(fullH*.5f), fx = fy/(pass2 ? aspect2 : RW/(float)RH), zn = .0008f;   // same vertical view as the 4:3 original, wider horizontally
  memcpy(F.CamR, m, 12); memcpy(F.CamD, m+3, 12);
  float V[16] = {m[0],m[3],m[6],0, m[1],m[4],m[7],0, m[2],m[5],m[8],0, 0,0,0,1}; for (int k = 0; k < 3; k++) V[12+k] = -dot3(cp, m+3*k);
  float P[16] = {fx,0,0,0, 0,-fy,0,0, fx*shear+slide,0,0,1, 0,0,zn,0}; mul4(V, P, F.VP); inv4(F.VP, F.IVP); memcpy(F.Cam, cp, 12); F.Cam[3] = R_Time();
  float sd[3] = {v.sun[0], v.sun[1], v.sun[2]}; if (dot3(sd, sd) < 1e-6f) { sd[0] = -.5f; sd[1] = .7f; sd[2] = -.5f; } norm3(sd); memcpy(F.Sun, sd, 12); F.Sun[3] = v.amb;
  float scr[4] = {(float)RW, (float)RH, 1.f/RW, 1.f/RH}; memcpy(F.Screen, scr, 16); F.Opt[0] = 1; F.Opt[1] = 1; F.Opt[2] = R_PlaneY; F.Opt[3] = 1; F.Fx[0] = 1.f/rtShadow.w; F.Fx[1] = 0; F.Fx[2] = 1;
  shadowMatrix(sd, v.first, v.last); upCB(cbF, &F, sizeof F);
}
// ---------------------------------------------------------------- second screen
static HWND wnd2; static IDXGISwapChain1* SC2; static RT rtBack2;
static LRESULT CALLBACK proc2(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE; if (m == WM_SETCURSOR) { SetCursor(0); return 1; } if (m == WM_CLOSE) return 0; return DefWindowProcW(w, m, a, b); }
bool R_SecondMonitor(RECT* out) {
  struct Q { HMONITOR own; RECT me, r; int best; } q = {MonitorFromWindow(wnd1, MONITOR_DEFAULTTOPRIMARY), {}, {}, 1 << 30}; MONITORINFO mi = {sizeof mi}; GetMonitorInfoW(q.own, &mi); q.me = mi.rcMonitor;
  EnumDisplayMonitors(0, 0, [](HMONITOR h, HDC, LPRECT r, LPARAM p) -> BOOL { Q& q = *(Q*)p; if (h != q.own) { int d = abs((r->left+r->right)-(q.me.left+q.me.right))+abs((r->top+r->bottom)-(q.me.top+q.me.bottom)); if (d < q.best) { q.best = d; q.r = *r; } } return TRUE; }, (LPARAM)&q);
  if (q.best == 1 << 30) return false; side2 = q.r.left+q.r.right < q.me.left+q.me.right ? -1.f : 1.f; if (out) *out = q.r; return true;
}
static bool openSecond() {      // false: there is no second screen, or it cannot be used
  static bool bad = false; RECT r; if (bad) return false;
  if (wnd2) { if (!IsWindowVisible(wnd2)) ShowWindow(wnd2, SW_SHOWNOACTIVATE); return true; }
  if (!R_SecondMonitor(&r)) { if (!g_test) { logf("no second screen"); bad = true; return false; } r = {0, 0, RW, RH}; side2 = -1; }
  if (g_test) OffsetRect(&r, -20000-r.left, -20000-r.top); int w = r.right-r.left, h = r.bottom-r.top; aspect2 = w/(float)h;
  WNDCLASSW wc = {}; wc.lpfnWndProc = proc2; wc.hInstance = GetModuleHandleW(0); wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); wc.lpszClassName = L"AirXonixHDSecond"; RegisterClassW(&wc);
  wnd2 = CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW, wc.lpszClassName, L"AirXonix HD", WS_POPUP, r.left, r.top, w, h, 0, 0, wc.hInstance, 0);
  IDXGIDevice* dd = 0; IDXGIAdapter* ad = 0; IDXGIFactory2* f2 = 0; D->QueryInterface(IID_PPV_ARGS(&dd)); dd->GetAdapter(&ad); ad->GetParent(IID_PPV_ARGS(&f2));
  DXGI_SWAP_CHAIN_DESC1 sd = {}; sd.Width = RW; sd.Height = RH; sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.Scaling = DXGI_SCALING_STRETCH;
  HRESULT e = wnd2 ? f2->CreateSwapChainForHwnd(D, wnd2, &sd, 0, 0, &SC2) : E_FAIL; if (SUCCEEDED(e)) f2->MakeWindowAssociation(wnd2, DXGI_MWA_NO_ALT_ENTER|DXGI_MWA_NO_WINDOW_CHANGES); REL(f2); REL(ad); REL(dd);
  if (FAILED(e)) { logf("second screen %08x", (unsigned)e); bad = true; if (wnd2) DestroyWindow(wnd2); wnd2 = 0; return false; }
  SC2->GetBuffer(0, IID_PPV_ARGS(&rtBack2.t)); D->CreateRenderTargetView(rtBack2.t, 0, &rtBack2.r); ShowWindow(wnd2, SW_SHOWNOACTIVATE); logf("second screen %dx%d at %ld,%ld", w, h, r.left, r.top); return true;
}
void R_Pump() { MSG m; if (wnd2) while (PeekMessageW(&m, wnd2, 0, 0, PM_REMOVE)) DispatchMessageW(&m); }
static void renderEye(ID3D11RenderTargetView* target, int last, bool has3) {
  const float zero[4] = {};
  C->ClearRenderTargetView(rtMS.r, zero); C->ClearDepthStencilView(rtDepthMS.d, D3D11_CLEAR_DEPTH, 0, 0);
  auto toMain = [&] { C->OMSetRenderTargets(0, 0, 0); C->PSSetShaderResources(0, 8, nul); C->OMSetRenderTargets(1, &rtMS.r, rtDepthMS.d); vp(RW, RH); };
  if (views.size()) views.back().last = last;
  if (views.empty()) { View v = {}; v.m[0] = v.m[4] = v.m[8] = 1; v.f = RH*2/3.f; v.sun[1] = 1; setView(v); toMain(); scene3D(0, last, false); }
  const bool alone = pass2 && R_inLevel;      // the second screen shows the field only, without read-outs and menus
  // in a level the pause menu (a view at the origin) goes last, so that nothing of the field covers it
  std::vector<size_t> order; bool moved = false; auto overlay = [&](const View& v) { return R_inLevel && v.cam[0] == 0 && v.cam[1] == 0 && v.cam[2] == 0; };
  for (size_t i = 0; i < views.size(); i++) if (!overlay(views[i])) order.push_back(i);
  for (size_t i = 0; i < views.size(); i++) if (overlay(views[i])) { moved = true; if (!alone) order.push_back(i); }
  for (size_t k = 0; k < order.size(); k++) {
    View v = views[order[k]];
    if (alone && (g_set.dual == 1 || G_CamWeight() >= .5f)) {      // next to a 3D view: the whole field from above
      memcpy(v.cam, v.cam0, sizeof v.cam); memcpy(v.m, v.m0, sizeof v.m); v.f = v.f0; G_Camera(v.cam, v.m, &v.f, true);
    }
    const bool field = twoNow && R_inLevel && g_set.dual == 2 && !overlay(views[order[k]]); slide = 0;
    if (field && !pass2) slide = side2*(1-G_CamWeight());      // one picture over both screens: its middle is where they meet
    if (field && pass2 && G_CamWeight() < .5f) slide = -side2;
    setView(v); bool cast = false; v.floor = false;
    for (int i = v.first; i <= v.last; i++) { cast |= cmds[i].cast; v.floor |= cmds[i].type == C_VTX && cmds[i].lit; }
    if (k == 0) { toMain(); if (v.first > 0) scene3D(0, v.first-1, false); if (v.floor) { C->OMSetDepthStencilState(dsOff, 0); C->OMSetBlendState(bsOff, 0, ~0u); C->VSSetShader(VS["vsFS"], 0, 0); C->PSSetShader(PS[cheap() ? "psSkyL" : "psSky"], 0, 0); C->PSSetShaderResources(4, 1, &cubeS); C->IASetInputLayout(0); C->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); C->Draw(3, 0); } }
    C->PSSetShaderResources(0, 8, nul); C->OMSetRenderTargets(0, 0, rtShadow.d); C->ClearDepthStencilView(rtShadow.d, D3D11_CLEAR_DEPTH, 0, 0);
    if (cast && lite < 4) {      // the last step goes without shadows
      vp(rtShadow.w, rtShadow.h); C->RSSetState(rsShadow); C->OMSetBlendState(bsOff, 0, ~0u);
      C->IASetInputLayout(IL); C->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); C->VSSetShader(VS["vsShadow"], 0, 0); C->PSSetShader(0, 0, 0); C->OMSetDepthStencilState(dsZ, 0);
      for (int i = v.first; i <= v.last; i++) if (cmds[i].cast) { setObj(cmds[i]); drawCmd(cmds[i]); }
      C->RSSetState(rsNo);
    }
    if (v.floor && !cheap()) {   // mirror image of the actors for the polished floor
      FrameCB K = F; float M[16] = {1,0,0,0, 0,-1,0,0, 0,0,1,0, 0,2*F.Opt[2],0,1}; mul4(M, F.VP, F.VP); F.Opt[3] = -1; F.Cam[1] = 2*F.Opt[2]-F.Cam[1]; upCB(cbF, &F, sizeof F);
      C->OMSetRenderTargets(1, &rtRefl.r, rtReflD.d); C->ClearRenderTargetView(rtRefl.r, zero); C->ClearDepthStencilView(rtReflD.d, D3D11_CLEAR_DEPTH, 0, 0); vp(rtRefl.w, rtRefl.h); scene3D(v.first, v.last, true);
      C->OMSetRenderTargets(0, 0, 0); C->PSSetShaderResources(0, 8, nul); C->GenerateMips(rtRefl.s); F = K; F.Fx[1] = 1; upCB(cbF, &F, sizeof F);
    }
    toMain(); if (k && !(moved && !memcmp(views[order[k]].cam, views[order[k-1]].cam, 12))) C->ClearDepthStencilView(rtDepthMS.d, D3D11_CLEAR_DEPTH, 0, 0);
    scene3D(v.first, v.last, false);
  }
  C->OMSetRenderTargets(0, 0, 0); C->PSSetShaderResources(0, 8, nul); if (MS > 1) C->ResolveSubresource(rtHDR.t, 0, rtMS.t, 0, DXGI_FORMAT_R16G16B16A16_FLOAT);
  C->OMSetDepthStencilState(dsOff, 0); C->OMSetBlendState(bsOff, 0, ~0u); float f4[4] = {}; if (cheap()) has3 = false; F.Fx[2] = has3 ? 1.f : 0.f; upCB(cbF, &F, sizeof F);
  if (has3) {
    f4[0] = 2; upCB(cbC, f4, 16); fs(MS > 1 ? "psDepthRes" : "psDepth1", rtDepth.r, rtDepth.w, rtDepth.h, {0, 0, 0, rtDepthMS.s}); fs("psAO", rtAO.r, rtAO.w, rtAO.h, {0, 0, 0, 0, rtDepth.s});
    f4[0] = 1.f/rtAO.w; f4[1] = 0; upCB(cbC, f4, 16); fs("psAOBlur", rtAO2.r, rtAO.w, rtAO.h, {0, 0, rtAO.s, 0, rtDepth.s});
    f4[0] = 0; f4[1] = 1.f/rtAO.h; upCB(cbC, f4, 16); fs("psAOBlur", rtAO.r, rtAO.w, rtAO.h, {0, 0, rtAO2.s, 0, rtDepth.s});
  }
  if (!cheap()) {
  for (int i = 0; i < 7; i++) { f4[0] = i == 0 ? 1.f : 0.f; upCB(cbC, f4, 16); fs("psDown", bloom[i].r, bloom[i].w, bloom[i].h, {i ? bloom[i-1].s : rtHDR.s}); }
  f4[1] = 1; upCB(cbC, f4, 16); C->OMSetBlendState(bsAdd, 0, ~0u); for (int i = 5; i >= 0; i--) fs("psUp", bloom[i].r, bloom[i].w, bloom[i].h, {bloom[i+1].s}); C->OMSetBlendState(bsOff, 0, ~0u);
  }
  fs("psFinal", target, fullW, fullH, {rtHDR.s, cheap() ? 0 : bloom[0].s, cheap() ? 0 : rtAO.s});
  C->IASetInputLayout(IL); C->VSSetShader(VS["vs2D"], 0, 0);
  for (int i = 0; i < (int)cmds.size() && !alone; i++) {
    const Cmd& c = cmds[i];
    if (c.type == C_TEXT) { C->PSSetShaderResources(0, 1, &c.tex); C->PSSetShader(PS[c.lit ? "psImg" : "psText"], 0, 0); C->OMSetBlendState(bsAlpha, 0, ~0u); }
    else if (c.type == C_2D && i > last) { texFor(c); C->PSSetShader(PS["ps2D"], 0, 0); C->OMSetBlendState(c.blend ? bsAdd : bsOff, 0, ~0u); }
    else continue;
    drawCmd(c);
  }
}
// Another window has the keyboard. The game used to stop here with its last picture over the whole screen, which looked like a crash.
void R_Away() {
  if (cmds.empty() || IsIconic(wnd1)) return; size_t nc = cmds.size(), nd = dyn.size(); int h = RH/18; R_TextAt(g_set.hebrew ? L"המשחק מושהה. לחצו כאן כדי להמשיך" : L"The game is paused. Click here to go on", RW*.5f, RH*.44f, h, 0xffffff, 1, 1);
  away = true; R_End(); away = false; cmds.resize(nc); dyn.resize(nd);
}
static void sized(bool on) { RW = on ? rtMS.w : fullW; RH = on ? rtMS.h : fullH; }      // the 3D picture may be smaller than the screen
static void renderSecond(int last, bool has3) {
  // an extra view costs as much as the main one: above 1200 lines it is drawn at two thirds of the size. One board over both screens stays sharp.
  if (lite || !R_inLevel || RH <= 1200 || (g_set.dual == 2 && G_CamWeight() < .5f)) { renderEye(rtBack2.r, last, has3); return; }
  static RT low[16]; static int LW, LH; RT* all[16] = {&rtMS, &rtHDR, &rtDepthMS, &rtDepth, &rtAO, &rtAO2, &rtRefl, &rtReflD}, keep[16]; for (int i = 0; i < 7; i++) all[8+i] = &bloom[i]; all[15] = 0;
  int w = RW, h = RH; for (int i = 0; i < 15; i++) keep[i] = *all[i];
  if (!low[0].r) { LW = RW*2/3 & ~1; LH = RH*2/3 & ~1; mkTargets(LW, LH); for (int i = 0; i < 15; i++) low[i] = *all[i]; }
  for (int i = 0; i < 15; i++) *all[i] = low[i]; RW = LW; RH = LH; renderEye(rtBack2.r, last, has3); RW = w; RH = h; for (int i = 0; i < 15; i++) *all[i] = keep[i];
}
// A PC that cannot keep up gets a lighter picture, step by step. Text and read-outs stay at full size.

static void watchSpeed() {
  static double last = 0; static int n = 0, slow = 0, bad = 0, skip = 10; if (away) { skip = 10; n = slow = bad = 0; } static float sum = 0, before = 0; LARGE_INTEGER q; QueryPerformanceCounter(&q); double now = q.QuadPart/(double)qf.QuadPart; float dt = (float)(now-last); last = now;
  if (dt > 3 || skip > 0) { skip -= dt > .1f ? 3 : 1; return; }      // loading, or back from the background
  n++; sum += dt; slow += dt > 1/38.f; if (sum < 1 || n < 4) return; float avg = sum/n; bad = slow*2 > n ? bad+1 : 0; n = slow = 0; sum = 0;
  if (bad < 2 || lite >= 4) return; bad = 0; if (before > 0 && avg > before*.9f) return;      // the last step did not help: the card is not what is slow
  before = avg; lite = std::min(4, lite+(avg > .09f ? 2 : 1)); mkLite(); g_set.lite = lite; SaveSettings(); skip = 5; logf("slow (%.0f ms a frame): picture lightened to step %d", avg*1000, lite);
}
static void lost(HRESULT h) {
  if (h != DXGI_ERROR_DEVICE_REMOVED && h != DXGI_ERROR_DEVICE_RESET) return; logf("graphics device lost %08x, reason %08x", (unsigned)h, (unsigned)D->GetDeviceRemovedReason());
  g_set.lite = std::min(4, lite+1); SaveSettings(); ShowWindow(wnd1, SW_HIDE); if (wnd2) ShowWindow(wnd2, SW_HIDE);
  MessageBoxW(0, g_set.hebrew ? L"כרטיס המסך הפסיק להגיב והתאפס.\nהפעילו את המשחק שוב. הגרפיקה תהיה קלה יותר." : L"The graphics card stopped responding and was reset.\nPlease start the game again. The graphics will be lighter.", L"AirXonix HD", MB_ICONWARNING|MB_TOPMOST|(g_set.hebrew ? MB_RTLREADING|MB_RIGHT : 0)); ExitProcess(1);
}
void R_End() {
  if (g_lastFrame) watchSpeed(); g_lastFrame = GetTickCount();
  int last = -1; bool has3 = false;
  for (int i = 0; i < (int)cmds.size(); i++) if (cmds[i].type <= C_SPR) { last = i; has3 = true; }
  if (last < 0) for (int i = 0; i < (int)cmds.size(); i++) if (cmds[i].type == C_2D && cmds[i].lit) last = i;
  if (dumpN) {
    dumpN = 0; for (auto& v : views) logf("view first %d cam %.4f %.4f %.4f fwd %.2f %.2f %.2f f %.0f sun %.2f %.2f %.2f amb %.2f", v.first, v.cam[0], v.cam[1], v.cam[2], v.m[6], v.m[7], v.m[8], v.f, v.sun[0], v.sun[1], v.sun[2], v.amb); logf("frame: %d cmds, last3d %d, cam %.4f %.4f %.4f fade %.2f", (int)cmds.size(), last, G(float, gm::CAMPOS), G(float, gm::CAMPOS+4), G(float, gm::CAMPOS+8), G(float, gm::FADE));
    for (auto& c : cmds) { const float* p = c.type == C_MESH ? c.w.m+9 : dyn[c.v0].p; logf(" t%d z%d b%d a%d lit%d n%u col %.2f %.2f %.2f pos %.4f %.4f %.4f l %.2f", c.type, c.z, c.blend, c.atlas, c.lit, c.type == C_MESH ? c.m->n : c.n, c.col[0], c.col[1], c.col[2], p[0], p[1], p[2], c.type == C_MESH ? 0 : dyn[c.v0].c[0]); if (c.type != C_MESH) logf("    uv %.3f %.3f", dyn[c.v0].uv[0], dyn[c.v0].uv[1]); if (c.type == C_MESH) logf("    m %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f", c.w.m[0], c.w.m[1], c.w.m[2], c.w.m[3], c.w.m[4], c.w.m[5], c.w.m[6], c.w.m[7], c.w.m[8]); }
    float* q = GA(float, gm::CAMMAT); logf("cam p %.4f %.4f %.4f m %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f f %.1f hero %.4f %.4f %.4f kill %d", GA(float, gm::CAMPOS)[0], GA(float, gm::CAMPOS)[1], GA(float, gm::CAMPOS)[2], q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7], q[8], G(float, 0x534c70), GA(float, 0x576e98)[0], GA(float, 0x576e98)[1], GA(float, 0x576e98)[2], G(int, 0x576f10));
  }
  if (dyn.size()) {
    if (vbCap < dyn.size()) { REL(vbDyn); vbCap = (UINT)dyn.size()*3/2+6000; D3D11_BUFFER_DESC b = {vbCap*(UINT)sizeof(Vtx), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE}; HR(D->CreateBuffer(&b, 0, &vbDyn)); }
    D3D11_MAPPED_SUBRESOURCE mm; if (SUCCEEDED(C->Map(vbDyn, 0, D3D11_MAP_WRITE_DISCARD, 0, &mm))) { memcpy(mm.pData, dyn.data(), dyn.size()*sizeof(Vtx)); C->Unmap(vbDyn, 0); }
  }
  setSamplers(); C->PSSetShaderResources(0, 8, nul); C->RSSetState(rsNo);
  if (moodNew != moodNow) { moodNow = moodNew; drawCube(); }
  if (g_set.stereo && !rtEye[0].r) for (RT& e : rtEye) e = mkRT(RW, RH, DXGI_FORMAT_R8G8B8A8_UNORM);
  twoNow = g_set.dual && openSecond();
  if (g_set.stereo) {
    sized(true); for (int e = 0; e < 2; e++) { eyeSide = e ? 1.f : -1.f; renderEye(rtEye[e].r, last, has3); }
    sized(false); eyeSide = 0; C->OMSetRenderTargets(0, 0, 0); C->OMSetDepthStencilState(dsOff, 0); C->OMSetBlendState(bsOff, 0, ~0u); float f4[4] = {(float)g_set.stereo}; upCB(cbC, f4, 16); fs("psStereo", rtBack.r, RW, RH, {rtEye[0].s, rtEye[1].s});
  } else { sized(true); renderEye(rtBack.r, last, has3); sized(false); }
  const bool two = twoNow; if (!two && wnd2 && IsWindowVisible(wnd2)) ShowWindow(wnd2, SW_HIDE);
  if (two) { setSamplers(); C->RSSetState(rsNo); pass2 = true; sized(true); renderSecond(last, has3); sized(false); pass2 = false; }
  if (shotPath.size()) { saveShot(rtBack.t, shotPath); if (two && g_test) saveShot(rtBack2.t, shotPath+L"_2.png"); shotPath.clear(); }
  if (two) SC2->Present(0, 0);
  lost(SC->Present(g_set.vsync && !g_test ? 1 : 0, 0));
}
