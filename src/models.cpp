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
  Build b; int m; auto& H = M.hero; H.assign(6, {});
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
  { unsigned r = 7; auto rn = [&] { r = r*1103515245+12345; return ((r >> 16) & 1023)/1023.f; };
    for (int i = 0; i < 9; i++) { float a = rn()*2*PI, d = i ? .25f+rn()*.6f : 0, h = i ? .5f+rn()*.7f : 1.7f, w = i ? .12f+rn()*.1f : .26f; b.mat(i % 3 ? 0x48d0ff : 0xc060ff, .06f, .15f, .22f); b.at(cosf(a)*d, -.1f, sinf(a)*d, sinf(a)*d*.7f, 0, -cosf(a)*d*.7f); b.lathe({{w, 0}, {w*1.1f, h*.72f}, {0, h}}, 6); } M.crystal = b.done(); }
}
