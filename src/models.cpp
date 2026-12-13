// Models built in code: the selectable heroes, new enemies, obstacles and power-ups.
#include "models.h"
#include <math.h>
#include <algorithm>
static const float PI = 3.14159265f;

struct Build {
  std::vector<Vtx> v; float col[3] = {1, 1, 1}, metal = 0, rough = .3f, glow = 0; M34 T = M34::id();
  Build& mat(uint32_t c, float r = .3f, float m = 0, float g = 0) { col[0] = ((c >> 16) & 255)/255.f; col[1] = ((c >> 8) & 255)/255.f; col[2] = (c & 255)/255.f; rough = r; metal = m; glow = g; return *this; }
  void at(float x = 0, float y = 0, float z = 0, float rx = 0, float ry = 0, float rz = 0) { T = place(x, y, z, rx, ry, rz, 1); }
  Vtx vert(const float* p, const float* n) {
    Vtx o; const float* m = T.m; for (int k = 0; k < 3; k++) { o.p[k] = p[0]*m[k]+p[1]*m[3+k]+p[2]*m[6+k]+m[9+k]; o.n[k] = n[0]*m[k]+n[1]*m[3+k]+n[2]*m[6+k]; }
    o.uv[0] = metal; o.uv[1] = rough; o.c[0] = col[0]; o.c[1] = col[1]; o.c[2] = col[2]; o.c[3] = 1+glow; return o;
  }
  template <class F> void grid(int U, int W, F f) {      // f(u, w, p, n) with u, w in 0..1
    if (R_Soft()) { if (U > 8) U = std::max(8, U*2/5); if (W > 6) W = std::max(6, W*2/5 & ~1); }      // without a graphics card every triangle counts
    std::vector<Vtx> g; for (int j = 0; j <= W; j++) for (int i = 0; i <= U; i++) { float p[3], n[3]; f(i/(float)U, j/(float)W, p, n); float l = sqrtf(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]); if (l > 1e-5f && l < 1e9f) for (float& q : n) q /= l; else { n[0] = n[2] = 0; n[1] = p[1] < 0 ? -1.f : 1.f; } g.push_back(vert(p, n)); }
    for (int j = 0; j < W; j++) for (int i = 0; i < U; i++) { int a = j*(U+1)+i, b = a+1, c = a+U+1, d = c+1; for (int k : {a, b, d, a, d, c}) v.push_back(g[k]); }
  }
  // superellipsoid: e = 1 ellipsoid, towards 0 a rounded box
  void ell(float x, float y, float z, float rx, float ry, float rz, float e = 1, int q = 36) {
    auto pw = [](float s, float ex) { return (s < 0 ? -1 : 1)*powf(fabsf(s), ex); };
    grid(q, q*2/3, [&](float u, float w, float* p, float* n) {
      float a = u*2*PI, b = (w-.5f)*PI, cb = cosf(b), sb = sinf(b), ca = cosf(a), sa = sinf(a);
      p[0] = x+rx*pw(cb, e)*pw(ca, e); p[1] = y+ry*pw(sb, e); p[2] = z+rz*pw(cb, e)*pw(sa, e);
      n[0] = pw(cb, 2-e)*pw(ca, 2-e)/rx; n[1] = pw(sb, 2-e)/ry; n[2] = pw(cb, 2-e)*pw(sa, 2-e)/rz;
    });
  }
  // lathe around the Y axis: profile of r(y) given by points
  void lathe(std::vector<std::pair<float, float>> pr, int q = 48) {
    int n = (int)pr.size(); for (int s = 0; s+1 < n; s++) {
      float r0 = pr[s].first, y0 = pr[s].second, r1 = pr[s+1].first, y1 = pr[s+1].second, nx = y1-y0, ny = r0-r1;
      grid(q, 1, [&](float u, float w, float* p, float* o) { float a = u*2*PI, r = r0+(r1-r0)*w; p[0] = r*cosf(a); p[1] = y0+(y1-y0)*w; p[2] = r*sinf(a); o[0] = nx*cosf(a); o[1] = ny; o[2] = nx*sinf(a); });
    }
  }
  void cap(float ax, float ay, float az, float bx, float by, float bz, float r0, float r1, int q = 20) {    // tapered capsule
    float d[3] = {bx-ax, by-ay, bz-az}, L = sqrtf(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]); if (L < 1e-6f) return; for (float& k : d) k /= L;
    float h[3] = {fabsf(d[1]) < .9f ? 0.f : 1.f, fabsf(d[1]) < .9f ? 1.f : 0.f, 0}, s[3] = {d[1]*h[2]-d[2]*h[1], d[2]*h[0]-d[0]*h[2], d[0]*h[1]-d[1]*h[0]}, l = sqrtf(s[0]*s[0]+s[1]*s[1]+s[2]*s[2]); for (float& k : s) k /= l;
    float t[3] = {d[1]*s[2]-d[2]*s[1], d[2]*s[0]-d[0]*s[2], d[0]*s[1]-d[1]*s[0]};
    grid(q, 14, [&](float u, float w, float* p, float* n) {
      float a = u*2*PI, b = w < .5f ? -PI/2+w*PI : (w-.5f)*PI, r = w < .5f ? r0 : r1, o = w < .5f ? 0 : L; if (w > .49f && w < .51f) { b = 0; r = r0; o = 0; } float cb = cosf(b), sb = sinf(b);
      for (int k = 0; k < 3; k++) { n[k] = (s[k]*cosf(a)+t[k]*sinf(a))*cb+d[k]*sb; p[k] = (&ax)[0]*0+(k == 0 ? ax : k == 1 ? ay : az)+d[k]*o+n[k]*r; }
    });
    grid(q, 1, [&](float u, float w, float* p, float* n) { float a = u*2*PI, r = r0+(r1-r0)*w; for (int k = 0; k < 3; k++) { n[k] = s[k]*cosf(a)+t[k]*sinf(a); p[k] = (k == 0 ? ax : k == 1 ? ay : az)+d[k]*L*w+n[k]*r; } });
  }
  void tor(float y, float R, float r, int q = 48) { grid(q, 14, [&](float u, float w, float* p, float* n) { float a = u*2*PI, b = w*2*PI; n[0] = cosf(a)*cosf(b); n[1] = sinf(b); n[2] = sinf(a)*cosf(b); p[0] = cosf(a)*R+n[0]*r; p[1] = y+n[1]*r; p[2] = sinf(a)*R+n[2]*r; }); }
  int done() { int id = R_CreateMesh(v); v.clear(); T = M34::id(); return id; }
};

M34 place(float x, float y, float z, float rx, float ry, float rz, float s) {
  float cx = cosf(rx), sx = sinf(rx), cy = cosf(ry), sy = sinf(ry), cz = cosf(rz), sz = sinf(rz);
  // row vectors: roll, then pitch, then yaw
  float Z[9] = {cz, sz, 0, -sz, cz, 0, 0, 0, 1}, X[9] = {1, 0, 0, 0, cx, sx, 0, -sx, cx}, Y[9] = {cy, 0, -sy, 0, 1, 0, sy, 0, cy}, A[9]; M34 r;
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { A[i*3+j] = 0; for (int k = 0; k < 3; k++) A[i*3+j] += Z[i*3+k]*X[k*3+j]; }
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float q = 0; for (int k = 0; k < 3; k++) q += A[i*3+k]*Y[k*3+j]; r.m[i*3+j] = q*s; }
  r.m[9] = x; r.m[10] = y; r.m[11] = z; return r;
}
M34 mulM(const M34& a, const M34& b) {     // a first, then b
  M34 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) r.m[i*3+j] = a.m[i*3]*b.m[j]+a.m[i*3+1]*b.m[3+j]+a.m[i*3+2]*b.m[6+j]+(i == 3 ? b.m[9+j] : 0); return r;
}

