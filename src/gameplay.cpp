// New gameplay: heroes, enemies, obstacles, power-ups, and the on-screen display.
#include "models.h"
#include <math.h>
#include <stdlib.h>
#include <algorithm>
#include <mutex>
#include <thread>
const wchar_t* const kHeroHe[HEROES] = {L"הכלי המקורי", L"רובוט", L"דבורה", L"חתול מעופף", L"חייזר", L"מסוק", L"דרקון", L"פינגווין סילון", L"אסטרונאוט", L"חד-קרן מעופף", L"מטוס דו-כנפי", L"כריש מעופף", L"וגה, רוכבת הרחפת", L"מכשפה על מטאטא", L"דינוזאור סילון", L"אביר חלל", L"בובספוג", L"מריו", L"סוניק", L"פיקאצ'ו"};
const wchar_t* const kHeroEn[HEROES] = {L"Original ship", L"Robot", L"Bee", L"Flying cat", L"Alien", L"Helicopter", L"Dragon", L"Jet penguin", L"Astronaut", L"Winged unicorn", L"Biplane", L"Flying shark", L"Vega, scooter courier", L"Witch on a broom", L"Jet dinosaur", L"Space knight", L"SpongeBob", L"Mario", L"Sonic", L"Pikachu"};
static const uint32_t kTrail[HEROES] = {0x60b0ff, 0x40e0ff, 0xffc020, 0xff80b0, 0x60ff80, 0xff6040, 0xff7020, 0x80c8ff, 0x50a0ff, 0xff70e0, 0xffd040, 0x40a0ff, 0xff50e0, 0xb050ff, 0x50e860, 0x40e8ff, 0xffea20, 0xe02020, 0x1870ff, 0xffe020};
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
#define SPEED G(float, 0x576f34)              // cells per millisecond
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
static float cell(float i) { return .4f+(i+.5f)*.2f/64; }
static float rnd(float a, float b) { return a+(b-a)*(rand() & 32767)/32767.f; }

static const float W1[3] = {1, 1, 1}, ICE[3] = {.45f, .8f, 1.1f}, LOOT[3] = {.12f, 1, .65f};
static bool built = false, live = false;      // live: the play loop is running
static int nHunter, nGhost;                   // special balls come first in the ball table
static float T;                               // seconds of play in this level
static float grace, shieldT, freezeT, toastT;
static std::wstring toastS;
static uint32_t toastC;
// ---------------------------------------------------------------- sparks, camera shake
struct Dot { float p[3], v[3], c[3], size, life, t, g; };
static std::vector<Dot> dots;
static float shake = 0, flashT = 0, flash[3];
static void emit(float x, float y, float z, int n, float spread, float up, float size, float life, uint32_t col, float bright, float grav) {
  for (int i = 0; i < n && dots.size() < 1500; i++) {
    float a = rnd(0, 6.2832f), v = spread*rnd(.2f, 1); Dot d = {{x, y, z}, {cosf(a)*v, up*rnd(.3f, 1), sinf(a)*v}, {}, size*rnd(.6f, 1.2f), life*rnd(.6f, 1), 0, grav};
    for (int k = 0; k < 3; k++) { float q = ((col >> (16-8*k)) & 255)/255.f; d.c[k] = q*q*bright; } dots.push_back(d);
  }
}
static void confetti(float x, float y, float z, int n) { static const uint32_t c[] = {0xff4060, 0xffd040, 0x40ff80, 0x40a0ff, 0xff60ff}; for (int i = 0; i < n; i++) emit(x, y, z, 1, .06f, .11f, .0035f, 1.5f, c[i % 5], 2.2f, .11f); }
static void __cdecl explode(float x, float y, float z) {      // also takes the place of the game's own three calls
  ((void(__cdecl*)(float, float, float))0x415980)(x, y, z);
  if (!R_inLevel) return; shake = 1; flashT = .45f; flash[0] = x; flash[1] = y+.01f; flash[2] = z; emit(x, y, z, 60, .07f, .09f, .004f, .8f, 0xff9030, 3, .12f); emit(x, y, z, 24, .02f, .02f, .014f, .35f, 0xffc060, 1.6f, 0);
}
static void drawDots(float dt) {
  static std::vector<Spark> q; q.clear();
  for (size_t i = 0; i < dots.size();) { Dot& d = dots[i]; d.t += dt; if (d.t >= d.life) { dots[i] = dots.back(); dots.pop_back(); continue; } d.v[1] -= d.g*dt; for (int k = 0; k < 3; k++) d.p[k] += d.v[k]*dt; if (d.g > 0 && d.p[1] < .002f) { d.p[1] = .002f; d.v[1] *= -.45f; } float f = 1-d.t/d.life; Spark s = {{d.p[0], d.p[1], d.p[2]}, d.size*(.4f+.6f*f), {d.c[0]*f, d.c[1]*f, d.c[2]*f}}; q.push_back(s); i++; }
  R_Sparks(q.data(), (int)q.size());
}

struct Saw { float s; bool on; };
struct Laser { bool on; float t; int axis, line; bool fired; };
struct Drone { bool on; float x, z, vx, vz, t; };
struct Bomb { bool on; float x, z, t; };
struct Pick { int type; float x, z, t, next; };
struct Rocket { bool on; float x, y, z, a, t, next; };
struct Twister { bool on; float x, z, a, t; };
struct Orb { float x, z, vx, vz; };
struct Boss { bool on; float x, z, t, hurt, next, dying; };
struct Isle { float x, z, s, a; };
static Saw saws[2]; static Laser laser; static Drone drone; static Bomb bomb; static Pick pick; static std::vector<Isle> isles;
static Rocket rocket; static Twister twister; static Boss boss; static std::vector<Orb> orbs; static float turboT, doubleT, partyT, smokeT; static int lastPct, lastScore; static float ptsMul = 0;
const float BOSS_HP = 55;
// Sky heist: collect sacks, carry them to the depot, and keep away from the patrols that the alarm brings
struct Sack { bool on; float x, z, wait; }; struct Patrol { float x, z, a, stun; };
static Sack sacks[3]; static std::vector<Patrol> patrols; static int haul = 0; static float alarm = 0, depotX, depotZ, patrolNext; static bool wasKill = false;
static float idle = 0, yaw = 0, tilt = 0, bank = 0, lastX, lastZ, lastT;

static void toast(const wchar_t* he, const wchar_t* en, uint32_t col) { toastS = g_set.hebrew ? he : en; toastC = col; toastT = 2.2f; }
static void hit(float x, float y, float z) {
  if (grace > 0 || KILL) return;
  explode(x, y, z); if (shieldT > 0) { grace = .6f; return; }
  KILL = 1; G(int, 0x578994) = 1; G(float, 0x576f20) = G(float, 0x576f24) = 0; grace = 3.5f;
}
static float d2(float x, float z) { float a = HERO[0]-x, b = HERO[2]-z; return a*a+b*b; }

// ---------------------------------------------------------------- surprise party (the gift box, or F7)
static std::wstring song() {      // the player's own file if one was chosen, otherwise the tune that comes with the mod
  std::wstring s = g_set.song; if (s.size() && GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES) return s;
  s = g_dir+L"music\\party.mp3"; return s;
}
static void partyEnd() { if (partyT <= 0) return; partyT = 0; Music_Stop(); G(float, 0x515a6c) = 1; }
static void party() {
  if (partyT > 0) { partyEnd(); return; } partyT = 20; std::wstring f = song(); if (!Music_Play(f, f == g_set.song ? g_set.songStart : 0) && g_set.song.size()) Music_Play(g_dir+L"music\\party.mp3");
  confetti(HERO[0], .02f, HERO[2], 60); toast(L"נפלתם בפח! מסיבה!", L"You got tricked! Party time!", 0xff80e0);
}

