// New gameplay: heroes, enemies, obstacles, power-ups, and the on-screen display.
#include "models.h"
#include <math.h>
#include <stdlib.h>
#include <algorithm>
float R_PlaneY = 0.0005f;      // floor of the open area

// game state that the additions read
#define LIVES G(int, 0x576e60)
#define TIMELEFT G(int, 0x576e64)
#define LEVELNO G(int, 0x576e68)
#define PERCENT G(int, 0x576e6c)
#define SCORE G(int, 0x576e70)
#define HERO GA(float, 0x576e98)
#define HERO_GX G(int, 0x576e84)
#define HERO_GZ G(int, 0x576e88)
#define DRAWING G(int, 0x576ec4)
#define KILL G(int, 0x576f10)
#define TRAILN G(int, 0x543608)
#define TRAIL GA(unsigned char, 0x577020)      // x, height, z, dead
#define MAPC GA(unsigned char, 0x57de3c)
struct Ball { float x, z, vx, vz; int type, f5; float a, b, wx, wz; float rest[10]; };
static_assert(sizeof(Ball) == 0x50, "ball record");
#define BALLS GA(Ball, 0x577828)
#define NBALL G(int, 0x546e18)
struct Mine { float gx, gz, vx, vz, y, x, z; };
#define MINES GA(Mine, 0x546d38)
#define NMINE G(int, 0x543728)
typedef void(__cdecl* F1)(int);
static void sound(int id, float x, float y, float z, float v) { ((void(__cdecl*)(int, float, float, float, float))0x40ab40)(id, x, y, z, v); }
static void explode(float x, float y, float z) { ((void(__cdecl*)(float, float, float))0x415980)(x, y, z); }
static float cell(float i) { return .4f+(i+.5f)*.2f/64; }
static float rnd(float a, float b) { return a+(b-a)*(rand() & 32767)/32767.f; }

static bool built = false, live = false;      // live: the play loop is running
static int nHunter, nGhost;                   // special balls come first in the ball table
static float T;                               // seconds of play in this level
static float grace, shieldT, freezeT, toastT;
static std::wstring toastS;
static uint32_t toastC;
struct Saw { float s; bool on; };
struct Laser { bool on; float t; int axis, line; bool fired; };
struct Drone { bool on; float x, z, vx, vz, t; };
struct Bomb { bool on; float x, z, t; };
struct Pick { int type; float x, z, t, next; };
struct Isle { float x, z, s, a; };
static Saw saws[2]; static Laser laser; static Drone drone; static Bomb bomb; static Pick pick; static std::vector<Isle> isles;
static float idle = 0, yaw = 0, tilt = 0, bank = 0, lastX, lastZ, lastT;

static void toast(const wchar_t* he, const wchar_t* en, uint32_t col) { toastS = g_set.hebrew ? he : en; toastC = col; toastT = 2.2f; }
static void hit(float x, float y, float z) {
  if (grace > 0 || KILL) return;
  explode(x, y, z); if (shieldT > 0) { grace = .6f; return; }
  KILL = 1; G(int, 0x578994) = 1; G(float, 0x576f20) = G(float, 0x576f24) = 0; grace = 3.5f;
}
static float d2(float x, float z) { float a = HERO[0]-x, b = HERO[2]-z; return a*a+b*b; }

