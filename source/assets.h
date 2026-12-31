#pragma once
#include <nds.h>
typedef struct{s16 x,y,z,u,v;u16 c;}Vtx;
typedef struct{const Vtx*v;int n;int tex;}Mesh;
typedef struct{s16 x0,y0,z0,x1,y1,z1;u16 c;u8 type;}Box;
typedef struct{s16 x,y,z;}P3;
typedef struct{P3 p[4];u16 c;s16 cx,cz;}Quad;
extern const Mesh noob_legl;
extern const Mesh noob_legr;
extern const Mesh noob_torso;
extern const Mesh noob_arml;
extern const Mesh noob_armr;
extern const Mesh noob_head;
extern const Mesh noob_face;
extern const Mesh zombie_legl;
extern const Mesh zombie_legr;
extern const Mesh zombie_torso;
extern const Mesh zombie_arml;
extern const Mesh zombie_armr;
extern const Mesh zombie_head;
extern const Mesh zombie_face;
extern const Mesh acc_doge;
extern const Mesh acc_bird;
extern const Mesh acc_snow;
extern const Mesh acc_minion;
extern const Mesh gun_model;
extern const Box obby_boxes[];
extern const int obby_count;
#define OBBY_SX -37.78f
#define OBBY_SZ -63.94f
#define ZN 50
#define ZCELL 8
extern const u8 zmap[50][50];
extern const Quad zquads[];
extern const int zquad_count;
extern const s16 zspawn[6][2];
#define ZSTART_X -36.0f
#define ZSTART_Z 4.0f
#define CROSS_W 40
#define CROSS_H 39
#define NTEX 7
typedef struct{const void*data;int size;}Tex;
extern const Tex textures[NTEX];