// ---------------------------------------------------------------- sky heist
static void heistReset(bool all) {
  if (all) haul = 0; alarm = 0; patrols.clear(); patrolNext = 0; wasKill = false; for (int i = 0; i < 3; i++) sacks[i] = {false, 0, 0, 1.5f+i*2.5f};
  static const int side[] = {0, 1, 3}; int s = side[rand() % 3]; float c = cell(rnd(14, 49)); depotX = s == 0 ? cell(0) : s == 1 ? cell(63) : c; depotZ = s == 3 ? cell(63) : cell(rnd(26, 52));
}
static void heist(float dt, bool frozen) {
  bool down = KILL != 0; if (down && !wasKill) { if (haul) toast(L"חצי מהשלל אבד!", L"Half the loot is gone!", 0xff6050); haul = haul/200*100; alarm = std::max(0.f, alarm-2); patrols.clear(); patrolNext = 3; } wasKill = down;
  for (Sack& q : sacks) {
    if (!q.on) { if ((q.wait -= dt) <= 0) { for (int k = 0; k < 30; k++) { q.x = cell(rnd(5, 58)); q.z = cell(rnd(5, 58)); if (d2(q.x, q.z) > .03f*.03f) break; } q.on = true; } continue; }
    if (d2(q.x, q.z) > .0085f*.0085f || down) continue;
    int worth = 500+100*(int)rnd(0, 6)+std::min(LEVELNO, 20)*50; q.on = false; q.wait = rnd(4, 8); haul += worth; alarm = std::min(5.f, alarm+1); sound(9, q.x, .01f, q.z, 1); emit(q.x, .012f, q.z, 30, .05f, .07f, .004f, .9f, 0x30e8b0, 2.4f, .1f); toast(L"שלל ביד! למחסן הזוהר", L"Got the loot! To the glowing depot", 0x60ffd0);
  }
  if (haul > 0 && !down && d2(depotX, depotZ) < .012f*.012f) {
    int b = haul*(2+(int)ceilf(alarm))/2; SCORE += b; std::wstring n = std::to_wstring(b); toast((L"המשלוח הגיע! +"+n).c_str(), (L"Delivered! +"+n).c_str(), 0xffe040); confetti(depotX, .02f, depotZ, 90); sound(9, depotX, .01f, depotZ, 1); haul = 0; alarm = 0; for (auto& p : patrols) emit(p.x, .02f, p.z, 20, .04f, .05f, .005f, .6f, 0x80a0ff, 2, .05f); patrols.clear();
  }
  int want = std::min(4, (int)ceilf(alarm-.01f)); float near2 = 1; if ((int)patrols.size() > want) patrols.pop_back();
  if ((int)patrols.size() < want && (patrolNext -= dt) <= 0) { float x = HERO[0] < .5f ? cell(70) : cell(-6), z = HERO[2] < .5f ? cell(70) : cell(-6); patrols.push_back({x, z, atan2f(HERO[0]-x, HERO[2]-z), 0}); patrolNext = 2.5f; sound(8, x, .01f, z, .6f); }
  if (frozen) return; float v = .024f+.0035f*alarm;
  for (size_t i = 0; i < patrols.size(); i++) {
    Patrol& p = patrols[i]; float a = atan2f(HERO[0]-p.x, HERO[2]-p.z)-p.a; a = remainderf(a, 6.2832f); float lim = 1.9f*dt; p.a += std::max(-lim, std::min(lim, a)); p.stun = std::max(0.f, p.stun-dt); float s = p.stun > 0 ? -.5f*v : v; p.x += sinf(p.a)*s*dt; p.z += cosf(p.a)*s*dt;
    for (size_t j = 0; j < patrols.size(); j++) if (j != i) { float x = p.x-patrols[j].x, z = p.z-patrols[j].z, q = x*x+z*z; if (q < .018f*.018f && q > 1e-9f) { q = sqrtf(q); p.x += x/q*.02f*dt; p.z += z/q*.02f*dt; } }
    float q = d2(p.x, p.z); near2 = std::min(near2, q); if (q < .0062f*.0062f && p.stun <= 0 && grace <= 0 && !down) { hit(HERO[0], .01f, HERO[2]); p.stun = 2.5f; }
  }
  if (near2 > .045f*.045f) alarm = std::max(0.f, alarm-.14f*dt);      // out of their sight it calms down
}
static void drawHeist(float t, const float* tint) {
  for (int i = 0; i < 3; i++) if (sacks[i].on) { float y = .013f+sinf(t*2.6f+i)*.001f; R_DrawOwn(M.loot, place(sacks[i].x, y, sacks[i].z, .35f, t*1.1f+i, 0, .0062f), W1, 0); R_DrawOwn(M.ring, place(sacks[i].x, .0035f, sacks[i].z, 0, 0, 0, .0075f+.0008f*sinf(t*5)), LOOT, .6f); }
  R_DrawOwn(M.depot, place(depotX, .0082f, depotZ, 0, t*.4f, 0, .0095f), W1, 0);
  if (haul > 0) { M34 w = {}; float r = .0016f+.0005f*sinf(t*6); w.m[1] = .05f; w.m[3] = r; w.m[8] = r; w.m[9] = depotX; w.m[10] = .056f; w.m[11] = depotZ; R_DrawOwn(M.column, w, W1, .35f); }
  for (size_t i = 0; i < patrols.size(); i++) { Patrol& p = patrols[i]; M34 w = place(p.x, .0165f+sinf(t*4+i*2.f)*.0008f, p.z, .08f, p.a, p.stun > 0 ? sinf(t*20)*.3f : sinf(t*2+i)*.08f, .0062f); R_DrawOwn(M.patrol, w, tint, 0); R_DrawOwn(M.siren[((int)(t*7)+i) & 1], w, W1, 0); }
}
// ---------------------------------------------------------------- 3D views
static const int VK_DIR[4] = {VK_UP, VK_RIGHT, VK_DOWN, VK_LEFT};
static const uint32_t CUSTOM[4] = {0x5b0cd4, 0x5b0ce0, 0x5b0cd8, 0x5b0cdc}, FLAG[4] = {0x576ef0, 0x576efc, 0x576ef4, 0x576ef8};
static int heading = 0; static bool armed[8], outro = false;     // heading: 0 away, 1 right, 2 towards, 3 left (as seen on the classic screen)
static float camW = 0, camW2 = 0, camYaw = 0, camP[3], camF[3], camFov = 1; static bool camInit = false;
static float shakeNow = 0, shakeClock = 0;      // fixed for a whole frame: a camera that moves within one would start a new view and clear the depth
static bool turning() { return g_set.view >= 2; }
static void __cdecl hKeys() {     // in the views that turn with the player, left and right are turns
  int ev = 0; if (G(uint32_t*, 0x44a268) != G(uint32_t*, 0x44a2d4)) ev = *G(int*, 0x44a268);
  ((void(__cdecl*)())0x4177c0)(); if (!turning()) return; const unsigned char* keys = GA(unsigned char, gm::KEYS); bool held = false;
  for (int i = 0; i < 8; i++) {
    int vk = i < 4 ? VK_DIR[i] : G(int, CUSTOM[i-4]); if (vk <= 0 || vk > 287) continue; if (i >= 4 && vk == VK_DIR[i-4]) continue;
    if (ev == vk && armed[i]) { armed[i] = false; int d = i & 3; if (!(DRAWING && d == 2)) heading = (heading+d) & 3; }
    if (keys[vk] & 0x80) held = true; else armed[i] = true;
  }
  if (DRAWING || held) for (int i = 0; i < 4; i++) G(int, FLAG[i]) = i == heading; else for (uint32_t f : FLAG) G(int, f) = 0;
}
static void camTick(float dt) {
  bool on = live && !outro && R_inLevel && g_set.view; float k = on ? 1-expf(-dt*2.6f) : 1-expf(-dt*4); camW += ((on ? 1.f : 0.f)-camW)*k; if (!R_inLevel) camW = 0; if (!on && camW < .004f) camW = 0;
  on = live && !outro && R_inLevel && g_set.dual == 1 && !g_set.view; camW2 += ((on ? 1.f : 0.f)-camW2)*(1-expf(-dt*3)); if (!R_inLevel || (!on && camW2 < .004f)) camW2 = 0;
  float want = g_set.view >= 2 ? heading*1.570796f : 0, d = want-camYaw; d = remainderf(d, 6.28318f); camYaw += d*(1-expf(-dt*(g_set.view == 3 ? 9 : 6.5f)));
  shake = std::max(0.f, shake-dt*2.2f); shakeNow = shake; shakeClock = R_Time(); flashT = std::max(0.f, flashT-dt);
}
static void n3(float* a) { float l = sqrtf(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]); if (l > 1e-9f) for (int i = 0; i < 3; i++) a[i] /= l; }
float G_CamWeight() { return R_inLevel ? camW : 0; }
bool G_Camera(float* c, float* m, float* f, bool second) {      // the second screen shows the close view next to the classic one, and the other way round
  const int view = second ? 1 : g_set.view; const float camW = second ? camW2 : ::camW;
  if (!R_inLevel || (camW <= 0 && shakeNow <= 0) || (c[0] == 0 && c[1] == 0 && c[2] == 0)) return false;
  float w = camW*camW*(3-2*camW), s = sinf(camYaw), q = cosf(camYaw), hx = HERO[0], hy = .008f+HERO[1]*.4f, hz = HERO[2]; float p[3], l[3], fov = 1;
  if (view == 3) { p[0] = hx+s*.003f; p[1] = hy+.0085f; p[2] = hz+q*.003f; l[0] = hx+s*.06f; l[1] = hy-.0045f; l[2] = hz+q*.06f; fov = .62f; }
  else { float b = view == 2 ? .048f : .060f, h = view == 2 ? .030f : .043f, a = view == 2 ? .034f : .026f; p[0] = hx-s*b; p[1] = hy+h; p[2] = hz-q*b; l[0] = hx+s*a; l[1] = .004f; l[2] = hz+q*a; fov = .80f; }
  if (camW > 0) {
    float d[3] = {l[0]-p[0], l[1]-p[1], l[2]-p[2]}; n3(d); float g[3]; for (int i = 0; i < 3; i++) { c[i] += (p[i]-c[i])*w; g[i] = m[6+i]+(d[i]-m[6+i])*w; } n3(g);
    float r[3] = {g[2], 0, -g[0]}; n3(r); float e[3] = {r[1]*g[2]-r[2]*g[1], r[2]*g[0]-r[0]*g[2], r[0]*g[1]-r[1]*g[0]}; for (int i = 0; i < 3; i++) { m[i] = r[i]; m[3+i] = e[i]; m[6+i] = g[i]; } *f *= 1+(fov-1)*w;
  }
  if (shakeNow > 0) { float t = shakeClock*38, a = shakeNow*shakeNow*(view && camW > .5f ? .0011f : .0022f); for (int i = 0; i < 3; i++) c[i] += (m[i]*sinf(t)+m[3+i]*sinf(t*1.31f+1))*a; }
  return true;
}
static void __cdecl hLevelDone() { outro = true; partyEnd(); ((void(__cdecl*)())0x418df0)(); }
static void __cdecl hGameDone() { outro = true; partyEnd(); ((void(__cdecl*)())0x419590)(); }