// ---------------------------------------------------------------- level set-up
static void island(int cx, int cz, int r) {
  for (int z = cz-r; z <= cz+r; z++) for (int x = cx-r; x <= cx+r; x++) if ((x-cx)*(x-cx)+(z-cz)*(z-cz) <= r*r+r*.6f) MAPC[z*64+x] = 0x20;
  isles.push_back({cell((float)cx), cell((float)cz), .0032f+r*.0005f, rnd(0, 6.28f)});
}
static void __cdecl hSpawnBalls(int soft, int hard, float speed) {
  nHunter = nGhost = 0; T = 0; grace = 2.5f; shieldT = freezeT = toastT = 0; isles.clear(); saws[0] = saws[1] = {}; laser = {}; drone = {}; bomb = {}; pick = {}; pick.next = rnd(9, 15);
  int L = LEVELNO;
  if (g_set.extras) {
    bool empty = true; for (int z = 3; z < 61 && empty; z++) for (int x = 3; x < 61; x++) if (MAPC[z*64+x]) { empty = false; break; }
    if (empty && L >= 2) for (int i = 0, n = std::min(2+L/3, 5); i < n; i++) for (int k = 0; k < 40; k++) {
      int x = (int)rnd(10, 53), z = (int)rnd(10, 53); bool ok = true;
      for (auto& q : isles) { float a = q.x-cell((float)x), b = q.z-cell((float)z); if (a*a+b*b < .045f*.045f) ok = false; }
      if (ok) { island(x, z, 1+(rand() & 1)+(L > 6)); break; }
    }
    if (L >= 2) nHunter = L >= 9 ? 2 : 1;
    if (L >= 4) nGhost = L >= 11 ? 2 : 1;
    if (L >= 3) saws[0] = {134, true};
    if (L >= 8) saws[1] = {180, true};
    if (L >= 5) { laser.on = true; laser.t = -6; }
    if (L >= 6) { drone.on = true; drone.x = .5f; drone.z = .62f; }
  }
  ((void(__cdecl*)(int, int, float))0x4141f0)(soft+nHunter+nGhost, hard, speed);
  R_inLevel = true; logf("level %d: balls %d+%d hunters %d ghosts %d islands %d speed %.4f", L, soft, hard, nHunter, nGhost, (int)isles.size(), speed);
}
void G_Test(int w) {
  if (w >= 1 && w <= 3) pick = {w, HERO[0]+.01f, HERO[2]+.012f, 14, 0}; else if (w == 4) { laser.on = true; laser.t = -.01f; } else if (w == 5) bomb = {true, .5f, .5f, 0}; else if (w == 6) shieldT = 10; else if (w == 7) freezeT = 7;
}
void G_AtlasLoaded(const uint32_t* l) { for (; *l; l += 4) if (*l == 0x6d313031) R_inLevel = live = false; }       // 'm101': back in the menu