Models M;
static void rotorBlades(Build& b, int n, float L, uint32_t c) { for (int i = 0; i < n; i++) { float a = i*2*PI/n; b.at(0, 0, 0, 0, a, 0); b.mat(c, .25f, .2f).ell(L*.52f, 0, 0, L*.5f, .025f, .13f, .7f, 20); b.mat(0xffd040, .3f).ell(L*.94f, 0, 0, L*.08f, .028f, .132f, .7f, 14); } b.at(); b.mat(0x303640, .2f, 1).ell(0, .02f, 0, .13f, .1f, .13f); }
static void eye(Build& b, float x, float y, float z, float r, uint32_t iris) { b.mat(0xffffff, .12f).ell(x, y, z, r, r, r, 1, 24); b.mat(iris, .1f).ell(x, y+r*.1f, z+r*.48f, r*.62f, r*.62f, r*.6f, 1, 20); b.mat(0x080808, .05f).ell(x, y+r*.12f, z+r*.78f, r*.36f, r*.38f, r*.34f, 1, 16); b.mat(0xffffff, .1f, 0, .9f).ell(x+r*.2f, y+r*.36f, z+r*1.03f, r*.11f, r*.11f, r*.06f, 1, 10); }

void buildModels() {
  Build b; int m; auto& H = M.hero; H.assign(HEROES, {});
  // 1 robot
  b.mat(0xcfd8e6, .22f, .85f).ell(0, 0, 0, .72f, .62f, .6f, .45f); b.mat(0x2f6fe0, .2f, .3f).ell(0, .02f, .1f, .56f, .42f, .56f, .4f); b.mat(0x20e0ff, .1f, 0, .9f).ell(0, .05f, .62f, .17f, .17f, .08f);
  b.mat(0xe8eef6, .2f, .7f).ell(0, .92f, .05f, .58f, .40f, .48f, .4f); b.mat(0x10141c, .08f).ell(0, .95f, .36f, .47f, .25f, .22f, .45f); for (int s : {-1, 1}) { b.mat(0x40ffd0, .1f, 0, 1).ell(s*.19f, .98f, .56f, .1f, .12f, .06f); b.mat(0x2f6fe0, .2f, .4f).ell(s*.63f, .92f, .05f, .1f, .2f, .2f); b.mat(0x9aa6b8, .25f, 1).cap(s*.7f, .22f, 0, s*1.02f, -.2f, .2f, .13f, .13f); b.mat(0xffb020, .3f).ell(s*1.06f, -.3f, .28f, .2f, .18f, .2f, .7f); b.mat(0x59637a, .25f, 1).cap(s*.4f, -.5f, -.05f, s*.45f, -.85f, -.05f, .2f, .26f); b.mat(0xff9020, .2f, 0, 1).ell(s*.46f, -1.1f, -.05f, .17f, .26f, .17f); }
  b.mat(0x8a94a6, .3f, 1).cap(0, 1.28f, 0, 0, 1.6f, 0, .035f, .025f); b.mat(0xff2020, .2f, 0, 1).ell(0, 1.68f, 0, .11f, .11f, .11f); m = b.done(); H[1] = {{m, 0}};
  // 2 bee
  for (int i = 0; i < 7; i++) { float z = .35f-i*.21f, r = .72f*sqrtf(std::max(.05f, 1-(z+.25f)*(z+.25f)/1.05f)); b.mat(i & 1 ? 0x1a1410 : 0xffc414, .28f).ell(0, 0, z, r, r*.95f, .17f, 1, 30); }
  b.mat(0xffcf30, .3f).ell(0, .12f, .72f, .52f, .5f, .46f); eye(b, -.26f, .28f, 1.02f, .22f, 0x3070e0); eye(b, .26f, .28f, 1.02f, .22f, 0x3070e0); b.mat(0xb01830, .3f).ell(0, -.1f, 1.14f, .16f, .06f, .06f); b.mat(0x201810, .3f).cap(0, 0, -1.15f, 0, 0, -1.55f, .1f, .01f);
  for (int s : {-1, 1}) { b.mat(0x201810, .3f).cap(s*.16f, .52f, .85f, s*.36f, .98f, 1.1f, .035f, .03f); b.ell(s*.37f, 1.02f, 1.12f, .1f, .1f, .1f); for (int k = 0; k < 3; k++) b.cap(s*.4f, -.45f, .3f-k*.35f, s*.62f, -.85f, .35f-k*.38f, .05f, .03f); } m = b.done(); H[2].push_back({m, 0});
  b.mat(0xd8f2ff, .06f, .25f, .12f).ell(.85f, 0, -.05f, .85f, .02f, .42f); b.ell(.6f, 0, -.6f, .58f, .02f, .3f); m = b.done(); H[2].push_back({m, 2}); H[2].push_back({m, 3});
  // 3 cat in a flying cup
  b.mat(0xe23a68, .12f).lathe({{.0f, -.95f}, {.45f, -.92f}, {.85f, -.62f}, {1.06f, -.2f}, {1.1f, .02f}, {1.0f, .02f}, {.9f, -.2f}}); b.mat(0xffe9b0, .2f).tor(.02f, 1.06f, .07f); b.mat(0xffd050, .2f, 0, .9f).tor(-.75f, .62f, .05f);
  b.mat(0xf08a28, .55f).ell(0, .62f, .05f, .72f, .62f, .62f); for (int s : {-1, 1}) { b.mat(0xf08a28, .55f).cap(s*.46f, 1.0f, .05f, s*.62f, 1.46f, .05f, .24f, .04f); b.mat(0xffb8b0, .6f).cap(s*.47f, 1.02f, .17f, s*.61f, 1.38f, .13f, .15f, .02f); eye(b, s*.28f, .74f, .56f, .2f, 0x30b040); b.mat(0xfff4e4, .6f).ell(s*.14f, .44f, .62f, .18f, .14f, .12f); for (int k = -1; k < 2; k++) b.mat(0xffffff, .4f).cap(s*.2f, .46f+k*.04f, .7f, s*.92f, .5f+k*.16f, .74f, .014f, .006f, 8); b.mat(0xfff4e4, .6f).ell(s*.6f, .06f, .82f, .2f, .15f, .2f); }
  for (int k = -1; k < 2; k++) b.mat(0x9a4a10, .55f).ell(k*.18f, 1.16f-fabsf(k*.06f), .2f, .05f, .16f, .3f); b.mat(0xff5070, .3f).ell(0, .54f, .74f, .08f, .06f, .05f); m = b.done(); H[3] = {{m, 0}};
  b.mat(0xf08a28, .55f).cap(0, .1f, -.8f, .1f, .8f, -1.15f, .13f, .12f); b.mat(0xfff4e4, .55f).ell(.12f, .95f, -1.2f, .14f, .22f, .14f); m = b.done(); H[3].push_back({m, 4});
  // 4 flying saucer
  b.mat(0xbfc8d8, .16f, 1).lathe({{0, -.42f}, {.5f, -.4f}, {1.05f, -.16f}, {1.4f, .0f}, {1.05f, .18f}, {.6f, .32f}, {.5f, .3f}}, 64); b.mat(0x7a2ad0, .2f, .4f).tor(0, 1.36f, .08f, 64); b.mat(0x50ff90, .2f, 0, 1).ell(0, -.42f, 0, .34f, .1f, .34f); m = b.done(); H[4].push_back({m, 0});
  for (int i = 0; i < 10; i++) { float a = i*PI/5; b.mat(i & 1 ? 0xffe040 : 0xff40a0, .2f, 0, 1).ell(1.04f*cosf(a), .2f, 1.04f*sinf(a), .1f, .07f, .1f, 1, 12); } m = b.done(); H[4].push_back({m, 5});
  b.mat(0x6fe04a, .35f).ell(0, .78f, 0, .42f, .48f, .38f); b.ell(0, .3f, 0, .26f, .3f, .2f); for (int s : {-1, 1}) { b.mat(0x05080a, .04f).at(s*.18f, .8f, .31f, 0, 0, s*.5f); b.ell(0, 0, 0, .13f, .2f, .09f); b.at(); b.mat(0x6fe04a, .35f).cap(s*.16f, 1.18f, 0, s*.3f, 1.5f, .06f, .035f, .025f); b.mat(0xffe040, .2f, 0, 1).ell(s*.31f, 1.55f, .07f, .08f, .08f, .08f); } m = b.done(); H[4].push_back({m, 0});
  // 5 helicopter
  b.mat(0xe0281c, .14f).ell(0, 0, .12f, .62f, .58f, .85f); b.mat(0x163a66, .04f, .5f).ell(0, .12f, .52f, .5f, .42f, .52f); b.mat(0xe0281c, .14f).cap(0, .12f, -.55f, 0, .3f, -1.75f, .26f, .1f); b.mat(0xffffff, .2f).ell(0, .02f, -.1f, .635f, .12f, .78f); b.ell(0, .62f, -1.78f, .05f, .38f, .2f, .6f); b.mat(0xffffff, .2f).ell(0, .3f, -1.62f, .42f, .04f, .16f, .6f); b.mat(0x9aa4b4, .2f, 1).cap(0, .5f, 0, 0, .86f, 0, .1f, .06f);
  for (int s : {-1, 1}) { b.mat(0x9aa4b4, .2f, 1).cap(s*.42f, -.82f, .8f, s*.42f, -.82f, -.75f, .055f, .055f); b.cap(s*.34f, -.4f, .3f, s*.42f, -.82f, .35f, .035f, .035f); b.cap(s*.34f, -.4f, -.3f, s*.42f, -.82f, -.35f, .035f, .035f); } b.mat(0xfff0b0, .1f, 0, 1).ell(0, -.42f, .72f, .11f, .11f, .08f); m = b.done(); H[5].push_back({m, 0});
  rotorBlades(b, 4, 1.65f, 0x2a3140); m = b.done(); H[5].push_back({m, 1});

  // 6 dragon
  b.mat(0x2fae4a, .3f).ell(0, 0, 0, .56f, .52f, .74f); b.mat(0xffdc78, .35f).ell(0, -.14f, .1f, .44f, .42f, .66f); b.mat(0x2fae4a, .3f).cap(0, .16f, .5f, 0, .78f, .86f, .28f, .22f); b.ell(0, .92f, .98f, .37f, .33f, .42f); b.ell(0, .82f, 1.36f, .25f, .18f, .27f); b.mat(0xffdc78, .35f).ell(0, .74f, 1.32f, .21f, .12f, .25f);
  for (int s : {-1, 1}) { b.mat(0x123818, .3f).ell(s*.1f, .92f, 1.58f, .045f, .04f, .04f, 1, 10); eye(b, s*.2f, 1.1f, 1.16f, .15f, 0xff7010); b.mat(0xfff0c8, .25f).cap(s*.18f, 1.18f, .82f, s*.3f, 1.58f, .55f, .085f, .015f); b.mat(0x2fae4a, .3f).cap(s*.34f, -.3f, .34f, s*.46f, -.78f, .44f, .16f, .11f); b.cap(s*.36f, -.3f, -.34f, s*.5f, -.78f, -.26f, .19f, .12f); b.mat(0xfff0c8, .3f).ell(s*.46f, -.86f, .54f, .14f, .07f, .13f); b.ell(s*.5f, -.86f, -.16f, .15f, .07f, .14f); }
  b.mat(0x2fae4a, .3f).cap(0, 0, -.6f, 0, .02f, -1.15f, .3f, .17f); b.cap(0, .02f, -1.15f, .0f, .3f, -1.62f, .17f, .08f); b.mat(0xff5a20, .25f).cap(0, .3f, -1.6f, 0, .52f, -1.86f, .17f, .02f); for (int i = 0; i < 8; i++) { float z = .85f-i*.3f, y = i == 0 ? 1.16f : i == 1 ? .78f : i == 2 ? .52f : .54f-(i-3)*.08f; b.cap(0, y, z-.1f, 0, y+.24f, z-.22f, .1f, .015f, 10); } m = b.done(); H[6].push_back({m, 0});
  b.mat(0x1f8a3c, .35f).cap(0, 0, .12f, 1.5f, .1f, .16f, .07f, .03f); b.mat(0xff8a30, .35f, 0, .08f).ell(.55f, -.01f, -.12f, .52f, .025f, .36f); b.ell(1.05f, .03f, -.06f, .46f, .025f, .28f); b.mat(0x1f8a3c, .35f).cap(.1f, 0, .1f, .75f, .03f, -.5f, .035f, .02f, 10); b.cap(.6f, .03f, .12f, 1.2f, .06f, -.36f, .03f, .02f, 10); m = b.done(); H[6].push_back({m, 6}); H[6].push_back({m, 7});
  // 7 penguin with a jet pack
  b.mat(0x18243c, .25f).ell(0, 0, 0, .64f, .86f, .56f); b.mat(0xf8fbff, .4f).ell(0, -.08f, .16f, .5f, .7f, .46f); b.mat(0x18243c, .25f).ell(0, .98f, .04f, .48f, .44f, .44f);
  for (int s : {-1, 1}) { b.mat(0xf8fbff, .4f).ell(s*.17f, .96f, .26f, .2f, .24f, .24f); eye(b, s*.17f, 1.02f, .43f, .1f, 0x202020); b.mat(0x18243c, .25f).cap(s*.6f, .4f, 0, s*.98f, -.16f, .12f, .14f, .07f); b.mat(0xff9a1c, .35f).ell(s*.27f, -.88f, .24f, .22f, .09f, .32f); b.mat(0xd82a3a, .16f, .3f).cap(s*.26f, .5f, -.66f, s*.26f, -.24f, -.66f, .21f, .21f); b.mat(0x9aa4b4, .2f, 1).cap(s*.26f, -.42f, -.66f, s*.26f, -.6f, -.66f, .12f, .2f); b.mat(0xff9020, .2f, 0, 1).cap(s*.26f, -.66f, -.66f, s*.26f, -1.15f, -.7f, .15f, .02f); }
  b.mat(0xff9a1c, .3f).cap(0, .88f, .42f, 0, .84f, .74f, .13f, .03f); b.mat(0xe83048, .6f).tor(.6f, .42f, .12f); b.cap(.2f, .56f, .42f, .34f, .1f, .64f, .12f, .09f); m = b.done(); H[7] = {{m, 0}};
  // 8 astronaut
  b.mat(0xc4cad6, .35f).ell(0, 0, 0, .54f, .6f, .42f, .7f); b.ell(0, .96f, 0, .56f, .53f, .53f); b.mat(0xffb030, .04f, .95f).ell(0, .97f, .2f, .44f, .36f, .4f, .85f); b.mat(0xc8d0dc, .3f).ell(0, .1f, -.5f, .46f, .62f, .26f, .45f); b.mat(0x2860d8, .3f).ell(0, .1f, .36f, .26f, .18f, .12f, .4f);
  b.mat(0xff4040, .1f, 0, 1).ell(-.12f, .14f, .48f, .045f, .045f, .03f, 1, 10); b.mat(0x40ff70, .1f, 0, 1).ell(0, .14f, .48f, .045f, .045f, .03f, 1, 10); b.mat(0xffe040, .1f, 0, 1).ell(.12f, .14f, .48f, .045f, .045f, .03f, 1, 10); b.mat(0xe8483a, .3f).tor(.52f, .4f, .07f);
  for (int s : {-1, 1}) { b.mat(0xc4cad6, .35f).cap(s*.5f, .3f, 0, s*.84f, -.02f, .3f, .19f, .16f); b.mat(0xe8483a, .3f).ell(s*.9f, -.08f, .38f, .17f, .16f, .17f); b.mat(0xc4cad6, .35f).cap(s*.25f, -.5f, 0, s*.3f, -.98f, -.06f, .22f, .19f); b.mat(0x3a4458, .3f).ell(s*.31f, -1.14f, .02f, .21f, .13f, .27f, .7f); b.mat(0x40a0ff, .2f, 0, 1).cap(s*.24f, -.56f, -.52f, s*.24f, -.98f, -.56f, .13f, .02f); } b.mat(0x9aa4b4, .3f, 1).cap(.4f, 1.34f, -.1f, .46f, 1.72f, -.12f, .025f, .02f, 10); b.mat(0xff3030, .1f, 0, 1).ell(.46f, 1.76f, -.12f, .07f, .07f, .07f, 1, 12); m = b.done(); H[8] = {{m, 0}};
  // 9 winged unicorn
  b.mat(0xd2c4d8, .35f).ell(0, 0, -.1f, .46f, .46f, .78f); b.cap(0, .2f, .42f, 0, .86f, .82f, .29f, .21f); b.ell(0, .98f, .98f, .28f, .28f, .38f); b.mat(0xffd8e8, .4f).ell(0, .88f, 1.3f, .2f, .17f, .2f); b.mat(0xffd040, .12f, .8f, .15f).cap(0, 1.2f, 1.06f, 0, 1.85f, 1.34f, .1f, .01f);
  static const uint32_t rb[] = {0xff4060, 0xff9a30, 0xffe040, 0x40d860, 0x40a8ff, 0xb060ff}; for (int i = 0; i < 6; i++) { float t = i/5.f; b.mat(rb[i], .4f).ell(0, 1.3f-t*.95f, .84f-t*.52f, .13f, .18f, .19f); b.cap((i-2.5f)*.06f, .16f, -.78f, (i-2.5f)*.17f, -.42f+fabsf(i-2.5f)*.04f, -1.36f, .07f, .05f, 10); }
  for (int s : {-1, 1}) { eye(b, s*.18f, 1.04f, 1.16f, .115f, 0x8040d0); b.mat(0xd2c4d8, .35f).cap(s*.15f, 1.18f, .84f, s*.2f, 1.46f, .8f, .08f, .02f); b.cap(s*.24f, -.26f, .36f, s*.28f, -.66f, .72f, .14f, .1f); b.cap(s*.24f, -.26f, -.56f, s*.28f, -.74f, -.82f, .15f, .1f); b.mat(0xffc040, .15f, .7f).ell(s*.28f, -.74f, .78f, .12f, .1f, .12f); b.ell(s*.28f, -.84f, -.86f, .12f, .1f, .12f); } m = b.done(); H[9].push_back({m, 0});
  for (int i = 0; i < 4; i++) { b.mat(i & 1 ? 0xe098c8 : 0xd8d0e4, .45f).at(0, i*.015f, -.1f*i, 0, .16f*i); b.ell(.78f-i*.1f, 0, 0, .72f-i*.09f, .035f, .16f); } m = b.done(); H[9].push_back({m, 6}); H[9].push_back({m, 7});
  // 10 biplane with its pilot
  b.mat(0xffc21a, .16f).ell(0, 0, .25f, .42f, .42f, .9f); b.cap(0, .04f, -.2f, 0, .16f, -1.5f, .38f, .1f); b.mat(0xd8281c, .16f).ell(0, 0, 1.0f, .4f, .4f, .2f, .7f); for (int k : {-1, 1}) { b.mat(0xd8281c, .2f).ell(0, k > 0 ? .78f : -.2f, .36f, 1.6f, .05f, .32f, .5f); b.mat(0xffffff, .25f).ell(0, k > 0 ? .785f : -.195f, .36f, .24f, .055f, .325f, .5f); }
  for (int s : {-1, 1}) { b.mat(0x8a6030, .5f).cap(s*1.1f, -.2f, .5f, s*1.1f, .78f, .5f, .035f, .035f, 10); b.cap(s*1.1f, -.2f, .2f, s*1.1f, .78f, .2f, .035f, .035f, 10); b.cap(s*.3f, .25f, .5f, s*.34f, .78f, .42f, .03f, .03f, 10); b.cap(s*.2f, -.3f, .6f, s*.42f, -.68f, .66f, .04f, .04f, 10); b.mat(0x202430, .5f).at(s*.46f, -.72f, .66f, 0, 0, PI/2); b.tor(0, .15f, .075f, 28); b.at(); }
  b.mat(0xd8281c, .2f).ell(0, .18f, -1.42f, .56f, .04f, .2f, .6f); b.ell(0, .46f, -1.46f, .04f, .34f, .2f, .6f); b.mat(0xf0c098, .5f).ell(0, .56f, -.22f, .2f, .22f, .2f); b.mat(0x6a3c1c, .6f).ell(0, .63f, -.26f, .225f, .2f, .22f); b.mat(0xe03040, .6f).tor(.38f, .16f, .06f); for (int s : {-1, 1}) { b.mat(0x202020, .2f).ell(s*.085f, .6f, -.05f, .085f, .075f, .05f, 1, 14); b.mat(0x80d8ff, .04f, .4f).ell(s*.085f, .6f, -.02f, .06f, .052f, .04f, 1, 12); } m = b.done(); H[10].push_back({m, 0});
  for (int i = 0; i < 2; i++) { b.at(0, 0, 0, 0, 0, i*PI); b.mat(0x6a4220, .3f).ell(0, .4f, 0, .09f, .42f, .03f, .8f, 18); } b.at(); b.mat(0xd0d6e0, .15f, 1).ell(0, 0, .06f, .13f, .13f, .17f); m = b.done(); H[10].push_back({m, 8});
  // 11 flying shark
  b.mat(0x4f7fae, .22f).ell(0, 0, .1f, .5f, .48f, 1.05f); b.mat(0xf0f5fa, .3f).ell(0, -.13f, .16f, .45f, .38f, .96f); b.mat(0x4f7fae, .22f).cap(0, .32f, -.02f, 0, .98f, -.34f, .17f, .02f); for (int s : {-1, 1}) { b.cap(s*.36f, -.14f, .26f, s*1.02f, -.36f, -.2f, .17f, .03f); eye(b, s*.33f, .16f, .78f, .13f, 0x101010); b.mat(0x2c4a6a, .3f).cap(s*.2f, .36f, .84f, s*.44f, .3f, .88f, .045f, .03f, 10); for (int k = 0; k < 3; k++) b.cap(s*.485f, .12f, .28f-k*.13f, s*.47f, -.14f, .24f-k*.13f, .018f, .018f, 8); b.mat(0x4f7fae, .22f); }
  b.mat(0x7a1024, .4f).ell(0, -.2f, .95f, .28f, .12f, .17f); for (int i = 0; i < 7; i++) { float a = (i-3)*.27f; b.mat(0xffffff, .2f).cap(sinf(a)*.31f, -.12f, .79f+cosf(a)*.33f, sinf(a)*.29f, -.24f, .78f+cosf(a)*.33f, .042f, .008f, 8); } b.mat(0xff9020, .2f, 0, 1).cap(0, -.52f, -.3f, 0, -.5f, -.8f, .13f, .02f); b.mat(0x9aa4b4, .2f, 1).cap(0, -.52f, .2f, 0, -.52f, -.25f, .16f, .16f); m = b.done(); H[11].push_back({m, 0});
  b.mat(0x4f7fae, .22f).cap(0, 0, .1f, 0, .02f, -.62f, .28f, .09f); b.cap(0, .04f, -.56f, 0, .58f, -.98f, .1f, .02f); b.cap(0, .0f, -.56f, 0, -.36f, -.86f, .09f, .02f); m = b.done(); H[11].push_back({m, 9});

  // hunter: an eye that follows the player
  eye(b, 0, 0, 0, .92f, 0xd01818); for (int i = 0; i < 9; i++) { float a = i*2*PI/9; b.mat(0xb02030, .4f).cap(cosf(a)*.5f, sinf(a)*.5f, -.6f, cosf(a)*.75f, sinf(a)*.75f, -1.05f, .13f, .02f, 12); } b.mat(0xc83040, .4f).ell(0, 0, -.4f, .86f, .86f, .7f); M.hunter = b.done();
  // ghost
  b.mat(0x9a5cff, .35f, 0, .25f); b.grid(48, 16, [](float u, float w, float* p, float* n) { float a = u*2*PI, y, r; if (w < .5f) { float q = w*PI; y = .25f+.72f*cosf(q); r = .72f*sinf(q); n[1] = cosf(q); } else { float t = (w-.5f)*2; y = .25f-t*(.95f+.12f*sinf(a*6)); r = .72f+t*.12f; n[1] = 0; } p[0] = r*cosf(a); p[1] = y; p[2] = r*sinf(a); n[0] = cosf(a)*(w < .5f ? sinf(w*PI) : 1); n[2] = sinf(a)*(w < .5f ? sinf(w*PI) : 1); }); M.ghost = b.done();
  eye(b, -.27f, .38f, .6f, .22f, 0x2040ff); eye(b, .27f, .38f, .6f, .22f, 0x2040ff); M.ghostEyes = b.done();
  // saw blade, upright in the XY plane
  b.mat(0xe4ecf8, .3f, .55f); b.at(0, 0, 0, PI/2); b.lathe({{0, -.07f}, {.8f, -.05f}, {.86f, 0}, {.8f, .05f}, {0, .07f}}, 64); for (int i = 0; i < 14; i++) { float a = i*2*PI/14; b.at(); b.cap(cosf(a)*.76f, sinf(a)*.76f, 0, cosf(a+.12f)*1.12f, sinf(a+.12f)*1.12f, 0, .11f, .01f, 10); } b.at(0, 0, 0, PI/2); b.mat(0xe02020, .25f).lathe({{0, -.14f}, {.3f, -.12f}, {.34f, 0}, {.3f, .12f}, {0, .14f}}); b.mat(0xffb020, .2f, 0, .8f).tor(0, .46f, .05f); M.saw = b.done();
  // bomber drone
  b.mat(0x2a2e38, .25f, .4f).ell(0, 0, 0, .55f, .3f, .7f, .6f); b.mat(0xffb400, .3f).ell(0, .1f, .05f, .4f, .24f, .4f, .6f); b.mat(0xff1818, .1f, 0, 1).ell(0, -.02f, .66f, .14f, .1f, .08f); for (int sx : {-1, 1}) for (int sz : {-1, 1}) { b.mat(0x3a4050, .3f, .6f).cap(sx*.35f, .05f, sz*.4f, sx*.95f, .15f, sz*.9f, .07f, .05f); b.mat(0x14161c, .3f).ell(sx*.95f, .2f, sz*.9f, .13f, .12f, .13f); b.mat(0xffb400, .3f); b.at(sx*.95f, .26f, sz*.9f); b.tor(0, .5f, .03f, 32); b.at(); } M.drone = b.done();
  for (int sx : {-1, 1}) for (int sz : {-1, 1}) { b.mat(0xe8ecf4, .3f); b.at(sx*.95f, .3f, sz*.9f, 0, sx*sz*.6f); b.ell(0, 0, 0, .46f, .015f, .05f, 1, 14); } M.droneRotor = b.done();
  b.mat(0x15171c, .15f, .3f).ell(0, 0, 0, .6f, .6f, .6f); b.mat(0x8a93a4, .2f, 1).cap(0, .5f, 0, 0, .68f, 0, .16f, .14f); b.mat(0xd8c090, .6f).cap(0, .7f, 0, .16f, .95f, 0, .04f, .04f); b.mat(0xffa020, .1f, 0, 1).ell(.18f, 1.0f, 0, .12f, .12f, .12f); M.bomb = b.done();
  // laser gate
  b.mat(0x363c4a, .25f, .7f).lathe({{.0f, -.2f}, {.62f, -.2f}, {.55f, .25f}, {.3f, .4f}, {.26f, 1.0f}, {.0f, 1.05f}}); b.mat(0xff2a2a, .1f, 0, 1).ell(0, 1.12f, 0, .34f, .34f, .34f); b.mat(0xffc020, .3f).tor(.28f, .5f, .05f); M.pylon = b.done();
  b.mat(0xff3020, .1f, 0, 1); b.at(0, 0, 0, 0, 0, PI/2); b.lathe({{1, -1}, {1, 1}}, 16); M.beam = b.done();      // unit cylinder along X
  // power-ups and effects
  b.mat(0x58c8ff, .1f, 0, .75f).tor(0, 1.0f, .06f, 64); M.ring = b.done();
  b.mat(0x2878ff, .12f, .3f).ell(0, .1f, 0, .52f, .5f, .2f, .6f); b.cap(0, 0, 0, 0, -.62f, 0, .34f, .02f); b.mat(0xffffff, .2f).ell(0, .08f, .15f, .1f, .34f, .12f, .6f); b.ell(0, .12f, .15f, .32f, .1f, .12f, .6f); M.shield = b.done();
  b.mat(0x9cecff, .1f, 0, .55f); for (int i = 0; i < 3; i++) { b.at(0, 0, 0, 0, 0, i*PI/3); b.cap(0, -.72f, 0, 0, .72f, 0, .06f, .06f, 10); for (int s : {-1, 1}) for (int t : {-1, 1}) b.cap(0, s*.42f, 0, t*.22f, s*.66f, 0, .045f, .04f, 8); } M.freeze = b.done();
  b.mat(0xffd820, .12f, .1f, .45f); b.cap(.22f, .78f, 0, -.26f, .06f, 0, .13f, .12f); b.cap(-.26f, .06f, 0, .24f, .02f, 0, .12f, .12f); b.cap(.24f, .02f, 0, -.2f, -.8f, 0, .13f, .02f); M.turbo = b.done();
  b.at(0, 0, 0, PI/2); b.mat(0x38c860, .2f, .3f).lathe({{0, -.14f}, {.66f, -.14f}, {.72f, 0}, {.66f, .14f}, {0, .14f}}); b.mat(0xffffff, .3f, 0, .2f).lathe({{.57f, -.16f}, {.57f, .16f}, {0, .165f}}); b.at(); b.mat(0x18202c, .3f).cap(0, 0, .19f, 0, .42f, .19f, .05f, .04f, 10); b.cap(0, 0, .19f, .27f, .1f, .19f, .05f, .04f, 10); b.cap(0, .7f, 0, 0, .9f, 0, .08f, .12f); for (int s : {-1, 1}) b.cap(s*.4f, .6f, 0, s*.56f, .78f, 0, .07f, .13f); M.clock = b.done();
  b.mat(0xffc818, .1f, .6f, .25f); for (int i = 0; i < 5; i++) { float a = i*2*PI/5; b.cap(0, 0, 0, sinf(a)*.72f, cosf(a)*.72f, 0, .34f, .05f); } M.star = b.done();
  b.mat(0xff2848, .1f, .1f, .25f); for (int s : {-1, 1}) { b.ell(s*.27f, .24f, 0, .36f, .34f, .24f); b.cap(s*.24f, .12f, 0, 0, -.6f, 0, .28f, .04f); } b.mat(0xffffff, .1f, 0, .5f).ell(-.36f, .38f, .18f, .09f, .07f, .06f, 1, 12); M.life = b.done();
  b.mat(0xb040f0, .2f, .1f, .1f).ell(0, -.1f, 0, .6f, .5f, .6f, .25f); b.mat(0xffd030, .15f, .4f, .2f).ell(0, -.1f, 0, .63f, .52f, .13f, .25f); b.ell(0, -.1f, 0, .13f, .52f, .63f, .25f); for (int s : {-1, 1}) { b.at(s*.22f, .56f, 0, 0, 0, s*-.9f); b.ell(0, 0, 0, .12f, .27f, .11f); } b.at(); b.ell(0, .46f, 0, .12f, .1f, .12f); M.gift = b.done();
  // rocket turret and rocket
  b.mat(0x3a4254, .3f, .6f).lathe({{0, -.3f}, {.8f, -.3f}, {.7f, .05f}, {.45f, .2f}, {0, .22f}}); b.mat(0xe03028, .25f).ell(0, .42f, 0, .42f, .36f, .42f); b.mat(0x9aa4b4, .2f, 1).cap(0, .46f, .2f, 0, .62f, .95f, .2f, .22f); b.mat(0x101218, .4f).ell(0, .645f, 1.1f, .15f, .15f, .08f); b.mat(0xffc020, .2f, 0, .8f).ell(0, .8f, 0, .12f, .1f, .12f); M.turret = b.done();
  b.mat(0xeceff4, .2f, .3f).cap(0, 0, -.6f, 0, 0, .45f, .24f, .24f); b.mat(0xe02820, .15f).cap(0, 0, .45f, 0, 0, 1.0f, .245f, .03f); b.tor(0, .01f, .01f, 8); for (int i = 0; i < 4; i++) { float a = i*PI/2+PI/4; b.cap(cosf(a)*.16f, sinf(a)*.16f, -.4f, cosf(a)*.56f, sinf(a)*.56f, -.88f, .08f, .03f, 10); } b.mat(0xffa020, .2f, 0, 1).cap(0, 0, -.85f, 0, 0, -1.5f, .18f, .02f); M.rocket = b.done();
  // whirlwind: a ragged spiral that widens upwards
  for (int a = 0; a < 3; a++) { for (int i = 0; i < 34; i++) { float t0 = i/34.f, t1 = (i+1)/34.f, r0 = .16f+t0*t0*.95f, r1 = .16f+t1*t1*.95f, p0 = a*2.094f+t0*11, p1 = a*2.094f+t1*11; b.mat(i & 1 ? 0xc8e4f4 : 0x9cc4e0, .5f, 0, .1f).cap(cosf(p0)*r0, t0*2.6f-.2f, sinf(p0)*r0, cosf(p1)*r1, t1*2.6f-.2f, sinf(p1)*r1, .05f+.07f*t0, .05f+.07f*t1, 8); } } M.tornado = b.done();
  // the octopus boss
  b.mat(0x8a2ad8, .16f, .05f).ell(0, .25f, 0, 1.0f, .95f, .92f); b.ell(0, -.38f, .02f, .78f, .42f, .74f); for (int s : {-1, 1}) { eye(b, s*.37f, .26f, .72f, .3f, 0xff3018); b.mat(0x5a1098, .3f).cap(s*.12f, .46f, 1.02f, s*.66f, .78f, .78f, .09f, .07f); for (int k = 0; k < 4; k++) b.mat(0xd080ff, .2f, 0, .1f).ell(s*(.52f+.08f*(k & 1)), .72f-k*.1f, -.38f-k*.11f, .13f, .11f, .12f, 1, 14); } b.mat(0x30083c, .3f).ell(0, -.2f, .82f, .3f, .09f, .1f); for (int i = -1; i < 2; i++) b.mat(0xffffff, .2f).cap(i*.15f, -.16f, .9f, i*.15f, -.27f, .91f, .045f, .01f, 8);
  b.mat(0xffc818, .1f, .9f).lathe({{.56f, 1.0f}, {.62f, 1.34f}, {.56f, 1.34f}, {.5f, 1.0f}}); for (int i = 0; i < 6; i++) { float a = i*PI/3; b.mat(0xffc818, .1f, .9f).cap(cosf(a)*.59f, 1.3f, sinf(a)*.59f, cosf(a)*.66f, 1.66f, sinf(a)*.66f, .12f, .03f, 12); b.mat(i & 1 ? 0xff3050 : 0x40d0ff, .05f, 0, .6f).ell(cosf(a)*.67f, 1.7f, sinf(a)*.67f, .08f, .08f, .08f, 1, 12); } M.boss = b.done();
  { float px = .45f, py = -.45f, r = .24f; for (int i = 0; i < 9; i++) { float a = -.75f+i*.2f, nx = px+cosf(a)*.2f, ny = py+sinf(a)*.2f, r1 = r*.83f; b.mat(i & 1 ? 0x9a3ae8 : 0x8a2ad8, .18f).cap(px, py, 0, nx, ny, 0, r, r1, 14); b.mat(0xf0b0ff, .3f).ell(px+.04f, py-r*.8f, 0, r*.4f, r*.3f, r*.5f, 1, 10); px = nx; py = ny; r = r1; } } M.tentacle = b.done();
  b.mat(0xff50d0, .1f, 0, .9f).ell(0, 0, 0, 1, 1, 1, 1, 20); b.mat(0xffffff, .1f, 0, 1).ell(0, 0, 0, .6f, .6f, .6f, 1, 12); M.orb = b.done();
  // Boogie, the party monster: pink fur, one horn each side, headphones
  b.mat(0xff5aa8, .75f).ell(0, .1f, 0, .62f, .8f, .52f, .9f); b.mat(0xffd8a0, .7f).ell(0, -.08f, .2f, .42f, .5f, .38f); for (int k = 0; k < 5; k++) { float a = (k-2)*.45f; b.mat(k & 1 ? 0x40d8c8 : 0xffe040, .6f).cap(sinf(a)*.3f, .8f, 0, sinf(a)*.55f, 1.28f-fabsf(a)*.2f, -.05f, .12f, .03f, 12); }
  for (int s : {-1, 1}) { eye(b, s*.22f, .5f, .4f, .2f, s > 0 ? 0x30c060 : 0x3080ff); b.mat(0x6a30c0, .25f, .1f).ell(s*.6f, .48f, 0, .13f, .24f, .24f); b.mat(0x40ffe0, .1f, 0, 1).ell(s*.72f, .48f, 0, .04f, .12f, .12f, 1, 16); b.mat(0xff5aa8, .75f).cap(s*.26f, -.6f, 0, s*.3f, -.98f, .02f, .2f, .18f); b.mat(0x40d8c8, .4f).ell(s*.31f, -1.14f, .1f, .24f, .14f, .34f); }
  b.mat(0x6a30c0, .25f, .1f); for (int k = 0; k < 10; k++) { float a0 = (k-5)*.2618f, a1 = a0+.2618f; b.cap(sinf(a0)*.62f, .48f+cosf(a0)*.5f, 0, sinf(a1)*.62f, .48f+cosf(a1)*.5f, 0, .055f, .055f, 10); } b.mat(0x58102c, .4f).ell(0, .2f, .47f, .2f, .11f, .1f); for (int s : {-1, 1}) b.mat(0xffffff, .2f).ell(s*.09f, .26f, .54f, .045f, .05f, .03f, .7f, 12); M.dancer = b.done();
  b.mat(0xff5aa8, .75f).cap(0, 0, 0, .34f, -.24f, .1f, .16f, .13f); b.cap(.34f, -.24f, .1f, .5f, .12f, .26f, .13f, .12f); b.mat(0x40d8c8, .5f).ell(.53f, .2f, .29f, .15f, .16f, .14f); M.dancerArm = b.done();
  // 12 Vega, a courier on a hover scooter
  b.mat(0xa8e020, .25f, .1f).ell(0, -.52f, .05f, .34f, .16f, 1.0f, .7f); b.cap(0, -.5f, .82f, 0, .12f, .66f, .12f, .07f); b.mat(0x2a2440, .4f).ell(0, -.3f, -.3f, .25f, .1f, .42f, .6f); b.mat(0x40f0ff, .1f, 0, 1).ell(0, -.42f, 1.02f, .13f, .08f, .06f);
  for (int s : {-1, 1}) {
    b.mat(0x2a2440, .3f, .3f).cap(0, .12f, .66f, s*.42f, .16f, .6f, .05f, .05f, 12); b.mat(0xff6a20, .45f).cap(s*.24f, .34f, -.2f, s*.4f, .2f, .52f, .12f, .08f); b.mat(0x2a2440, .35f).ell(s*.4f, .19f, .56f, .1f, .09f, .1f);      // handlebar, arms, gloves
    b.mat(0xff6a20, .45f).cap(s*.15f, -.2f, -.25f, s*.24f, -.16f, .26f, .15f, .12f); b.cap(s*.24f, -.16f, .26f, s*.22f, -.42f, .34f, .12f, .09f); b.mat(0xf4f0ff, .3f).ell(s*.22f, -.42f, .42f, .11f, .08f, .18f);                    // legs, boots
    b.mat(0x2a2440, .3f, .4f).ell(s*.3f, -.56f, -.6f, .2f, .13f, .34f); b.mat(0xff50e0, .1f, 0, 1).ell(s*.3f, -.56f, -.94f, .13f, .08f, .05f);
  }
  b.mat(0xff6a20, .45f).cap(0, -.2f, -.3f, 0, .38f, -.22f, .22f, .24f); b.mat(0xf4f0ff, .35f).ell(0, .12f, -.06f, .12f, .2f, .13f); b.mat(0xa8e020, .4f).ell(0, .16f, -.56f, .27f, .28f, .15f, .5f);                                    // jacket and courier box
  b.mat(0x18a8a0, .15f, .1f).ell(0, .86f, -.14f, .39f, .37f, .4f); b.mat(0x4a2890, .05f, .6f, .1f).ell(0, .85f, .06f, .31f, .19f, .25f, .8f); b.mat(0xa8e020, .2f).ell(0, 1.2f, -.14f, .06f, .07f, .34f);                              // helmet, visor, crest
  b.mat(0x8a50e0, .5f).cap(0, .66f, -.46f, 0, .4f, -.78f, .13f, .1f, 12); b.cap(0, .4f, -.78f, .05f, .22f, -1.02f, .1f, .03f, 12); m = b.done(); H[12] = {{m, 0}};
  // 13 witch on a broom
  b.mat(0x7a4820, .55f).cap(0, -.42f, -.85f, 0, -.38f, 1.25f, .065f, .05f);
  for (int i = 0; i < 9; i++) { float a = i*2*PI/9, r = i == 0 ? 0.f : .18f; b.mat(i & 1 ? 0xd8a830 : 0xeec848, .7f).cap(0, -.42f, -.8f, cosf(a)*r, -.42f+sinf(a)*r, -1.55f, .09f, .025f, 10); }
  b.mat(0xffd040, .2f, .7f).tor(-.38f, .085f, .025f, 16);
  b.mat(0xc050ff, .1f, 0, 1).ell(0, -.56f, 1.2f, .11f, .14f, .11f);
  b.mat(0x6a20b0, .45f).lathe({{0, -.4f}, {.44f, -.38f}, {.34f, .15f}, {.24f, .52f}, {0, .54f}}, 28);
  b.mat(0xf4d0b0, .5f).ell(0, .74f, .06f, .24f, .24f, .24f);
  for (int s : {-1, 1}) { eye(b, s*.1f, .78f, .24f, .065f, 0x30d060); b.mat(0x6a20b0, .45f).cap(s*.22f, .34f, .04f, s*.16f, -.2f, .44f, .09f, .06f, 12); }
  b.mat(0x281040, .5f).lathe({{.48f, .92f}, {.26f, .96f}, {.2f, 1.28f}, {.02f, 1.72f}}, 28);
  b.mat(0xffd040, .2f, .8f).tor(.97f, .27f, .03f, 24);
  m = b.done(); H[13].push_back({m, 0});
  b.mat(0x9030e0, .45f, 0, .2f).cap(0, .42f, -.18f, 0, .15f, -.95f, .18f, .32f, 14);
  m = b.done(); H[13].push_back({m, 4});
  // 14 jet dinosaur
  b.mat(0x28a840, .35f).ell(0, 0, 0, .54f, .56f, .72f);
  b.mat(0xf0d878, .4f).ell(0, -.12f, .14f, .42f, .44f, .62f);
  b.mat(0x28a840, .35f).cap(0, .28f, .34f, 0, .78f, .68f, .34f, .28f);
  b.ell(0, .86f, .94f, .38f, .32f, .48f);
  b.mat(0x228e36, .35f).ell(0, .66f, 1.02f, .32f, .16f, .4f);
  for (int i = -2; i <= 2; i++) b.mat(0xffffff, .2f).cap(i*.1f, .74f, 1.32f, i*.1f, .6f, 1.34f, .04f, .01f, 8);
  for (int s : {-1, 1}) {
    eye(b, s*.24f, .98f, 1.02f, .14f, 0xff7010);
    b.mat(0x28a840, .35f).cap(s*.44f, .16f, .44f, s*.52f, -.04f, .74f, .1f, .06f, 10);
    b.cap(s*.36f, -.4f, -.05f, s*.4f, -.84f, .05f, .2f, .15f, 12);
    b.mat(0xf0d878, .35f).ell(s*.42f, -.92f, .18f, .18f, .09f, .24f);
    b.mat(0x8894a8, .2f, .9f).cap(s*.26f, .46f, -.58f, s*.26f, -.2f, -.64f, .17f, .17f);
    b.mat(0xff8020, .15f, 0, 1).cap(s*.26f, -.32f, -.66f, s*.26f, -.92f, -.74f, .13f, .02f);
  }
  for (int i = 0; i < 6; i++) b.mat(0xff7a20, .3f).cap(0, .96f-i*.22f, .52f-i*.24f, 0, 1.2f-i*.22f, .42f-i*.24f, .09f, .015f, 10);
  m = b.done(); H[14].push_back({m, 0});
  b.mat(0x28a840, .35f).cap(0, -.06f, -.45f, 0, .05f, -1.25f, .28f, .06f, 14);
  m = b.done(); H[14].push_back({m, 9});
  // 15 space knight
  b.mat(0xd0d8e8, .18f, .9f).ell(0, .04f, 0, .56f, .62f, .42f, .65f);
  b.mat(0x2060e0, .25f, .4f).ell(0, .08f, .12f, .44f, .42f, .38f, .55f);
  b.mat(0xffd040, .15f, .85f).tor(.46f, .36f, .06f, 24);
  b.mat(0xd0d8e8, .18f, .9f).ell(0, .94f, 0, .44f, .46f, .44f, .75f);
  b.mat(0x101824, .06f).ell(0, .96f, .28f, .32f, .18f, .2f, .5f);
  b.mat(0x40f0ff, .1f, 0, 1).ell(0, .96f, .45f, .24f, .07f, .06f);
  b.mat(0x2060e0, .25f).cap(0, 1.36f, .05f, 0, 1.56f, -.42f, .1f, .04f, 12);
  for (int s : {-1, 1}) {
    b.mat(0xd0d8e8, .18f, .9f).ell(s*.58f, .36f, 0, .22f, .2f, .22f);
    b.cap(s*.56f, .2f, 0, s*.78f, -.18f, .35f, .14f, .12f);
    b.cap(s*.26f, -.48f, 0, s*.3f, -1.0f, -.04f, .18f, .15f);
    b.mat(0x2060e0, .3f).ell(s*.31f, -1.12f, .06f, .17f, .11f, .24f, .7f);
    b.mat(0x40e8ff, .15f, 0, 1).cap(s*.22f, -.32f, -.48f, s*.22f, -.88f, -.56f, .11f, .02f);
  }
  b.mat(0xffd040, .2f, .8f).cap(.78f, -.18f, .35f, .78f, -.18f, .62f, .06f, .06f, 10);
  b.mat(0x40f0ff, .05f, 0, 1).cap(.78f, -.18f, .64f, .78f, -.04f, 1.58f, .045f, .015f, 12);
  m = b.done(); H[15].push_back({m, 0});
  b.mat(0x2060e0, .4f).cap(0, .4f, -.36f, 0, -.4f, -1.05f, .26f, .44f, 14);
  m = b.done(); H[15].push_back({m, 4});
  // 16 SpongeBob
  b.mat(0xffea20, .45f).ell(0, .28f, 0, .62f, .62f, .34f, .18f);
  b.mat(0xd8b810, .5f).ell(-.36f, .68f, .31f, .09f, .09f, .05f, 1, 12); b.ell(.38f, .18f, .31f, .1f, .1f, .05f, 1, 12); b.ell(-.22f, .05f, -.31f, .09f, .09f, .05f, 1, 12);
  b.mat(0xffffff, .4f).ell(0, -.32f, 0, .62f, .16f, .34f, .18f);
  b.mat(0x7a4418, .45f).ell(0, -.54f, 0, .62f, .18f, .34f, .18f);
  b.mat(0x181818, .3f).ell(0, -.42f, 0, .635f, .04f, .355f, .18f);
  b.mat(0xe02020, .35f).cap(0, -.22f, .35f, 0, -.48f, .36f, .07f, .11f, 10);
  for (int s : {-1, 1}) {
    eye(b, s*.2f, .52f, .33f, .18f, 0x30a0ff);
    b.mat(0xffffff, .2f).ell(s*.08f, .18f, .36f, .06f, .08f, .04f, .4f, 10);
    b.mat(0xffea20, .45f).cap(s*.62f, .1f, 0, s*.92f, -.32f, .16f, .07f, .06f, 10);
    b.cap(s*.24f, -.72f, 0, s*.26f, -1.04f, 0, .07f, .07f, 10);
    b.mat(0x181818, .25f).ell(s*.26f, -1.14f, .08f, .12f, .09f, .2f, .7f);
  }
  b.mat(0xf4d010, .4f).cap(0, .34f, .34f, 0, .28f, .54f, .06f, .05f, 10);
  m = b.done(); H[16] = {{m, 0}};
  // 17 Mario
  b.mat(0x2050d8, .4f).ell(0, -.12f, 0, .52f, .5f, .46f, .85f);
  b.mat(0xe02020, .4f).ell(0, .16f, -.04f, .48f, .32f, .42f, .85f);
  b.mat(0xffd020, .2f, .7f).ell(-.2f, .06f, .43f, .07f, .07f, .04f, 1, 12); b.ell(.2f, .06f, .43f, .07f, .07f, .04f, 1, 12);
  b.mat(0xf4c498, .5f).ell(0, .72f, .04f, .42f, .38f, .42f);
  b.mat(0xf4c498, .5f).ell(0, .68f, .46f, .14f, .12f, .14f);
  b.mat(0x3a2010, .55f).ell(0, .56f, .4f, .26f, .07f, .1f, .7f);
  b.mat(0xe02020, .35f).ell(0, 1.0f, 0, .46f, .26f, .46f);
  b.ell(0, .92f, .34f, .42f, .07f, .28f, .7f);
  b.mat(0xffffff, .3f).ell(0, 1.04f, .44f, .12f, .12f, .05f, 1, 14);
  for (int s : {-1, 1}) {
    eye(b, s*.15f, .8f, .37f, .095f, 0x2070e0);
    b.mat(0xe02020, .4f).cap(s*.46f, .24f, 0, s*.76f, -.08f, .22f, .13f, .11f, 12);
    b.mat(0xffffff, .4f).ell(s*.8f, -.12f, .26f, .15f, .14f, .15f);
    b.mat(0x2050d8, .4f).cap(s*.22f, -.52f, 0, s*.26f, -.92f, 0, .17f, .14f, 12);
    b.mat(0x603010, .35f).ell(s*.26f, -1.04f, .1f, .18f, .12f, .26f, .7f);
  }
  m = b.done(); H[17] = {{m, 0}};
  // 18 Sonic
  b.mat(0x1870ff, .25f).ell(0, -.04f, 0, .46f, .48f, .42f);
  b.mat(0xf4cca0, .45f).ell(0, -.04f, .18f, .32f, .36f, .28f);
  b.mat(0x1870ff, .25f).ell(0, .72f, .04f, .44f, .42f, .44f);
  b.mat(0xf4cca0, .45f).ell(0, .58f, .36f, .28f, .16f, .22f);
  b.mat(0x101010, .2f).ell(0, .64f, .56f, .07f, .06f, .07f, 1, 10);
  for (int i = 0; i < 4; i++) b.mat(0x1870ff, .25f).cap(0, .92f-i*.24f, -.1f, 0, .78f-i*.28f, -.88f+i*.06f, .18f, .03f, 12);
  for (int s : {-1, 1}) {
    eye(b, s*.14f, .78f, .39f, .12f, 0x20b040);
    b.mat(0x1870ff, .25f).cap(s*.18f, 1.06f, .05f, s*.32f, 1.32f, 0, .12f, .02f, 10);
    b.cap(s*.4f, .18f, 0, s*.68f, -.16f, .22f, .1f, .09f, 10);
    b.mat(0xffffff, .35f).ell(s*.72f, -.2f, .26f, .15f, .14f, .15f);
    b.mat(0x1870ff, .25f).cap(s*.2f, -.46f, 0, s*.24f, -.88f, 0, .11f, .1f, 10);
    b.mat(0xe02020, .25f).ell(s*.24f, -1.0f, .12f, .16f, .12f, .28f, .7f);
    b.mat(0xffffff, .3f).ell(s*.24f, -.98f, .12f, .17f, .045f, .16f, .7f);
  }
  b.mat(0x40e8ff, .1f, 0, 1).cap(0, -.12f, -.42f, 0, -.36f, -.92f, .14f, .02f, 12);
  m = b.done(); H[18] = {{m, 0}};
  // 19 Pikachu
  b.mat(0xffe020, .35f).ell(0, -.06f, 0, .5f, .56f, .44f);
  b.mat(0xffe020, .35f).ell(0, .68f, .04f, .44f, .4f, .42f);
  b.mat(0x603010, .4f).ell(0, .1f, -.4f, .32f, .08f, .08f); b.ell(0, -.14f, -.4f, .34f, .08f, .08f);
  for (int s : {-1, 1}) {
    b.mat(0xffe020, .35f).cap(s*.22f, .96f, 0, s*.48f, 1.46f, -.08f, .12f, .06f, 12);
    b.mat(0x181818, .35f).cap(s*.44f, 1.38f, -.07f, s*.54f, 1.58f, -.1f, .07f, .02f, 10);
    eye(b, s*.17f, .74f, .39f, .095f, 0x181818);
    b.mat(0xff2828, .3f, 0, .2f).ell(s*.3f, .58f, .35f, .11f, .1f, .06f);
    b.mat(0xffe020, .35f).cap(s*.42f, .16f, .1f, s*.58f, -.12f, .34f, .11f, .08f, 10);
    b.cap(s*.22f, -.52f, 0, s*.26f, -.86f, .1f, .13f, .1f, 10);
    b.ell(s*.26f, -.92f, .2f, .12f, .07f, .2f);
  }
  b.mat(0x181818, .3f).ell(0, .68f, .46f, .045f, .035f, .04f, 1, 10);
  m = b.done(); H[19].push_back({m, 0});
  b.mat(0x804818, .4f).cap(0, -.32f, -.36f, .12f, -.12f, -.62f, .07f, .07f, 10);
  b.mat(0xffe020, .3f, 0, .15f).cap(.12f, -.12f, -.62f, -.08f, .16f, -.84f, .09f, .11f, 10);
  b.cap(-.08f, .16f, -.84f, .18f, .48f, -1.18f, .14f, .22f, 10);
  m = b.done(); H[19].push_back({m, 4});
  // the heist: a sack with a crystal, the patrol and its two lamps, and the depot
  b.mat(0xc88a40, .7f).lathe({{.02f, -.62f}, {.5f, -.58f}, {.64f, -.3f}, {.58f, .05f}, {.26f, .32f}, {.34f, .5f}, {.02f, .52f}}, 28); b.mat(0x4a2890, .4f).tor(.33f, .27f, .06f, 24); b.mat(0x30e8b0, .08f, .1f, .7f); b.at(0, .62f, 0, 0, .4f); b.lathe({{.01f, -.2f}, {.3f, .1f}, {.2f, .28f}, {.01f, .3f}}, 6); b.at(); b.mat(0xffd040, .2f, .6f); for (int i = 0; i < 5; i++) { float a = i*1.2566f; b.ell(cosf(a)*.66f, -.56f, sinf(a)*.66f, .14f, .05f, .14f, 1, 14); } M.loot = b.done();
  b.mat(0xe8ecf4, .25f, .2f).ell(0, 0, 0, .46f, .2f, .95f, .75f); b.mat(0x203060, .3f, .2f).ell(0, -.03f, 0, .5f, .12f, .6f, .6f); b.mat(0x101828, .05f, .7f).ell(0, .17f, .1f, .3f, .18f, .42f, .8f); for (int s : {-1, 1}) { b.mat(0x203060, .3f, .3f).ell(s*.62f, -.04f, -.4f, .2f, .13f, .38f); b.mat(0x60c8ff, .1f, 0, 1).ell(s*.62f, -.04f, -.8f, .13f, .08f, .05f); b.mat(0xfff0c0, .1f, 0, 1).ell(s*.26f, 0, .86f, .09f, .06f, .06f); } b.mat(0x9098a8, .3f, .5f).ell(0, .35f, 0, .34f, .035f, .09f, .5f); M.patrol = b.done();
  for (int s = 0; s < 2; s++) { b.mat(s ? 0x2060ff : 0xff2030, .1f, 0, 1).ell(s ? .19f : -.19f, .43f, 0, .15f, .09f, .1f, .7f); M.siren[s] = b.done(); }
  b.mat(0x2a2440, .4f, .2f).lathe({{.01f, .12f}, {.8f, .12f}, {1.0f, 0}}, 40); b.mat(0x30e8b0, .1f, 0, 1).tor(.13f, .74f, .05f); for (int i = 0; i < 3; i++) { float a = i*2.0944f; b.mat(0xa8e020, .3f).cap(cosf(a)*.86f, .05f, sinf(a)*.86f, cosf(a)*.86f, .75f, sinf(a)*.86f, .07f, .05f, 12); b.mat(0x30e8b0, .1f, 0, 1).ell(cosf(a)*.86f, .84f, sinf(a)*.86f, .1f, .1f, .1f, 1, 14); } M.depot = b.done();
  b.mat(0x30e8b0, .1f, 0, 1); b.at(0, 0, 0, 0, 0, PI/2); b.lathe({{1, -1}, {1, 1}}, 16); M.column = b.done();
  { unsigned r = 7; auto rn = [&] { r = r*1103515245+12345; return ((r >> 16) & 1023)/1023.f; };
    for (int i = 0; i < 9; i++) { float a = rn()*2*PI, d = i ? .25f+rn()*.6f : 0, h = i ? .5f+rn()*.7f : 1.7f, w = i ? .12f+rn()*.1f : .26f; b.mat(i % 3 ? 0x48d0ff : 0xc060ff, .06f, .15f, .22f); b.at(cosf(a)*d, -.1f, sinf(a)*d, sinf(a)*d*.7f, 0, -cosf(a)*d*.7f); b.lathe({{w, 0}, {w*1.1f, h*.72f}, {0, h}}, 6); } M.crystal = b.done(); }
}