// ---------------------------------------------------------------- level set-up
static void island(int cx, int cz, int r) {
  for (int z = cz-r; z <= cz+r; z++) for (int x = cx-r; x <= cx+r; x++) if ((x-cx)*(x-cx)+(z-cz)*(z-cz) <= r*r+r*.6f) MAPC[z*64+x] = 0x20;
  isles.push_back({cell((float)cx), cell((float)cz), .0032f+r*.0005f, rnd(0, 6.28f)});
}
static void __cdecl hSpawnBalls(int soft, int hard, float speed) {
  nHunter = nGhost = 0; T = 0; grace = 2.5f; shieldT = freezeT = toastT = 0; isles.clear(); saws[0] = saws[1] = {}; laser = {}; drone = {}; bomb = {}; pick = {}; pick.next = rnd(9, 15);
  int ch = g_set.challenge;
  int L = LEVELNO + (ch == 2 ? 10 : ch == 1 ? 5 : 0);
  if (ch == 1) { speed *= 1.25f; hard += 1; }
  else if (ch == 2) { speed *= 1.45f; soft += 2; hard += 1; }
  if (g_set.extras || ch > 0) {
    bool empty = true; for (int z = 3; z < 61 && empty; z++) for (int x = 3; x < 61; x++) if (MAPC[z*64+x]) { empty = false; break; }
    if (empty && L >= 2) for (int i = 0, n = std::min(2+L/3, 6); i < n; i++) for (int k = 0; k < 40; k++) {
      int x = (int)rnd(10, 53), z = (int)rnd(10, 53); bool ok = true;
      for (auto& q : isles) { float a = q.x-cell((float)x), b = q.z-cell((float)z); if (a*a+b*b < .045f*.045f) ok = false; }
      if (ok) { island(x, z, 1+(rand() & 1)+(L > 6)); break; }
    }
    if (L >= 2) nHunter = L >= 9 ? 2 : 1;
    if (L >= 4) nGhost = L >= 11 ? 2 : 1;
    if (ch == 2) { nHunter = std::max(nHunter, 2); nGhost = std::max(nGhost, 2); }
    if (L >= 3) saws[0] = {134, true};
    if (L >= 8) saws[1] = {180, true};
    if (L >= 5) { laser.on = true; laser.t = -6; }
    if (L >= 6) { drone.on = true; drone.x = .5f; drone.z = .62f; }
  }
  ((void(__cdecl*)(int, int, float))0x4141f0)(soft+nHunter+nGhost, hard, speed);
  rocket = {}; twister = {}; boss = {}; orbs.clear(); dots.clear(); turboT = doubleT = 0; heistReset(L <= 1); partyEnd(); lastPct = 0; lastScore = -1; live = outro = false; heading = 0; camYaw = 0; shake = 0;
  if (ptsMul > 0) { G(float, 0x576e40) = ptsMul; ptsMul = 0; }
  if (g_set.extras || ch > 0) {
    if (L >= 4 && L % 5) { twister = {true, cell(rnd(16, 48)), cell(rnd(16, 48)), rnd(0, 6.28f), 0}; }
    if (L >= 5) rocket.next = rnd(6, 9);
    if (L % 5 == 0 || (ch == 2 && LEVELNO >= 15)) { boss.on = true; boss.x = boss.z = .5f; boss.next = 4; }
  }
  if (ch == 2) {
    partyT = 9999.f; std::wstring f = song(); if (!Music_Play(f, f == g_set.song ? g_set.songStart : 0) && g_set.song.size()) Music_Play(g_dir+L"music\\party.mp3");
    toast(L"אקסטרים אולטרה ריקרול!", L"Extreme Ultra Rickroll!", 0xff50e0);
  }
  static const int moods[] = {0, 0, 1, 0, 2, 0, 3, 1, 0, 2}; R_Mood(g_set.mood ? moods[L % 10] : 0);
  R_inLevel = true; logf("level %d (eff %d, ch %d): balls %d+%d hunters %d ghosts %d islands %d speed %.4f", LEVELNO, L, ch, soft, hard, nHunter, nGhost, (int)isles.size(), speed);
}
void G_Test(int w) {
  if (w == 90 || w == 91) { g_set.heist = w == 90; heistReset(true); return; } if (w == 92) { sacks[0] = {true, HERO[0], HERO[2], 0}; return; } if (w == 93) { depotX = HERO[0]; depotZ = HERO[2]; return; } if (w == 94) { patrols.push_back({HERO[0]+.014f, HERO[2]+.012f, 3.9f, 1.2f}); alarm = 5; return; }
  if (w >= 20 && w < 24) { g_set.view = w-20; return; } if (w >= 30 && w < 33) { g_set.stereo = w-30; return; } if (w >= 80 && w < 83) { g_set.dual = w-80; return; } if (w >= 40 && w < 44) { R_Mood(w-40); return; } if (w == 50) { party(); return; } if (w == 51) { boss.on = true; boss.x = boss.z = .5f; boss.next = .3f; return; } if (w == 52) { twister = {true, .5f, .52f, 0, 0}; return; } if (w == 53) { rocket.next = .01f; return; } if (w == 54) { turboT = 8; doubleT = 12; return; } if (w == 55) { boss.hurt = 99; return; }
  if (w >= 70 && w < 74) { heading = w-70; return; } if (w == 60) { HERO_GX = 32; HERO_GZ = 64; return; }
  if (w >= 61 && w <= 68) { pick = {w-60, HERO[0]+.012f, HERO[2]+.012f, 14, 0}; return; }
  if (w >= 1 && w <= 3) pick = {w, HERO[0]+.01f, HERO[2]+.012f, 14, 0}; else if (w == 4) { laser.on = true; laser.t = -.01f; } else if (w == 5) bomb = {true, .5f, .5f, 0}; else if (w == 6) shieldT = 10; else if (w == 7) freezeT = 7;
}
void G_AtlasLoaded(const uint32_t* l) { for (; *l; l += 4) if (*l == 0x6d313031) { R_inLevel = live = false; partyEnd(); R_Mood(0); } }       // 'm101': back in the menu