// ---------------------------------------------------------------- play loop
static void perimeter(float s, float& x, float& z, float& dir) {        // ring on the frame around the field, 264 cells long
  s = fmodf(s+2640, 264); const float a = -2, b = 64;
  if (s < 66) { x = a+s; z = a; dir = 0; } else if (s < 132) { x = b; z = a+s-66; dir = 1; } else if (s < 198) { x = b-(s-132); z = b; dir = 0; } else { x = a; z = b-(s-198); dir = 1; }
  x = cell(x); z = cell(z);
}
static void update(float dt) {
  T += dt; for (float* t : {&grace, &shieldT, &freezeT, &toastT}) *t = std::max(0.f, *t-dt);
  if (shieldT > 0) G(int, 0x576f14) = 0;
  if (!g_set.extras) return;
  float hx = HERO[0], hz = HERO[2]; bool frozen = freezeT > 0;
  if (!frozen && DRAWING) for (int i = 0; i < nHunter && i < NBALL; i++) {
    Ball& b = BALLS[i]; float sp = sqrtf(b.vx*b.vx+b.vz*b.vz), a = atan2f(b.vz, b.vx), w = atan2f(HERO_GZ-b.z, HERO_GX-b.x)-a; while (w > 3.1416f) w -= 6.2832f; while (w < -3.1416f) w += 6.2832f;
    float lim = (.7f+std::min(LEVELNO, 14)*.05f)*dt; a += std::max(-lim, std::min(lim, w)); b.vx = cosf(a)*sp; b.vz = sinf(a)*sp;
  }
  for (Saw& s : saws) if (s.on) { if (!frozen) s.s += dt*(17+std::min(LEVELNO, 20)*.6f); float x, z, d; perimeter(s.s, x, z, d); if (d2(x, z) < .0062f*.0062f) hit(hx, .008f, hz); }
  if (laser.on && !frozen) {
    laser.t += dt;
    if (laser.t > 0 && laser.t-dt <= 0) { laser.axis = rand() & 1; int c = laser.axis ? HERO_GX : HERO_GZ; laser.line = std::max(3, std::min(60, c+(int)rnd(-3, 4))); laser.fired = false; sound(8, hx, .008f, hz, .6f); }
    if (laser.t > 1.7f && laser.t < 2.5f) {
      if (!laser.fired) { laser.fired = true; sound(0x13, .5f, .008f, .5f, 1); }
      int c = laser.axis ? HERO_GX : HERO_GZ; if (abs(c-laser.line) <= 1) hit(hx, .01f, hz);
      if (shieldT <= 0 && grace <= 0 && !KILL) for (int i = 0; i < TRAILN; i++) if (TRAIL[i*4+(laser.axis ? 0 : 2)] == laser.line) TRAIL[i*4+3] = 1;
    }
    if (laser.t > 2.6f) laser.t = -rnd(6, 10)+std::min(LEVELNO, 12)*.25f;
  }
  if (drone.on && !frozen) {
    float tx = hx+cosf(T*.8f)*.03f, tz = hz+sinf(T*.8f)*.03f;      // circles the player instead of covering them
    drone.vx += ((tx-drone.x)*2.2f-drone.vx*1.9f)*dt; drone.vz += ((tz-drone.z)*2.2f-drone.vz*1.9f)*dt;
    float v = sqrtf(drone.vx*drone.vx+drone.vz*drone.vz); if (v > .045f) { drone.vx *= .045f/v; drone.vz *= .045f/v; }
    drone.x += drone.vx*dt; drone.z += drone.vz*dt; drone.t += dt;
    if (drone.t > 7 && !bomb.on) { drone.t = rnd(0, 2); bomb = {true, drone.x, drone.z, 0}; }
  }
  if (bomb.on) { bomb.t += dt; if (bomb.t > 1.15f) { bomb.on = false; if (d2(bomb.x, bomb.z) < .0125f*.0125f && grace <= 0 && !KILL) hit(bomb.x, .009f, bomb.z); else explode(bomb.x, .009f, bomb.z); } }
  if (!pick.type) { pick.next -= dt; if (pick.next <= 0) { pick.type = 1+rand() % 3; pick.x = cell(rnd(6, 57)); pick.z = cell(rnd(6, 57)); pick.t = 14; } return; }
  pick.t -= dt; if (pick.t <= 0) { pick.type = 0; pick.next = rnd(12, 20); return; }
  if (d2(pick.x, pick.z) > .0088f*.0088f) return;
  sound(9, pick.x, .01f, pick.z, 1);
  if (pick.type == 1) { shieldT = 10; toast(L"מגן ל-10 שניות!", L"Shield for 10 seconds!", 0x60c0ff); }
  else if (pick.type == 2) { freezeT = 7; toast(L"האויבים קפאו!", L"Enemies frozen!", 0xa0f0ff); }
  else {
    if (NMINE > 1) { Mine& q = MINES[NMINE-1]; explode(q.x, .01f, q.z); NMINE--; } else if (NBALL > nHunter+nGhost+1) { Ball& q = BALLS[NBALL-1]; explode(q.wx, .006f, q.wz); NBALL--; }
    SCORE += 500; toast(L"בום! אויב אחד פחות", L"Boom! One enemy less", 0xffb040);
  }
  pick.type = 0; pick.next = rnd(14, 24);
}
static void __cdecl hBalls(int dt) { live = true; update(std::min(dt, 100)*.001f); if (freezeT <= 0) ((F1)0x414760)(dt); }
static void __cdecl hMines(int dt) { if (freezeT <= 0) ((F1)0x414fa0)(dt); }

