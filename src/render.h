#pragma once
#include "game.h"
#include <string>
#include <vector>
struct ID3D11ShaderResourceView;

void logf(const char* f, ...);
extern bool g_test;                    // scripted test run (hd_test.txt present)
extern std::wstring g_dir;             // "...\hd\" folder next to the game
struct Settings { int w = 0, h = 0, fullscreen = 1, vsync = 1, quality = 2, hebrew = 1, hero = 0, extras = 1, msaa = 4, view = 0, stereo = 0, depth = 100, mood = 1, dual = 0, heist = 0, lite = 0, challenge = 0; int songStart = 0; std::wstring song; };
enum { HEROES = 20 };
extern const wchar_t* const kHeroHe[HEROES]; extern const wchar_t* const kHeroEn[HEROES];
extern Settings g_set; extern volatile DWORD g_lastFrame;
void LoadSettings();
void SaveSettings();
bool Launcher(HINSTANCE);
void Music_Preload(const std::wstring& file, int startSecond = 0);
bool Music_Play(const std::wstring& file, int startSecond = 0);   // music.cpp
void Music_Stop();
void hEnumRefresh();                   // tells the game about a changed resolution

struct Vtx { float p[3], n[3], uv[2], c[4]; };
struct M34 { float m[12]; static M34 id(); };      // row vectors: v' = v*M + t
struct Img { int w = 0, h = 0; std::vector<uint32_t> p; };
struct Tex { ID3D11ShaderResourceView* s = 0; int w = 0, h = 0; };
bool loadImg(const std::wstring& f, Img& o);
Tex mkTex(const Img& i, int mips);

bool R_Init(HWND, int w, int h);
void R_Begin();
void R_End();
void R_ClearZ();
int R_W();
int R_H();
float R_Time();
extern float R_PlaneY;                 // height of the reflecting floor
void R_Bind(int);
void R_ZFunc(int);
void R_Blend(int);
void R_LoadAtlas(const uint32_t* list);
const char* R_AtlasName(int);
void R_DrawMesh(MeshHdr*, const M34& world, uint32_t* block, float x, float y, float z);
void R_DrawBlock(uint32_t* block, float x, float y, float z);
void R_DrawQuads(const OutVert* v, float x, float y, float z, int n);
void R_DrawSprites(const float* pos, int n);
void R_FullQuad(float u, float v, float du, float dv, uint32_t col);
void R_TLQuads(const TLVert* v, int nverts);
void R_Text(const uint32_t* grid, const uint32_t* table);
void R_Away(); bool R_Soft();      // true: no graphics card
void R_TextAt(const std::wstring& s, float x, float y, int h, uint32_t col, int align, float alpha);
void R_Screenshot(const wchar_t* path);
void R_DumpFrame();
int R_CreateMesh(const std::vector<Vtx>& v);
void R_DrawOwn(int id, const M34& w, const float* tint, float emis);   // own models carry colour and material per vertex
void R_Icon(const wchar_t* name, float x, float y, float size, float alpha);
void R_Panel(float x, float y, float w, float h, float radius, uint32_t col, float alpha);
struct Spark { float p[3], size, c[3]; };
void R_Sparks(const Spark* s, int n);  // soft additive dots
void R_Walls(const unsigned char* map);  // block sides the classic camera never sees
void R_Mood(int m);                    // sky and light of the level
void R_Lamp(int i, const float* pos, float radius, float r, float g, float b);
void R_Map(const uint32_t* px, int n, float x, float y, float size, float alpha);   // n x n picture, replaced every frame
bool G_Camera(float* cam, float* m, float* f, bool second = false);   // 3D views: replaces the game's camera; false = keep it
float G_CamWeight();                   // 0 the classic camera, 1 one of the 3D views
bool R_SecondMonitor(RECT* r);           // the screen next to the one the game is on
void R_Pump();                         // messages of the second window
extern float R_focus[3];               // the point that stereo glasses show at screen depth
extern bool R_inLevel;                 // a level is on screen: draw the endless sea
extern float R_levelMsg;               // brightness of the "Level n" announcement this frame
extern int R_hudSeen;                  // the game asked for its corner read-outs this frame

// content.cpp
int G_MeshMaterial(MeshHdr*, float* mat, float* tint);   // returns 1 to suppress the original mesh
void G_DrawPlayer(float x, float y, float z, float angle, float amp);
bool G_DrawBall(uint32_t* block, float x, float y, float z);   // true when the mod drew its own enemy instead
extern int g_testLevel;
void G_Test(int what);                  // scripted tests: show one addition at once
void G_AtlasLoaded(const uint32_t* list);
bool T_Row(const std::string& line, std::wstring& out, int& align);
void T_Begin(const uint32_t* grid);
std::wstring T_Translate(const std::string&, int row, int& c0, int& c1, int& align);
void patchBytes(uint32_t a, const void* p, int n);
void patchJmp(uint32_t a, const void* f);
void patchCall(uint32_t a, const void* f);
void G_Install();
void G_FrameEnd();