// ---------------------------------------------------------------- play loop
static void perimeter(float s, float& x, float& z, float& dir) {        // ring on the frame around the field, 264 cells long
  s = fmodf(s+2640, 264); const float a = -2, b = 64;
  if (s < 66) { x = a+s; z = a; dir = 0; } else if (s < 132) { x = b; z = a+s-66; dir = 1; } else if (s < 198) { x = b-(s-132); z = b; dir = 0; } else { x = a; z = b-(s-198); dir = 1; }
  x = cell(x); z = cell(z);
}
static void update(float dt) {
  T += dt; for (float* t : {&grace, &shieldT, &freezeT, &toastT, &turboT, &doubleT}) *t = std::max(0.f, *t-dt);
  if (shieldT > 0) G(int, 0x576f14) = 0;
  // a big area closed in one go
  int pc = PERCENT, up = pc-lastPct; lastPct = pc;
  if (T > .5f && up >= 12) { int bonus = up >= 25 ? 2000 : 1000; SCORE += bonus; toast(up >= 25 ? L"מהלך אגדי! +2000" : L"מהלך ענק! +1000", up >= 25 ? L"Legendary move! +2000" : L"Huge move! +1000", 0xffe040); confetti(HERO[0], .016f, HERO[2], up >= 25 ? 160 : 90); }
  if (turboT > 0) SPEED = std::max(SPEED, .046f);
  if (doubleT > 0 && ptsMul <= 0) { ptsMul = G(float, 0x576e40); G(float, 0x576e40) = ptsMul*2; } else if (doubleT <= 0 && ptsMul > 0) { G(float, 0x576e40) = ptsMul; ptsMul = 0; }
  if (g_set.heist) heist(dt, freezeT > 0);
  if (!g_set.extras) return;
  float hx = HERO[0], hz = HERO[2]; bool frozen = freezeT > 0;
  if (!frozen && DRAWING) for (int i = 0; i < nHunter && i < NBALL; i++) {
    Ball& b = BALLS[i]; float sp = sqrtf(b.vx*b.vx+b.vz*b.vz), a = atan2f(b.vz, b.vx), w = atan2f(HERO_GZ-b.z, HERO_GX-b.x)-a; w = remainderf(w, 6.2832f);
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
  // rocket turret: one slow homing rocket at a time
  if (rocket.next > 0 && !rocket.on && !frozen) { rocket.next -= dt; if (rocket.next <= 0) { float x = cell(-2.5f), z = cell(66); rocket = {true, x, .02f, z, atan2f(hx-x, hz-z), 0, 0}; sound(0x13, x, .01f, z, .8f); } }
  if (rocket.on && !frozen) {
    float a = atan2f(hx-rocket.x, hz-rocket.z)-rocket.a; a = remainderf(a, 6.2832f); float lim = 1.5f*dt; rocket.a += std::max(-lim, std::min(lim, a)); rocket.t += dt;
    rocket.x += sinf(rocket.a)*.058f*dt; rocket.z += cosf(rocket.a)*.058f*dt; rocket.y += (.012f-rocket.y)*dt*2; emit(rocket.x-sinf(rocket.a)*.006f, rocket.y, rocket.z-cosf(rocket.a)*.006f, 1, .004f, .004f, .005f, .5f, 0xffa050, .9f, 0);
    bool h = d2(rocket.x, rocket.z) < .0058f*.0058f; if (h || rocket.t > 6.5f) { if (h && grace <= 0 && !KILL) hit(rocket.x, .01f, rocket.z); else explode(rocket.x, rocket.y, rocket.z); rocket.on = false; rocket.next = rnd(8, 13); }
  }
  // whirlwind: wanders about, bends the path of balls, dangerous only to a player over the open area
  if (twister.on && !frozen) {
    twister.t += dt; twister.a += sinf(twister.t*.7f)*.9f*dt; twister.x += sinf(twister.a)*.013f*dt; twister.z += cosf(twister.a)*.013f*dt; if (twister.x < .425f || twister.x > .575f) { twister.x = std::max(.425f, std::min(.575f, twister.x)); twister.a = -twister.a; } if (twister.z < .425f || twister.z > .575f) { twister.z = std::max(.425f, std::min(.575f, twister.z)); twister.a = 3.14159f-twister.a; }
    for (int i = 0; i < NBALL; i++) { Ball& b = BALLS[i]; float x = b.wx-twister.x, z = b.wz-twister.z, q = x*x+z*z; if (q < .026f*.026f) { float g = 2.6f*dt*(1-sqrtf(q)/.026f), c = cosf(g), n = sinf(g), vx = b.vx; b.vx = vx*c-b.vz*n; b.vz = vx*n+b.vz*c; } }
    if (DRAWING && d2(twister.x, twister.z) < .0065f*.0065f) hit(hx, .01f, hz);
  }
  // boss: circles over the field and throws rings of orbs until enough of the field is filled
  if (boss.on) {
    float hp = 1-(PERCENT+boss.hurt)/BOSS_HP;
    if (boss.dying > 0) { boss.dying -= dt; if (rand() % 100 < dt*900) emit(boss.x+rnd(-.015f, .015f), .035f+rnd(-.01f, .012f), boss.z+rnd(-.015f, .015f), 14, .05f, .05f, .006f, .6f, 0xff70ff, 2.5f, .03f); if (boss.dying <= 0) { boss.on = false; explode(boss.x, .03f, boss.z); confetti(boss.x, .035f, boss.z, 200); SCORE += 3000; toast(L"הבוס הובס! +3000", L"Boss defeated! +3000", 0xff90ff); } }
    else if (hp <= 0) { boss.dying = 1.6f; orbs.clear(); }
    else if (!frozen) {
      boss.t += dt; boss.x = .5f+.045f*sinf(boss.t*.31f); boss.z = .5f+.045f*sinf(boss.t*.47f+1);
      if ((boss.next -= dt) <= 0) { boss.next = 3.6f+hp*2.2f; int n = hp < .5f ? 10 : 7; float a0 = rnd(0, 6.28f); for (int i = 0; i < n; i++) { float a = a0+i*6.2832f/n; orbs.push_back({boss.x+sinf(a)*.012f, boss.z+cosf(a)*.012f, sinf(a)*.034f, cosf(a)*.034f}); } sound(0x13, boss.x, .02f, boss.z, .7f); emit(boss.x, .014f, boss.z, 24, .05f, .02f, .006f, .5f, 0xff50d0, 2, 0); }
    }
  }
  if (!frozen) for (size_t i = 0; i < orbs.size();) { Orb& o = orbs[i]; o.x += o.vx*dt; o.z += o.vz*dt; bool gone = fabsf(o.x-.5f) > .112f || fabsf(o.z-.5f) > .112f; if (!gone && d2(o.x, o.z) < .0045f*.0045f && grace <= 0 && !KILL) { hit(hx, .01f, hz); gone = true; } if (gone) { orbs[i] = orbs.back(); orbs.pop_back(); } else i++; }
  if (!pick.type) { pick.next -= dt; if (pick.next <= 0) { static const int bag[] = {1, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4, 5, 5, 6, 6, 6, 7, 8, 8}; pick.type = bag[rand() % 19]; pick.x = cell(rnd(6, 57)); pick.z = cell(rnd(6, 57)); pick.t = 14; } return; }
  pick.t -= dt; if (pick.t <= 0) { pick.type = 0; pick.next = rnd(12, 20); return; }
  if (d2(pick.x, pick.z) > .0088f*.0088f) return;
  sound(9, pick.x, .01f, pick.z, 1);
  if (pick.type == 1) { shieldT = 10; toast(L"מגן ל-10 שניות!", L"Shield for 10 seconds!", 0x60c0ff); }
  else if (pick.type == 2) { freezeT = 7; toast(L"האויבים קפאו!", L"Enemies frozen!", 0xa0f0ff); }
  else if (pick.type == 4) { turboT = 8; toast(L"טורבו!", L"Turbo!", 0xffe040); }
  else if (pick.type == 5) { TIMELEFT += 20 << 10; toast(L"עוד 20 שניות!", L"20 more seconds!", 0x70ff90); }
  else if (pick.type == 6) { doubleT = 15; toast(L"ניקוד כפול!", L"Double points!", 0xffc040); }
  else if (pick.type == 7) { LIVES++; toast(L"חיים נוספים!", L"Extra life!", 0xff6080); }
  else if (pick.type == 8) { freezeT = std::max(freezeT, 4.f); if (partyT <= 0) party(); }
  else {
    boss.hurt += boss.on ? 12 : 0; if (patrols.size()) { Patrol& q = patrols.back(); explode(q.x, .016f, q.z); patrols.pop_back(); alarm = std::max(0.f, alarm-1); }
    if (NMINE > 1) { Mine& q = MINES[NMINE-1]; explode(q.x, .01f, q.z); NMINE--; } else if (NBALL > nHunter+nGhost+1) { Ball& q = BALLS[NBALL-1]; explode(q.wx, .006f, q.wz); NBALL--; }
    SCORE += 500; toast(L"בום! אויב אחד פחות", L"Boom! One enemy less", 0xffb040);
  }
  confetti(pick.x, .014f, pick.z, 26); pick.type = 0; pick.next = rnd(10, 18);
}
static void __cdecl hBalls(int dt) { live = true; update(std::min(dt, 100)*.001f); if (freezeT <= 0) ((F1)0x414760)(dt); }
static void __cdecl hMines(int dt) { if (freezeT <= 0) ((F1)0x414fa0)(dt); }

// ---------------------------------------------------------------- drawing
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
    if (p.anim == 1) l = place(0, .9f, 0, 0, t*26, 0, 1); else if (p.anim == 4) l = place(0, 0, 0, 0, sinf(t*4)*.25f, 0, 1); else if (p.anim == 5) l = place(0, 0, 0, 0, t*2.2f, 0, 1); else if (p.anim == 8) l = place(0, 0, 1.24f, 0, 0, t*31, 1); else if (p.anim == 9) l = place(0, .02f, -.82f, 0, sinf(t*9)*.42f, 0, 1);
    else if (p.anim >= 6) { l = place(0, .34f, -.05f, 0, 0, .25f+sinf(t*8)*.5f, 1); if (p.anim == 7) for (int i = 0; i < 4; i++) l.m[i*3] = -l.m[i*3]; }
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
  if (drone.on) { M34 w = place(drone.x, .036f+.02f*camW+sinf(t*2.4f)*.0015f, drone.z, .15f, atan2f(drone.vx, drone.vz), 0, .0075f); R_DrawOwn(M.drone, w, tint, 0); R_DrawOwn(M.droneRotor, w, W1, 0); }
  if (bomb.on) {
    float k = bomb.t/1.15f; static const float red[3] = {1, .18f, .1f}; R_DrawOwn(M.bomb, place(bomb.x, .034f-.023f*k*k, bomb.z, k*2, 0, k*3, .0042f), W1, 0);
    R_DrawOwn(M.ring, place(bomb.x, .0086f, bomb.z, 0, 0, 0, .0125f*(1.15f-.15f*k)), red, .9f); R_DrawOwn(M.ring, place(bomb.x, .0086f, bomb.z, 0, 0, 0, .0125f*(1-k)+.001f), red, .9f);
  }
  if (pick.type && (pick.t > 3 || ((int)(pick.t*8) & 1))) {
    float y = .0155f+sinf(t*3)*.0012f; const int mesh[] = {0, M.shield, M.freeze, M.bomb, M.turbo, M.clock, M.star, M.life, M.gift}; R_DrawOwn(mesh[pick.type], place(pick.x, y, pick.z, .5f, 3.1416f+sinf(t*1.6f)*.7f, 0, .006f), W1, 0); R_DrawOwn(M.ring, place(pick.x, y, pick.z, sinf(t*2)*.5f, t, cosf(t*2)*.5f, .0066f), W1, 0);
  }
  if (rocket.next > 0 || rocket.on) { float x = cell(-2.5f), z = cell(66); R_DrawOwn(M.turret, place(x, .0095f, z, 0, atan2f(HERO[0]-x, HERO[2]-z), 0, .0066f), tint, 0); }
  if (rocket.on) R_DrawOwn(M.rocket, mulM(place(0, 0, 0, 0, 0, t*5, 1), place(rocket.x, rocket.y, rocket.z, 0, rocket.a, 0, .0058f)), tint, 0);
  if (twister.on) { float g = .0105f*(1+.05f*sinf(t*5)); R_DrawOwn(M.tornado, place(twister.x, .003f, twister.z, sinf(t*2)*.1f, -t*7, cosf(t*1.7f)*.1f, g), tint, 0); static float n = 0; if ((n += 1) > 2) { n = 0; emit(twister.x, .003f, twister.z, 1, .03f, .03f, .003f, .7f, 0xc0e8ff, .5f, 0); } }
  if (boss.on) {
    float a = atan2f(HERO[0]-boss.x, HERO[2]-boss.z), y = .034f+.026f*camW+sinf(t*1.8f)*.0022f, sc = .0135f, c[3] = {1, 1, 1}; if (boss.dying > 0) { sc *= .55f+.28f*boss.dying; y += sinf(t*60)*.001f; c[1] = c[2] = .5f+.5f*sinf(t*40); } const float* bt = freezeT > 0 ? ICE : c; M34 w = place(boss.x, y, boss.z, .12f, a, sinf(t*1.3f)*.06f, sc); R_DrawOwn(M.boss, w, bt, 0);
    for (int i = 0; i < 8; i++) R_DrawOwn(M.tentacle, mulM(place(0, 0, 0, 0, i*.7854f+.39f, sinf(t*2.6f+i*1.3f)*.2f, 1), w), bt, 0);
  }
  for (auto& o : orbs) R_DrawOwn(M.orb, place(o.x, .011f+sinf(t*9+o.x*300)*.0006f, o.z, 0, 0, 0, .0026f), W1, .4f);
  if (partyT > 0) {      // a party monster on every side of the field
    for (int i = 0; i < 4; i++) {
      float x = i == 0 ? cell(-7) : i == 1 ? cell(70) : cell(i == 2 ? 14.f : 49.f), z = i < 2 ? cell(34) : cell(71), bt = t*11.8f, y = .012f+fabsf(sinf(bt*.5f))*.003f; M34 w = place(x, y, z, 0, 3.1416f+sinf(bt*.25f)*.7f, sinf(bt*.5f)*.14f, .0125f); R_DrawOwn(M.dancer, w, W1, 0);
      for (int s : {-1, 1}) { M34 l = place(.36f, .42f, 0, sinf(bt*.5f+s)*.8f, 0, .3f+sinf(bt*.5f+(s > 0 ? 0 : 1.6f))*.7f, 1); if (s < 0) for (int k = 0; k < 4; k++) l.m[k*3] = -l.m[k*3]; R_DrawOwn(M.dancerArm, mulM(l, w), W1, 0); }
    }
    if (rand() % 3 == 0) confetti(rnd(.4f, .6f), .045f, rnd(.4f, .6f), 2);
  }
  if (shieldT > 0 && !(g_set.view == 3 && camW > .8f) && (shieldT > 2 || ((int)(shieldT*8) & 1))) for (int i = 0; i < 3; i++) R_DrawOwn(M.ring, place(HERO[0], HERO[1]+.003f, HERO[2], t*2+i*1.05f, t*1.3f+i*2.1f, i*1.05f, .0088f), W1, 0);
}
void G_DrawPlayer(float x, float y, float z, float angle, float amp) {
  float t = R_Time(), dt = std::max(.001f, std::min(.1f, t-lastT)), vx = (x-lastX)/dt, vz = (z-lastZ)/dt; lastX = x; lastZ = z; lastT = t;
  float v = sqrtf(vx*vx+vz*vz), k = 1-expf(-dt*11);
  if (v > .004f && v < 2) { float a = atan2f(vx, vz)-yaw; a = remainderf(a, 6.2832f); yaw += a*k; bank += (std::max(-.5f, std::min(.5f, -a*.7f))-bank)*k; tilt += (.22f-tilt)*k; } else { tilt -= tilt*k; bank -= bank*k; idle += dt; }
  if (v > .004f) idle = 0; else if (idle > 1.5f) { float a = (g_set.view && R_inLevel ? camYaw : 3.1416f)-yaw; a = remainderf(a, 6.2832f); yaw += a*(1-expf(-dt*4)); }     // at rest, turn to the player
  if (partyT > 0) { yaw += dt*7; bank = sinf(t*5.9f)*.3f; }
  R_focus[0] = x; R_focus[1] = y; R_focus[2] = z; bool hide = R_inLevel && g_set.view == 3 && camW > .8f;
  if (R_inLevel && live && v > .004f && (smokeT += dt) > .022f) { smokeT = 0; emit(x-sinf(yaw)*.005f, y+.0055f, z-cosf(yaw)*.005f, turboT > 0 ? 3 : 1, .005f, .004f, turboT > 0 ? .0065f : .0042f, .55f, turboT > 0 ? 0xffb020 : kTrail[g_set.hero], DRAWING ? 1.5f : .8f, 0); }
  if (hide) {} else if (g_set.hero) drawHero(g_set.hero, x, y+.0066f+sinf(t*3.1f)*.0004f, z, .0056f, t);
  else {     // the original five-part ship
    auto f = (void(__cdecl*)(uint32_t*, float, float, float))0x40bea0; float c = cosf(angle)*amp, s = sinf(angle)*amp, yy = y+.006f; uint32_t* foot = G(uint32_t*, 0x5aef6c);
    f(G(uint32_t*, 0x57de38), x, y, z); f(G(uint32_t*, 0x57eef0), x, y, z); f(foot, x+c, yy, z+s); f(foot, x-s, yy, z+c); f(foot, x-c, yy, z-s); f(foot, x+s, yy, z-c);
  }
  if (R_inLevel && (camW > 0 || g_set.dual)) R_Walls(MAPC);
  if (R_inLevel && live && g_set.extras) drawWorld();
  if (R_inLevel && live && g_set.heist) drawHeist(t, freezeT > 0 ? ICE : W1);
  if (R_inLevel) {
    float p[3] = {x, y+.012f, z}; if (partyT > 0) R_Lamp(0, p, .09f, 1.2f+sinf(t*7), 1.2f+sinf(t*7+2.1f), 1.2f+sinf(t*7+4.2f)); else if (g_set.heist && patrols.size()) { float r = sinf(t*11); const Patrol* q = &patrols[0]; for (auto& o : patrols) if (d2(o.x, o.z) < d2(q->x, q->z)) q = &o; float l[3] = {q->x, .026f, q->z}; R_Lamp(0, l, .04f, r > 0 ? 2.4f*r : 0, .1f, r < 0 ? -3*r : 0); } else R_Lamp(0, p, .035f, .55f, .5f, .4f);
    float k2 = flashT/.45f; R_Lamp(1, flash, .07f, 7*k2, 3.6f*k2, 1.4f*k2); drawDots(dt);
  }
}
static void __cdecl hPlayer(float x, float y, float z, float a, float m) { G_DrawPlayer(x, y, z, a, m); }
int G_MeshMaterial(MeshHdr* h, float* mat, float*) { mat[0] = h->n <= 48 ? .8f : .22f; return 0; }     // flat menu plates stay matt, or the sun washes out their text