// ---------------------------------------------------------------- drawing
static const float W1[3] = {1, 1, 1}, ICE[3] = {.45f, .8f, 1.1f};
bool G_DrawBall(uint32_t* b, float x, float, float z) {
  if (!R_inLevel || nHunter+nGhost == 0) return false;
  bool isBall = false; for (int t = 0; t < 4; t++) if (b == GA(uint32_t*, 0x57cbb0)[t]) isBall = true;
  if (!isBall) return false;
  for (int i = 0, n = std::min(nHunter+nGhost, NBALL); i < n; i++) if (BALLS[i].wx == x && BALLS[i].wz == z) {
    const float* tint = freezeT > 0 ? ICE : W1; const Ball& q = BALLS[i]; float t = R_Time();
    if (i < nHunter) { float a = DRAWING ? atan2f(HERO[0]-x, HERO[2]-z) : atan2f(q.vx, q.vz); R_DrawOwn(M.hunter, place(x, .0062f, z, -.55f, a, sinf(t*5)*.06f, .0056f), tint, 0); return true; }
    float c = fmodf(T+i*1.7f, 6.f); bool hid = c > 4.2f, flick = hid && (c < 4.8f || c > 5.4f) && ((int)(c*14) & 1); M34 w = place(x, .0062f+sinf(t*3+i)*.0008f, z, -.25f, 3.1416f+atan2f(q.vx, q.vz)*.15f, 0, .006f);
    if (!hid || flick) R_DrawOwn(M.ghost, w, tint, 0);
    R_DrawOwn(M.ghostEyes, w, W1, hid ? .25f : 0); return true;
  }
  return false;
}
static void drawHero(int h, float x, float y, float z, float s, float t) {
  if (h < 1 || h >= (int)M.hero.size()) return; M34 w = place(x, y, z, tilt, yaw, bank, s);
  for (auto& p : M.hero[h]) {
    M34 l = M34::id();
    if (p.anim == 1) l = place(0, .9f, 0, 0, t*26, 0, 1); else if (p.anim == 4) l = place(0, 0, 0, 0, sinf(t*4)*.25f, 0, 1); else if (p.anim == 5) l = place(0, 0, 0, 0, t*2.2f, 0, 1);
    else if (p.anim) { l = place(0, .5f, 0, 0, 0, .35f+sinf(t*70)*.55f, 1); if (p.anim == 3) for (int i = 0; i < 4; i++) l.m[i*3] = -l.m[i*3]; }
    R_DrawOwn(p.mesh, mulM(l, w), W1, 0);
  }
}
static void drawWorld() {
  float t = R_Time(); const float* tint = freezeT > 0 ? ICE : W1;
  for (auto& q : isles) R_DrawOwn(M.crystal, place(q.x, .008f, q.z, 0, q.a, 0, q.s), W1, 0);
  for (Saw& s : saws) if (s.on) { float x, z, d; perimeter(s.s, x, z, d); R_DrawOwn(M.saw, mulM(place(0, 0, 0, 0, 0, s.s*.8f, 1), place(x, .0092f, z, 0, d*1.5708f, 0, .0062f)), tint, 0); }
  if (laser.on && laser.t > 0) {
    float c = cell((float)laser.line), e0 = cell(-2.5f), e1 = cell(65.5f);
    for (float e : {e0, e1}) R_DrawOwn(M.pylon, place(laser.axis ? c : e, .0085f, laser.axis ? e : c, 0, 0, 0, .0042f), W1, 0);
    bool fire = laser.t > 1.7f;
    if (fire || ((int)(laser.t*12) & 1)) {
      float r = fire ? .0011f+.0004f*sinf(t*90) : .00022f, hot[3] = {1, fire ? .75f : .35f, fire ? .7f : .3f}; M34 w = {}; int ax = laser.axis ? 2 : 0;
      w.m[ax] = (e1-e0)/2; w.m[4] = r; w.m[6+2-ax] = r; w.m[9] = laser.axis ? c : (e0+e1)/2; w.m[10] = .0132f; w.m[11] = laser.axis ? (e0+e1)/2 : c; R_DrawOwn(M.beam, w, hot, 1);
    }
  }
  if (drone.on) { M34 w = place(drone.x, .036f+sinf(t*2.4f)*.0015f, drone.z, .15f, atan2f(drone.vx, drone.vz), 0, .0075f); R_DrawOwn(M.drone, w, tint, 0); R_DrawOwn(M.droneRotor, w, W1, 0); }
  if (bomb.on) {
    float k = bomb.t/1.15f; static const float red[3] = {1, .18f, .1f}; R_DrawOwn(M.bomb, place(bomb.x, .034f-.023f*k*k, bomb.z, k*2, 0, k*3, .0042f), W1, 0);
    R_DrawOwn(M.ring, place(bomb.x, .0086f, bomb.z, 0, 0, 0, .0125f*(1.15f-.15f*k)), red, .9f); R_DrawOwn(M.ring, place(bomb.x, .0086f, bomb.z, 0, 0, 0, .0125f*(1-k)+.001f), red, .9f);
  }
  if (pick.type && (pick.t > 3 || ((int)(pick.t*8) & 1))) {
    float y = .0155f+sinf(t*3)*.0012f; R_DrawOwn(pick.type == 1 ? M.shield : pick.type == 2 ? M.freeze : M.bomb, place(pick.x, y, pick.z, .5f, 3.1416f+sinf(t*1.6f)*.7f, 0, .006f), W1, 0); R_DrawOwn(M.ring, place(pick.x, y, pick.z, sinf(t*2)*.5f, t, cosf(t*2)*.5f, .0066f), W1, 0);
  }
  if (shieldT > 0 && (shieldT > 2 || ((int)(shieldT*8) & 1))) for (int i = 0; i < 3; i++) R_DrawOwn(M.ring, place(HERO[0], HERO[1]+.003f, HERO[2], t*2+i*1.05f, t*1.3f+i*2.1f, i*1.05f, .0088f), W1, 0);
}
void G_DrawPlayer(float x, float y, float z, float angle, float amp) {
  float t = R_Time(), dt = std::max(.001f, std::min(.1f, t-lastT)), vx = (x-lastX)/dt, vz = (z-lastZ)/dt; lastX = x; lastZ = z; lastT = t;
  float v = sqrtf(vx*vx+vz*vz), k = 1-expf(-dt*11);
  if (v > .004f && v < 2) { float a = atan2f(vx, vz)-yaw; while (a > 3.1416f) a -= 6.2832f; while (a < -3.1416f) a += 6.2832f; yaw += a*k; bank += (std::max(-.5f, std::min(.5f, -a*.7f))-bank)*k; tilt += (.22f-tilt)*k; } else { tilt -= tilt*k; bank -= bank*k; idle += dt; }
  if (v > .004f) idle = 0; else if (idle > 1.5f) { float a = 3.1416f-yaw; while (a > 3.1416f) a -= 6.2832f; while (a < -3.1416f) a += 6.2832f; yaw += a*(1-expf(-dt*4)); }     // at rest, turn to the player
  if (g_set.hero) drawHero(g_set.hero, x, y+.0066f+sinf(t*3.1f)*.0004f, z, .0056f, t);
  else {     // the original five-part ship
    auto f = (void(__cdecl*)(uint32_t*, float, float, float))0x40bea0; float c = cosf(angle)*amp, s = sinf(angle)*amp, yy = y+.006f; uint32_t* foot = G(uint32_t*, 0x5aef6c);
    f(G(uint32_t*, 0x57de38), x, y, z); f(G(uint32_t*, 0x57eef0), x, y, z); f(foot, x+c, yy, z+s); f(foot, x-s, yy, z+c); f(foot, x-c, yy, z-s); f(foot, x+s, yy, z-c);
  }
  if (R_inLevel && live && g_set.extras) drawWorld();
}
static void __cdecl hPlayer(float x, float y, float z, float a, float m) { G_DrawPlayer(x, y, z, a, m); }
int G_MeshMaterial(MeshHdr* h, float* mat, float*) { mat[0] = h->n <= 48 ? .8f : .22f; return 0; }     // flat menu plates stay matt, or the sun washes out their text

