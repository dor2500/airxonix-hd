#pragma once
#include "render.h"
struct Part { int mesh, anim; };      // anim: 0 fixed, 1 rotor, 2 / 3 wings, 4 tail wag, 5 slow spin, 6 / 7 slow wings, 8 front propeller, 9 fish tail
struct Models {
  std::vector<std::vector<Part>> hero;
  int hunter, ghost, ghostEyes, saw, drone, droneRotor, bomb, pylon, beam, ring, shield, freeze, crystal, turbo, clock, star, life, gift, turret, rocket, tornado, boss, tentacle, orb, dancer, dancerArm, loot, patrol, siren[2], depot, column;
};
extern Models M;
void buildModels();
M34 place(float x, float y, float z, float rx, float ry, float rz, float scale);
M34 mulM(const M34& a, const M34& b);