// ---------------------------------------------------------------- on-screen display
static std::wstring num(int v) { return std::to_wstring(v); }
static void minimap(bool, float u, float x, float bottom) {       // plan of the field for the low cameras; away is up
  const int N = 204; static uint32_t px[N*N]; const uint32_t sea = 0xd0402818, land = 0xe8c89868, tr = 0xff40e0ff;
  for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { int cx = i/3-2, cz = 65-j/3; uint32_t c = land; if (cx >= 0 && cx < 64 && cz >= 0 && cz < 64) { unsigned char v = MAPC[cz*64+cx]; c = v == 0x40 ? tr : v & 0x20 ? land : v ? 0xe8a07848 : sea; } px[j*N+i] = c; }
  auto dot = [&](float wx, float wz, int r, uint32_t c) { int a = (int)(((wx-.4f)/.2f*64+2)*3), b = N-1-(int)(((wz-.4f)/.2f*64+2)*3); for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) if (i*i+j*j <= r*r+1 && a+i >= 0 && a+i < N && b+j >= 0 && b+j < N) px[(b+j)*N+a+i] = c; };
  for (int i = 0; i < NBALL; i++) dot(BALLS[i].wx, BALLS[i].wz, 4, i < nHunter ? 0xff3030ff : 0xffffffff); for (int i = 0; i < NMINE; i++) dot(MINES[i].x, MINES[i].z, 4, 0xff2020d0);
  if (g_set.extras) { for (Saw& s : saws) if (s.on) { float a, b, d; perimeter(s.s, a, b, d); dot(a, b, 4, 0xffe0e0e0); } if (pick.type) dot(pick.x, pick.z, 5, 0xff40ff60); if (twister.on) dot(twister.x, twister.z, 5, 0xffffd0a0); if (rocket.on) dot(rocket.x, rocket.z, 4, 0xff20a0ff); if (boss.on) dot(boss.x, boss.z, 8, 0xffff40c0); for (auto& o : orbs) dot(o.x, o.z, 2, 0xffd060ff); }
  if (g_set.heist) { for (Sack& k : sacks) if (k.on) dot(k.x, k.z, 5, 0xffb0e830); dot(depotX, depotZ, haul && ((int)(R_Time()*4) & 1) ? 9 : 6, 0xffb0e830); for (size_t i = 0; i < patrols.size(); i++) dot(patrols[i].x, patrols[i].z, 5, ((int)(R_Time()*7)+i) & 1 ? 0xffff6020 : 0xff3020ff); }
  float s = sinf(camYaw), q = cosf(camYaw); for (int i = 0; i < 12; i++) dot(HERO[0]+s*i*.0014f, HERO[2]+q*i*.0014f, i < 7 ? 2 : 1, 0xff20ffff); dot(HERO[0], HERO[2], 5, 0xff20ffff);
  float z = 270*u; R_Panel(x, bottom-z-16*u, z+16*u, z+16*u, 22*u, 0x1c2c50, .75f); R_Map(px, N, x+8*u, bottom-z-8*u, z, .95f);
}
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
  auto bar = [&](float tm, float full, uint32_t c, const wchar_t* t) { if (tm <= 0) return; R_Panel(W/2-230*u, y, 460*u, 40*u, 20*u, P, .6f); R_Panel(W/2-224*u, y+6*u, std::max(28*u, 448*u*std::min(1.f, tm/full)), 28*u, 14*u, c, .75f); R_TextAt(t, W/2, y+1*u, (int)(30*u), 0xffffff, 1, 1); y += 48*u; };
  bar(shieldT, 10, 0x3080ff, he ? L"מגן" : L"Shield"); bar(freezeT, 7, 0x60d8ff, he ? L"הקפאה" : L"Freeze"); bar(turboT, 8, 0xffb020, he ? L"טורבו" : L"Turbo"); bar(doubleT, 15, 0xffd040, he ? L"ניקוד כפול" : L"Double points");
  if (boss.on && boss.dying <= 0) bar(std::max(.02f, 1-(PERCENT+boss.hurt)/BOSS_HP), 1, 0xe030c0, he ? L"בוס: מלאו שטח כדי להביס אותו" : L"Boss: fill the field to beat it");
  if (g_set.heist) {      // loot carried and the alarm lamps, under the lives
    float w = 300*u, y0 = m+h+14*u; R_Panel(m, y0, w, 104*u, 26*u, P, .62f); R_TextAt((he ? L"שלל " : L"Loot ")+num(haul), m+w/2, y0+2*u, (int)(38*u), haul ? 0x60ffd0 : 0xffffff, 1, 1); int full = (int)ceilf(alarm-.01f), tick = (int)(R_Time()*6);
    for (int i = 0; i < 5; i++) { int k = he ? 4-i : i; bool on = k < full; R_Panel(m+28*u+i*50*u, y0+58*u, 44*u, 28*u, 14*u, on ? ((tick+k) & 1 ? 0xff2838 : 0x3070ff) : 0x46506c, on ? 1 : .6f); }
  }
  if (g_set.view && camW > .3f) minimap(he, u, m, H-m-h-14*u);
  if (toastT > 0) R_TextAt(toastS, W/2, H*.27f-(2.2f-toastT)*18*u, (int)(76*u), toastC, 1, std::min(1.f, toastT*1.5f));
  if (laser.on && laser.t > 0 && laser.t < 1.7f && ((int)(laser.t*6) & 1)) R_TextAt(he ? L"זהירות, לייזר!" : L"Laser warning!", W/2, H*.82f, (int)(52*u), 0xff5040, 1, 1);
}
void G_FrameEnd() {
  if (R_hudSeen && R_inLevel) hud(); R_hudSeen = 0;
  if (R_levelMsg > .02f) R_TextAt((g_set.hebrew ? L"שלב " : L"Level ")+num(std::max(1, LEVELNO)), R_W()/2.f, R_H()*.36f, R_H()/6, 0xffd850, 1, std::min(1.f, R_levelMsg*1.2f)); R_levelMsg = 0;
  static float lt = 0; float now = R_Time(), dt = std::min(.1f, now-lt); lt = now; camTick(dt);
  if (partyT > 0) { if (g_set.challenge != 2) partyT -= dt; G(float, 0x515a6c) = .04f; if (partyT <= 0) { partyT = 1; partyEnd(); } }
  if (!g_test && GetForegroundWindow() == G(HWND, gm::HWND_)) {
    static bool o5 = false, o6 = false, o7 = false; bool k5 = GetAsyncKeyState(VK_F5) & 0x8000, k6 = GetAsyncKeyState(VK_F6) & 0x8000, k7 = GetAsyncKeyState(VK_F7) & 0x8000; static bool o8 = false; bool k8 = GetAsyncKeyState(VK_F8) & 0x8000;
    if (k8 && !o8) { static const wchar_t *he[] = {L"מסך אחד", L"מסך שני: זווית נוספת", L"לוח אחד על שני המסכים"}, *en[] = {L"One screen", L"Second screen: another angle", L"One board over both screens"}; if (!R_SecondMonitor(0)) toast(L"לא נמצא מסך שני", L"No second screen found", 0xff9060); else { g_set.dual = (g_set.dual+1) % 3; SaveSettings(); toast(he[g_set.dual], en[g_set.dual], 0xffffff); } } o8 = k8;
    if (k5 && !o5 && R_inLevel) { static const wchar_t *he[] = {L"מבט קלאסי", L"תלת־ממד: מבט קרוב", L"תלת־ממד: מבט טייס", L"תלת־ממד: מתוך התא"}, *en[] = {L"Classic view", L"3D: close view", L"3D: chase view", L"3D: cockpit"}; g_set.view = (g_set.view+1) % 4; SaveSettings(); toast(he[g_set.view], en[g_set.view], 0xffffff); }
    if (k6 && !o6) { static const wchar_t *he[] = {L"בלי משקפיים", L"משקפי אדום־כחול", L"טלוויזיית 3D (זה לצד זה)"}, *en[] = {L"Glasses off", L"Red/cyan glasses", L"3D TV (side by side)"}; g_set.stereo = (g_set.stereo+1) % 3; SaveSettings(); toast(he[g_set.stereo], en[g_set.stereo], 0xffffff); }
    static bool o9 = false; bool k9 = GetAsyncKeyState(VK_F9) & 0x8000; if (k9 && !o9 && R_inLevel) { g_set.heist = !g_set.heist; heistReset(true); SaveSettings(); if (g_set.heist) toast(L"שוד בשמיים!", L"Sky heist!", 0x60ffd0); else toast(L"משחק רגיל", L"Normal game", 0xffffff); } o9 = k9;
    static bool o10 = false; bool k10 = GetAsyncKeyState(VK_F10) & 0x8000; if (k10 && !o10 && R_inLevel) { g_set.challenge = (g_set.challenge+1) % 3; SaveSettings(); static const wchar_t *che[] = {L"רמה רגילה", L"רמת מאסטר", L"אקסטרים אולטרה ריקרול!"}, *cen[] = {L"Standard mode", L"Master mode", L"Extreme Ultra Rickroll!"}; toast(che[g_set.challenge], cen[g_set.challenge], g_set.challenge == 2 ? 0xff50e0 : 0xffd040); if (g_set.challenge == 2 && partyT <= 0) party(); else if (g_set.challenge != 2 && partyT > 100) partyEnd(); } o10 = k10;
    if (k7 && !o7 && live) party(); o5 = k5; o6 = k6; o7 = k7;
  }
  static bool f2 = false; bool k = (GetAsyncKeyState(VK_F4) & 0x8000) && GetForegroundWindow() == G(HWND, gm::HWND_) && !g_test;
  if (k && !f2) { g_set.hero = (g_set.hero+1) % HEROES; SaveSettings(); toast(kHeroHe[g_set.hero], kHeroEn[g_set.hero], 0xffffff); }
  f2 = k; if (!built) { built = true; buildModels(); srand(GetTickCount()); std::wstring f = song(); Music_Preload(f, f == g_set.song ? g_set.songStart : 0); }
}
// Replaces the game's own "was the player hit?" test, so nothing can slip in between the shield and the check.
static int __cdecl hKilled() {
  if (shieldT > 0 && TIMELEFT > 0 && TRAILN < 480) { for (int i = 0; i < TRAILN; i++) TRAIL[i*4+3] = 0; G(int, 0x576f14) = 0; KILL = 0; }
  if (g_test && KILL) logf("player hit, trail %d time %d", TRAILN, TIMELEFT);
  return KILL;
}
int g_testLevel = 0;
static void __cdecl hLevel(char* p) { if (g_testLevel > 1) { p += (g_testLevel-1)*28; LEVELNO = g_testLevel-1; g_testLevel = 0; } ((void(__cdecl*)(char*))0x417150)(p); }
void G_Install() { if (g_test) patchCall(0x422859, (void*)hLevel); patchCall(0x417385, (void*)hSpawnBalls); patchCall(0x418500, (void*)hBalls); patchCall(0x418506, (void*)hMines); patchJmp(0x41eab0, (void*)hPlayer); patchCall(0x417b49, (void*)hKilled); patchCall(0x417d06, (void*)hKeys); patchCall(0x418d7e, (void*)hLevelDone); patchCall(0x418d8f, (void*)hGameDone); for (uint32_t a : {0x41551d, 0x418293, 0x4183a1}) patchCall(a, (void*)explode); }