// ---------------------------------------------------------------- on-screen display
static std::wstring num(int v) { return std::to_wstring(v); }
static void hud() {
  float u = R_H()/1080.f, W = (float)R_W(), H = (float)R_H(), m = 26*u, h = 64*u; bool he = g_set.hebrew != 0; int th = (int)(46*u); float ty = (h-th*1.25f)/2; const uint32_t P = 0x1c2c50;
  auto panel = [&](float x, float y, float w) { R_Panel(x, y, w, h, h*.5f, P, .62f); };
  // lives
  int n = std::max(0, LIVES), sh = std::min(n, 5); float w = 30*u+std::max(1, sh)*50*u+(n > 5 ? 60*u : 0); panel(m, m, w);
  for (int i = 0; i < sh; i++) R_Icon(L"hear", m+16*u+i*50*u, m+9*u, 46*u, 1);
  if (n > 5) R_TextAt(num(n), m+20*u+sh*50*u, m+ty, th, 0xffffff, 0, 1);
  // time
  int s = std::max(0, TIMELEFT) >> 10; w = 190*u; float x = W-m-w; panel(x, m, w); R_Icon(L"clck", x+w-h+6*u, m+6*u, h-12*u, 1); bool low = s < 11; R_TextAt(num(s), x+(w-h)*.5f+8*u, m+ty, th, low ? 0xff5040 : 0xffffff, 1, low ? .55f+.45f*sinf(R_Time()*9) : 1);
  // filled area
  float bw = 560*u, bx = (W-bw)/2, pc = std::min(100, std::max(0, PERCENT))/100.f, ix = bx+14*u, iw = bw-28*u, ih = h-28*u; panel(bx, m, bw); R_Panel(ix, m+14*u, iw, ih, h, 0x0a1020, .8f);
  if (pc > .005f) { float fw = std::max(ih, iw*pc); R_Panel(he ? ix+iw-fw : ix, m+14*u, fw, ih, h, pc > .8f ? 0x60ff80 : pc > .5f ? 0xffd040 : 0x40b0ff, 1); }
  R_TextAt(num((int)(pc*100+.5f))+L"%", W/2, m+ty+2*u, (int)(40*u), 0xffffff, 1, 1);
  // level and score
  std::wstring lv = (he ? L"שלב " : L"Level ")+num(std::max(1, LEVELNO)), sc = (he ? L"ניקוד " : L"Score ")+num(std::max(0, SCORE));
  w = 240*u; x = he ? W-m-w : m; panel(x, H-m-h, w); R_TextAt(lv, x+w/2, H-m-h+ty, th, 0xffe080, 1, 1); w = 360*u; x = he ? m : W-m-w; panel(x, H-m-h, w); R_TextAt(sc, x+w/2, H-m-h+ty, th, 0xffffff, 1, 1);
  // active power-ups and announcements
  float y = m+h+14*u;
  auto bar = [&](float tm, float full, uint32_t c, const wchar_t* t) { if (tm <= 0) return; R_Panel(W/2-150*u, y, 300*u, 40*u, 20*u, P, .6f); R_Panel(W/2-144*u, y+6*u, std::max(28*u, 288*u*tm/full), 28*u, 14*u, c, .75f); R_TextAt(t, W/2, y+1*u, (int)(30*u), 0xffffff, 1, 1); y += 48*u; };
  bar(shieldT, 10, 0x3080ff, he ? L"מגן" : L"Shield"); bar(freezeT, 7, 0x60d8ff, he ? L"הקפאה" : L"Freeze");
  if (toastT > 0) R_TextAt(toastS, W/2, H*.27f-(2.2f-toastT)*18*u, (int)(76*u), toastC, 1, std::min(1.f, toastT*1.5f));
  if (laser.on && laser.t > 0 && laser.t < 1.7f && ((int)(laser.t*6) & 1)) R_TextAt(he ? L"זהירות, לייזר!" : L"Laser warning!", W/2, H*.82f, (int)(52*u), 0xff5040, 1, 1);
}
void G_FrameEnd() {
  if (R_hudSeen && R_inLevel) hud(); R_hudSeen = 0;
  if (R_levelMsg > .02f) R_TextAt((g_set.hebrew ? L"שלב " : L"Level ")+num(std::max(1, LEVELNO)), R_W()/2.f, R_H()*.36f, R_H()/6, 0xffd850, 1, std::min(1.f, R_levelMsg*1.2f)); R_levelMsg = 0;
  static bool f2 = false; bool k = (GetAsyncKeyState(VK_F2) & 0x8000) && GetForegroundWindow() == G(HWND, gm::HWND_) && !g_test;
  if (k && !f2) { g_set.hero = (g_set.hero+1) % 6; SaveSettings(); }
  f2 = k; if (!built) { built = true; buildModels(); srand(GetTickCount()); }
}
// Replaces the game's own "was the player hit?" test, so nothing can slip in between the shield and the check.
static int __cdecl hKilled() {
  if (shieldT > 0 && TIMELEFT > 0 && TRAILN < 480) { for (int i = 0; i < TRAILN; i++) TRAIL[i*4+3] = 0; G(int, 0x576f14) = 0; KILL = 0; }
  if (g_test && KILL) logf("player hit, trail %d time %d", TRAILN, TIMELEFT);
  return KILL;
}
int g_testLevel = 0;
static void __cdecl hLevel(char* p) { if (g_testLevel > 1) { p += (g_testLevel-1)*28; LEVELNO = g_testLevel-1; g_testLevel = 0; } ((void(__cdecl*)(char*))0x417150)(p); }
void G_Install() { if (g_test) patchCall(0x422859, (void*)hLevel); patchCall(0x417385, (void*)hSpawnBalls); patchCall(0x418500, (void*)hBalls); patchCall(0x418506, (void*)hMines); patchJmp(0x41eab0, (void*)hPlayer); patchCall(0x417b49, (void*)hKilled); }

// ---------------------------------------------------------------- settings
static std::wstring ini() { return g_dir + L"..\\AirXonixHD.ini"; }
static int gi(const wchar_t* k, int d) { return GetPrivateProfileIntW(L"hd", k, d, ini().c_str()); }
static void si(const wchar_t* k, int v) { WritePrivateProfileStringW(L"hd", k, std::to_wstring(v).c_str(), ini().c_str()); }
void LoadSettings() {
  Settings& s = g_set; s.w = gi(L"width", 0); s.h = gi(L"height", 0);
  if (s.w < 640 || s.h < 480) { DEVMODEW d = {}; d.dmSize = sizeof d; EnumDisplaySettingsW(0, ENUM_CURRENT_SETTINGS, &d); s.w = d.dmPelsWidth; s.h = d.dmPelsHeight; }
  s.fullscreen = gi(L"fullscreen", 1); s.vsync = gi(L"vsync", 1); s.quality = gi(L"quality", 2); s.hebrew = gi(L"hebrew", 1); s.hero = std::max(0, std::min(5, gi(L"hero", 1))); s.extras = gi(L"extras", 1); s.msaa = gi(L"msaa", 4);
}
void SaveSettings() {
  Settings& s = g_set; si(L"width", s.w); si(L"height", s.h); si(L"fullscreen", s.fullscreen); si(L"vsync", s.vsync); si(L"quality", s.quality); si(L"hebrew", s.hebrew); si(L"hero", s.hero); si(L"extras", s.extras); si(L"msaa", s.msaa);
}