// ---------------------------------------------------------------- settings
static std::wstring ini() { return g_dir + L"..\\AirXonixHD.ini"; }
static int gi(const wchar_t* k, int d) { return GetPrivateProfileIntW(L"hd", k, d, ini().c_str()); }
static void si(const wchar_t* k, int v) { WritePrivateProfileStringW(L"hd", k, std::to_wstring(v).c_str(), ini().c_str()); }
void LoadSettings() {
  Settings& s = g_set; s.w = gi(L"width", 0); s.h = gi(L"height", 0);
  if (s.w < 640 || s.h < 480) { DEVMODEW d = {}; d.dmSize = sizeof d; EnumDisplaySettingsW(0, ENUM_CURRENT_SETTINGS, &d); s.w = d.dmPelsWidth; s.h = d.dmPelsHeight; }
  s.fullscreen = gi(L"fullscreen", 1); s.vsync = gi(L"vsync", 1); s.quality = gi(L"quality", 2); s.hebrew = gi(L"hebrew", 1); s.hero = std::max(0, std::min(HEROES-1, gi(L"hero", 1))); s.extras = gi(L"extras", 1); s.msaa = gi(L"msaa", 4); s.view = std::max(0, std::min(3, gi(L"view", 0))); s.stereo = std::max(0, std::min(2, gi(L"stereo", 0))); s.depth = std::max(10, std::min(300, gi(L"depth", 100))); s.mood = gi(L"mood", 1); s.dual = std::max(0, std::min(2, gi(L"dual", 0))); s.heist = gi(L"heist", 0) != 0; s.lite = gi(L"lite", 0); s.challenge = std::max(0, std::min(2, gi(L"challenge", 0)));
  wchar_t b[MAX_PATH] = L""; GetPrivateProfileStringW(L"hd", L"song", L"", b, MAX_PATH, ini().c_str()); s.song = b; s.songStart = std::max(0, gi(L"songstart", 0));
}
static std::mutex saveMtx;
void SaveSettings() {
  Settings s = g_set; std::wstring path = ini();
  std::thread([s, path]() {
    std::lock_guard<std::mutex> lk(saveMtx);
    auto wr = [&](const wchar_t* k, int v) { WritePrivateProfileStringW(L"hd", k, std::to_wstring(v).c_str(), path.c_str()); };
    wr(L"width", s.w); wr(L"height", s.h); wr(L"fullscreen", s.fullscreen); wr(L"vsync", s.vsync); wr(L"quality", s.quality); wr(L"hebrew", s.hebrew); wr(L"hero", s.hero); wr(L"extras", s.extras); wr(L"msaa", s.msaa); wr(L"view", s.view); wr(L"stereo", s.stereo); wr(L"depth", s.depth); wr(L"mood", s.mood); wr(L"dual", s.dual); wr(L"heist", s.heist); wr(L"lite", s.lite); wr(L"challenge", s.challenge); wr(L"songstart", s.songStart);
    WritePrivateProfileStringW(L"hd", L"song", s.song.empty() ? 0 : s.song.c_str(), path.c_str());
  }).detach();
}
