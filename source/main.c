#include <nds.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <filesystem.h>
#include "assets.h"
#include "world.h"
#include "bg_hub_bin.h"
#include "bg_load_bin.h"
#include "bg_pause_pizza_bin.h"
#include "bg_jobs_bin.h"
#include "bg_pizza_bin.h"
#include "bg_prison_bin.h"
#include "bg_pause_prison_bin.h"
#include "bg_team_bin.h"
#include "bg_logo_bin.h"
#include "bg_menu_bin.h"
#include "bg_avatar_bin.h"
#include "bg_gui_bin.h"
#include "bg_gui_gun_bin.h"
#include "bg_popup_bin.h"
#include "crosshair_bin.h"

#define U(a) ((a)/64.0f)          /* studs -> unidades 3D */
#define GRAV 0.0545f
#define JUMP 0.89f                /* ~7.2 studs, como Roblox */
#define SPEED 0.267f              /* 16 studs/s */
#define MAXZ 15
#define SPAWN_FRAMES (3*60)

enum { MENU, AVATAR, OBBY, ZOMBIE, HUB, LOADING, PIZZA, PRISON };
typedef struct { float x,y,z,vy,yaw,walk; int ground,hp,alive; } Actor;

static int scene, bgMain, bgSub, music=-1, paused, acc, frame;
static int texid[NTEX];
static Actor pl, zo[MAXZ];
static float camYaw, camPitch, ex, ey, ez;       /* cámara */
static float checkX, checkY, checkZ;
static int spawnTimer, shootCd, noise=-1, noiseT, shownHp, moving;

/* poses estilo Roblox antiguo (grados) */
typedef struct{float al,ar,ll,lr;}Pose;
static Pose pp;                                   /* pose actual del jugador */
typedef struct{float x,y,z,dx,dy,dz,dist;}Bullet;
#define MAXB 6
static Bullet bullets[MAXB];

static const Mesh *const heads[5]={&noob_head,&acc_doge,&acc_bird,&acc_minion,&acc_snow};

/* ---------- audio y fondos ---------- */
/* la musica se carga de la ROM (NitroFS) y se repite en bucle */
static void playTrack(const char *name,int vol){
    static const char *now; static u8 *buf;
    if(now && !strcmp(now,name)) return;
    now=name;
    if(music>=0){ soundKill(music); music=-1; swiWaitForVBlank(); }
    free(buf); buf=0;
    char path[40]; sprintf(path,"nitro:/%s.bin",name);
    FILE *f=fopen(path,"rb"); if(!f) return;
    fseek(f,0,SEEK_END); int size=ftell(f); fseek(f,0,SEEK_SET);
    buf=malloc(size);
    if(buf && fread(buf,1,size,f)==(size_t)size){
        DC_FlushRange(buf,size);
        music=soundPlaySample(buf,SoundFormat_ADPCM,size,9600,vol,64,true,1);
    }
    fclose(f);
}
static void showBg(int bg,const u8 *src){
    decompress(src,bgGetGfxPtr(bg),LZ77Vram);   /* fondo comprimido, se ve igual */
}
static void fillRect(u16 *g,int x,int y,int w,int h,u16 c){
    for(int j=y;j<y+h;j++) for(int i=x;i<x+w;i++) g[j*256+i]=c;
}
static void worldHud(void);
static void worldStart(void);
static void drawHud(void){
    showBg(bgSub, paused?bg_popup_bin: scene==ZOMBIE?bg_gui_gun_bin:bg_gui_bin);
    shownHp=-1;
}

/* ---------- cambio de escena ---------- */
static void respawn(void){
    pl.vy=0; pl.ground=0; pl.hp=100;
    if(scene==OBBY){ pl.x=checkX; pl.y=checkY+0.5f; pl.z=checkZ; }
    else { pl.x=ZSTART_X; pl.z=ZSTART_Z; pl.y=8; memset(zo,0,sizeof(zo)); spawnTimer=SPAWN_FRAMES; }
    camPitch=0.3f;
}
static int loadT;
static void setScene(int s){
    scene=s; paused=0; shownHp=-1;
    memset(bullets,0,sizeof(bullets)); memset(&pp,0,sizeof(pp));
    int game = (s==OBBY||s==ZOMBIE||s==PIZZA||s==PRISON);
    if(game) lcdMainOnTop(); else lcdMainOnBottom();
    u16 *g=bgGetGfxPtr(bgMain);
    dmaFillHalfWords(0,g,256*256*2);
    bgSetPriority(bgMain, game?0:3);                 /* en juego: mira encima del 3D */
    REG_BG0CNT=(REG_BG0CNT&~3)|(game?1:0);
    if(!game){
        showBg(bgMain, s==MENU?bg_menu_bin: s==AVATAR?bg_avatar_bin: s==HUB?bg_hub_bin:bg_load_bin);
        showBg(bgSub, bg_logo_bin);
        glClearColor(0,0,0,0);                        /* se ve el fondo 2D */
        if(s!=LOADING) playTrack("music_menu",127);
        else loadT=0;
    } else {
        if(s==ZOMBIE) glClearColor(1,2,7,31);         /* noche */
        else glClearColor(15,22,31,31);               /* cielo */
        if(s==PIZZA||s==PRISON){
            playTrack(s==PIZZA?"music_pizza":"music_police",127);
            worldStart(); return;
        }
        if(s==ZOMBIE){
            const u16 *c=(const u16*)crosshair_bin;
            for(int y=0;y<CROSS_H;y++) for(int x=0;x<CROSS_W;x++)
                if(c[y*CROSS_W+x]&0x8000) g[(96-CROSS_H/2+y)*256+128-CROSS_W/2+x]=c[y*CROSS_W+x];
            playTrack("music_zombie",110);
        } else playTrack("music_obby",127);
        checkX=OBBY_SX; checkY=1.5f; checkZ=OBBY_SZ;
        camYaw=0; pl.yaw=0;
        respawn(); drawHud();
    }
}

/* ---------- colisiones ---------- */
static float mapH(float x,float z){
    int i=(int)floorf((x+ZN*ZCELL/2)/ZCELL), j=(int)floorf((z+ZN*ZCELL/2)/ZCELL);
    if(i<0||j<0||i>=ZN||j>=ZN) return 100;
    return zmap[j][i];
}
static float mapArea(float x,float z){
    float h=mapH(x-1,z-1),a=mapH(x+1,z-1),b=mapH(x-1,z+1),c=mapH(x+1,z+1);
    if(a>h) h=a;
    if(b>h) h=b;
    if(c>h) h=c;
    return h;
}
static int overlap(const Box *b,float x,float y,float z,float r){
    return x+r>b->x0/64.0f && x-r<b->x1/64.0f && z+r>b->z0/64.0f && z-r<b->z1/64.0f
        && y+5>b->y0/64.0f && y<b->y1/64.0f;
}
static const Box *solidAt(float x,float y,float z){
    for(int i=0;i<obby_count;i++)
        if(obby_boxes[i].type!=2 && overlap(&obby_boxes[i],x,y,z,1.0f)) return &obby_boxes[i];
    return 0;
}
static void moveAxis(Actor *a,float dx,float dz,float step){
    float nx=a->x+dx, nz=a->z+dz;
    if(scene==ZOMBIE){
        if(mapArea(nx,nz)<=a->y+step){ a->x=nx; a->z=nz; }
        return;
    }
    const Box *b=solidAt(nx,a->y+0.01f,nz);
    if(!b){ a->x=nx; a->z=nz; }
    else {
        float top=b->y1/64.0f;
        if(a->ground && top-a->y<=1.1f && !solidAt(nx,top+0.01f,nz)){ a->x=nx; a->y=top; a->z=nz; }
    }
}
static void gravity(Actor *a){
    a->vy-=GRAV; if(a->vy<-1.5f) a->vy=-1.5f;
    float ny=a->y+a->vy; a->ground=0;
    if(scene==ZOMBIE){
        float h=mapArea(a->x,a->z);
        if(ny<=h){ ny=h; a->vy=0; a->ground=1; }
    } else {
        const Box *b=solidAt(a->x,ny,a->z);
        if(b){
            if(a->vy<=0){
                ny=b->y1/64.0f; a->vy=0; a->ground=1;
                if(b->type==3){ a->vy=1.3f; a->ground=0; }      /* trampolín */
            } else { ny=b->y0/64.0f-5.0f; a->vy=0; }
        }
    }
    a->y=ny;
}
static void obbyTriggers(void){
    for(int i=0;i<obby_count;i++){
        const Box *b=&obby_boxes[i];
        if(b->type==1 && overlap(b,pl.x,pl.y-0.1f,pl.z,0.6f)){ respawn(); return; }
        if(b->type==2 && overlap(b,pl.x,pl.y-0.1f,pl.z,0.6f)){
            checkX=(b->x0+b->x1)/128.0f; checkZ=(b->z0+b->z1)/128.0f; checkY=b->y1/64.0f;
        }
    }
    if(pl.y<-25) respawn();
}

/* ---------- zombies y disparo ---------- */
static void spawnZombie(void){
    for(int i=0;i<MAXZ;i++) if(!zo[i].alive){
        int s=rand()%6;
        for(int k=0;k<6;k++){
            float dx=zspawn[s][0]-pl.x, dz=zspawn[s][1]-pl.z;
            if(dx*dx+dz*dz>40*40) break;
            s=(s+1)%6;
        }
        memset(&zo[i],0,sizeof(Actor));
        zo[i].x=zspawn[s][0]; zo[i].z=zspawn[s][1];
        zo[i].y=mapArea(zo[i].x,zo[i].z); zo[i].hp=3; zo[i].alive=1;
        return;
    }
}
static u16 flow[ZN*ZN];          /* distancia (en celdas) hasta el jugador */
static int cellOf(float v){ int c=(int)floorf((v+ZN*ZCELL/2)/ZCELL); return c<0?0:c>=ZN?ZN-1:c; }
static void buildFlow(void){
    static u16 q[ZN*ZN]; int head=0,tail=0;
    static const int di[4]={1,-1,0,0}, dj[4]={0,0,1,-1};
    memset(flow,0xFF,sizeof(flow));
    q[tail]=cellOf(pl.z)*ZN+cellOf(pl.x); flow[q[tail++]]=0;
    while(head<tail){
        int c=q[head++], i=c%ZN, j=c/ZN;
        for(int k=0;k<4;k++){
            int a=i+di[k], b=j+dj[k];
            if(a<0||b<0||a>=ZN||b>=ZN||flow[b*ZN+a]!=0xFFFF||zmap[j][i]-zmap[b][a]>2) continue;
            flow[b*ZN+a]=flow[c]+1; q[tail++]=b*ZN+a;
        }
    }
}
static void updateZombies(void){
    if(frame%30==0) buildFlow();
    if(--spawnTimer<=0){ spawnZombie(); spawnTimer=SPAWN_FRAMES; }
    for(int i=0;i<MAXZ;i++){
        Actor *z=&zo[i]; if(!z->alive) continue;
        float dx=pl.x-z->x, dz=pl.z-z->z, d=sqrtf(dx*dx+dz*dz);
        z->yaw=atan2f(dx,dz)*180/M_PI;
        if(d>2.2f){
            float ox=z->x, oz=z->z;
            float tx=dx, tz=dz;
            if(d>10){                       /* seguir el camino rodeando muros */
                int i=cellOf(z->x), j=cellOf(z->z), best=flow[j*ZN+i], bi=-1, bj=-1;
                int top=zmap[j][i]+2;
                if(i>0    && zmap[j][i-1]<=top && flow[j*ZN+i-1]<best){ best=flow[j*ZN+i-1]; bi=i-1; bj=j; }
                if(i<ZN-1 && zmap[j][i+1]<=top && flow[j*ZN+i+1]<best){ best=flow[j*ZN+i+1]; bi=i+1; bj=j; }
                if(j>0    && zmap[j-1][i]<=top && flow[(j-1)*ZN+i]<best){ best=flow[(j-1)*ZN+i]; bi=i; bj=j-1; }
                if(j<ZN-1 && zmap[j+1][i]<=top && flow[(j+1)*ZN+i]<best){ best=flow[(j+1)*ZN+i]; bi=i; bj=j+1; }
                if(bi>=0){
                    float cx=(i+0.5f)*ZCELL-ZN*ZCELL/2-z->x, cz=(j+0.5f)*ZCELL-ZN*ZCELL/2-z->z;
                    /* centrarse antes de girar, para no engancharse en las esquinas */
                    if((bi!=i && fabsf(cz)>1.5f) || (bj!=j && fabsf(cx)>1.5f)){ tx=cx; tz=cz; }
                    else { tx=(bi+0.5f)*ZCELL-ZN*ZCELL/2-z->x; tz=(bj+0.5f)*ZCELL-ZN*ZCELL/2-z->z; }
                }
            }
            float tl=sqrtf(tx*tx+tz*tz)+0.001f;
            z->yaw=atan2f(tx,tz)*180/M_PI;
            moveAxis(z,tx/tl*0.12f,0,2.1f); moveAxis(z,0,tz/tl*0.12f,2.1f);
            z->walk+=0.15f;
            if(z->ground && fabsf(z->x-ox)+fabsf(z->z-oz)<0.05f) z->vy=1.0f;   /* salta obstáculos */
        }
        gravity(z);
        if(d<3.0f && fabsf(z->y-pl.y)<4 && (frame%45)==0){
            pl.hp-=10;
            if(pl.hp<=0){ respawn(); return; }
        }
    }
    if(pl.hp<100 && frame%40==0) pl.hp++;
}
static float shoot(float dx,float dy,float dz){
    int best=-1; float bt=250;
    for(int i=0;i<MAXZ;i++){
        if(!zo[i].alive) continue;
        float cx=zo[i].x-ex, cy=zo[i].y+3-ey, cz=zo[i].z-ez;
        float t=cx*dx+cy*dy+cz*dz; if(t<0||t>bt) continue;
        float px=cx-dx*t, py=cy-dy*t, pz=cz-dz*t;
        if(px*px+pz*pz<4.0f && fabsf(py)<3.0f){ best=i; bt=t; }
    }
    if(best>=0){
        for(float t=4;t<bt-3;t+=3) if(mapH(ex+dx*t,ez+dz*t)>ey+dy*t) return t;  /* pared */
        if(--zo[best].hp<=0) zo[best].alive=0;
        return bt;
    }
    return 100;
}

/* bala amarilla (solo visual; el daño es igual que antes) */
static void addBullet(float fx,float fy,float fz,float dist){
    float a=pl.yaw*M_PI/180, sn=sinf(a), cs=cosf(a);
    float x=pl.x-cs*1.5f+sn*3.2f, y=pl.y+3.8f, z=pl.z+sn*1.5f+cs*3.2f;   /* punta de la pistola */
    float dx=ex+fx*dist-x, dy=ey+fy*dist-y, dz=ez+fz*dist-z;
    float d=sqrtf(dx*dx+dy*dy+dz*dz)+0.001f;
    for(int i=0;i<MAXB;i++) if(bullets[i].dist<=0){
        bullets[i]=(Bullet){x,y,z,dx/d,dy/d,dz/d,d}; return;
    }
}
static void updateBullets(void){
    for(int i=0;i<MAXB;i++){
        Bullet *b=&bullets[i]; if(b->dist<=0) continue;
        b->x+=b->dx*3; b->y+=b->dy*3; b->z+=b->dz*3; b->dist-=3;
    }
}
/* cuadrado amarillo que siempre mira a la cámara */
static void drawBullets(float sy,float cy){
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_NONE);
    glBindTexture(0,0);
    for(int i=0;i<MAXB;i++){
        const Bullet *b=&bullets[i]; if(b->dist<=0) continue;
        glPushMatrix(); glTranslatef(U(b->x),U(b->y),U(b->z));
        const int h=32;                                  /* un stud de lado */
        int rx=(int)(cy*h), rz=(int)(-sy*h);
        glBegin(GL_QUADS);
        glColor(RGB15(31,31,0));
        glVertex3v16(-rx,-h,-rz); glVertex3v16(rx,-h,rz); glVertex3v16(rx,h,rz); glVertex3v16(-rx,h,-rz);
        glEnd();
        glPopMatrix(1);
    }
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_BACK);
}

/* ---------- dibujo ---------- */
static void drawMesh(const Mesh *m){
    glBindTexture(0, m->tex?texid[m->tex-1]:0);
    glBegin(GL_TRIANGLES);
    for(int i=0;i<m->n;i++){
        const Vtx *v=&m->v[i];
        glColor(v->c);
        if(m->tex) glTexCoord2t16(v->u,v->v);
        glVertex3v16(v->x,v->y,v->z);
    }
    glEnd();
}
static void limb(const Mesh *m,float pivot,float ang){
    glPushMatrix();
    glTranslatef(0,U(pivot),0); glRotatef(ang,1,0,0);
    drawMesh(m);
    glPopMatrix(1);
}
static void drawNoob(float x,float y,float z,float yaw,Pose p,int gun){
    glPushMatrix();
    glTranslatef(U(x),U(y),U(z)); glRotatef(yaw,0,1,0);
    limb(&noob_legl,2,p.ll); limb(&noob_legr,2,p.lr);
    drawMesh(&noob_torso);
    limb(&noob_arml,3.5f,p.al);
    limb(&noob_armr,3.5f,gun?-90:p.ar);
    glPushMatrix(); glTranslatef(0,U(3.95f),0); drawMesh(heads[acc]); if(!acc) drawMesh(&noob_face); glPopMatrix(1);
    if(gun){ glPushMatrix(); glTranslatef(U(-1.5f),U(3.7f),U(2.0f)); drawMesh(&gun_model); glPopMatrix(1); }
    glPopMatrix(1);
}
static void drawZombie(const Actor *a){
    float sw=sinf(a->walk)*(a->ground?57:0);
    float arm=-90+sinf(frame*0.08f+a->x)*6;          /* brazos al frente */
    glPushMatrix();
    glTranslatef(U(a->x),U(a->y),U(a->z)); glRotatef(a->yaw,0,1,0);
    limb(&zombie_legl,2,sw); limb(&zombie_legr,2,-sw);
    drawMesh(&zombie_torso);
    limb(&zombie_arml,3.5f,arm); limb(&zombie_armr,3.5f,arm);
    glPushMatrix(); glTranslatef(0,U(4),0); drawMesh(&zombie_head); drawMesh(&zombie_face); glPopMatrix(1);
    glPopMatrix(1);
}
static inline u16 shadeC(u16 c,int f){
    return (((c&31)*f)>>4) | (((((c>>5)&31)*f)>>4)<<5) | (((((c>>10)&31)*f)>>4)<<10);
}
static float toward(float v,float goal,float step){
    if(v<goal){ v+=step; if(v>goal) v=goal; }
    else { v-=step; if(v<goal) v=goal; }
    return v;
}
static void animatePlayer(void){
    Pose g; float step=10;
    if(!pl.ground){ Pose j={-180,-180,0,0}; g=j; step=18; }      /* salto/caída: brazos arriba */
    else if(moving){ float a=sinf(pl.walk)*57; Pose w={a,-a,-a,a}; g=w; step=14; }
    else { float a=sinf(frame/60.0f)*6; Pose i={a,-a,0,0}; g=i; }  /* quieto */
    pp.al=toward(pp.al,g.al,step); pp.ar=toward(pp.ar,g.ar,step);
    pp.ll=toward(pp.ll,g.ll,step); pp.lr=toward(pp.lr,g.lr,step);
}
static void quad(u16 c,int ax,int ay,int az,int bx,int by,int bz,int cx,int cy,int cz,int dx,int dy,int dz){
    glColor(c);
    glVertex3v16(ax,ay,az); glVertex3v16(bx,by,bz); glVertex3v16(cx,cy,cz); glVertex3v16(dx,dy,dz);
}
static void drawObby(void){
    glBindTexture(0,0); glBegin(GL_QUADS);
    int px=ex*64, py=ey*64, pz=ez*64;
    for(int i=0;i<obby_count;i++){
        const Box *b=&obby_boxes[i];
        int x0=b->x0,y0=b->y0,z0=b->z0,x1=b->x1,y1=b->y1,z1=b->z1;
        if(abs(x0-px)>150*64 || abs(z0-pz)>150*64) continue;
        u16 c=b->c;
        if(py>y1) quad(c,x0,y1,z1, x1,y1,z1, x1,y1,z0, x0,y1,z0);
        if(b->type==2) continue;
        if(py<y0) quad(shadeC(c,8),x0,y0,z0, x1,y0,z0, x1,y0,z1, x0,y0,z1);
        if(pz>z1) quad(shadeC(c,13),x0,y0,z1, x1,y0,z1, x1,y1,z1, x0,y1,z1);
        if(pz<z0) quad(shadeC(c,10),x1,y0,z0, x0,y0,z0, x0,y1,z0, x1,y1,z0);
        if(px>x1) quad(shadeC(c,11),x1,y0,z1, x1,y0,z0, x1,y1,z0, x1,y1,z1);
        if(px<x0) quad(shadeC(c,12),x0,y0,z0, x0,y0,z1, x0,y1,z1, x0,y1,z0);
    }
    glEnd();
}
static void drawMap(float fx,float fz){
    glBindTexture(0,0); glBegin(GL_QUADS);
    int px=ex, pz=ez, ifx=fx*256, ifz=fz*256;
    for(int i=0;i<zquad_count;i++){
        const Quad *q=&zquads[i];
        int dx=q->cx-px, dz=q->cz-pz;
        if(dx*dx+dz*dz>125*125) continue;
        if(dx*ifx+dz*ifz < -24*256) continue;     /* detrás de la cámara */
        glColor(q->c);
        for(int k=0;k<4;k++) glVertex3v16(q->p[k].x,q->p[k].y,q->p[k].z);
    }
    glEnd();
}

/* ---------- escenas ---------- */
static void startLoad(int to);
static void menuFrame(u32 down,touchPosition t){
    if(scene==MENU){
        if(down&KEY_TOUCH){
            if(t.py<28 && t.px>=94 && t.px<224){ setScene(AVATAR); return; }
            if(t.px>=153 && t.px<223 && t.py>=35 && t.py<105){ startLoad(ZOMBIE); return; }
            if(t.px>=240){ setScene(HUB); return; }
            if(t.px>=153 && t.px<223 && t.py>=109 && t.py<179){ startLoad(OBBY); return; }
        }
    } else {
        if(down&KEY_TOUCH){
            if((t.py<28 && t.px<94) ){ setScene(MENU); return; }
            int pick=0;
            if(t.px<68)      pick = (t.py>=30&&t.py<98)?1 : (t.py>=108&&t.py<178)?3:0;
            else if(t.px>170) pick = (t.py>=33&&t.py<101)?2 : (t.py>=111&&t.py<181)?4:0;
            if(pick) acc = (acc==pick)?0:pick;       /* tocar otra vez lo quita */
        }
        if(down&KEY_B){ setScene(MENU); return; }
    }
    float k = scene==MENU?28.0f:30.0f, cx = scene==MENU?68.0f:128.0f, top=36.0f;
    float l=-cx/k, r=(256-cx)/k, hi=5.2f+top/k, lo=hi-192/k;
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glOrthof32(floattof32(U(l)),floattof32(U(r)),floattof32(U(lo)),floattof32(U(hi)),floattof32(-1),floattof32(1));
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    Pose idle={0,0,0,0};
    drawNoob(0,0,0,0,idle,0);
}

static void gameFrame(u32 down,u32 held,touchPosition t){
    static int lx,ly,drag;
    if(paused){
        if(down&KEY_TOUCH && t.px>=52 && t.px<=204){
            if(t.py>=58&&t.py<88){ paused=0; respawn(); drawHud(); }
            else if(t.py>=98&&t.py<128){ setScene(MENU); return; }
            else if(t.py>=138&&t.py<168){ paused=0; drawHud(); }
        }
        if(down&KEY_START){ paused=0; drawHud(); }
    } else if((down&KEY_START) || (down&KEY_TOUCH && t.px<46 && t.py<45)){
        paused=1; drawHud();
    }
    /* cámara: arrastrar en la Touch Zone (o L/R) */
    if(!paused && (held&KEY_TOUCH) && t.py>45){
        if(drag){ camYaw-=(t.px-lx)*0.018f; camPitch+=(t.py-ly)*0.012f; }
        lx=t.px; ly=t.py; drag=1;
    } else drag=0;
    if(!paused){
        if(held&KEY_L) camYaw+=0.05f;
        if(held&KEY_R) camYaw-=0.05f;
    }
    if(camPitch<-0.35f) camPitch=-0.35f;
    if(camPitch>1.2f) camPitch=1.2f;
    float sy=sinf(camYaw), cy=cosf(camYaw);

    if(!paused){
        float mx=0,mz=0;
        if(held&KEY_UP)   { mx+=sy; mz+=cy; }
        if(held&KEY_DOWN) { mx-=sy; mz-=cy; }
        if(held&KEY_RIGHT){ mx-=cy; mz+=sy; }
        if(held&KEY_LEFT) { mx+=cy; mz-=sy; }
        float len=sqrtf(mx*mx+mz*mz); moving=len>0.1f;
        if(moving){
            mx*=SPEED/len; mz*=SPEED/len;
            moveAxis(&pl,mx,0,2.1f); moveAxis(&pl,0,mz,2.1f);
            pl.yaw=atan2f(mx,mz)*180/M_PI; pl.walk+=0.16f;
        }
        if(scene==ZOMBIE) pl.yaw=camYaw*180/M_PI;
        if((held&(KEY_A|KEY_B)) && pl.ground) pl.vy=JUMP;
        gravity(&pl);
        if(scene==OBBY) obbyTriggers(); else updateZombies();
    }

    /* posición de la cámara */
    float cp=cosf(camPitch), fx=sy*cp, fy=-sinf(camPitch), fz=cy*cp;
    float tx=pl.x, ty=pl.y+4.5f, tz=pl.z, dist=15;
    if(scene==ZOMBIE){ tx+=-cy*2.5f; tz+=sy*2.5f; ty+=1.0f; dist=12; }
    if(scene==ZOMBIE){
        float d=2; while(d<dist && mapH(tx-fx*(d+1),tz-fz*(d+1))<ty-fy*(d+1)) d+=1;
        dist=d;
    }
    ex=tx-fx*dist; ey=ty-fy*dist; ez=tz-fz*dist;

    if(scene==ZOMBIE && !paused){
        if(shootCd) shootCd--;
        if((held&KEY_X) && !shootCd){
            shootCd=18; addBullet(fx,fy,fz,shoot(fx,fy,fz));
            if(noise>=0) soundKill(noise);
            noise=soundPlayNoise(2000,100,64); noiseT=4;
        }
    }
    if(noise>=0 && --noiseT<=0){ soundKill(noise); noise=-1; }

    /* barra de vida */
    if(scene==ZOMBIE && !paused && shownHp!=pl.hp){
        shownHp=pl.hp;
        fillRect(bgGetGfxPtr(bgSub),78,183,100,6,0x8000|5);
        fillRect(bgGetGfxPtr(bgSub),78,183,pl.hp,6,0x8000|(27<<5)|4);
    }

    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(65,256.0f/192.0f,0.03f,4.0f);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    gluLookAt(U(ex),U(ey),U(ez), U(ex+fx*20),U(ey+fy*20),U(ez+fz*20), 0,1,0);

    if(!paused){ animatePlayer(); updateBullets(); }
    drawNoob(pl.x,pl.y,pl.z,pl.yaw,pp,scene==ZOMBIE);
    if(scene==ZOMBIE){
        for(int i=0;i<MAXZ;i++){
            if(!zo[i].alive) continue;
            float dx=zo[i].x-ex, dz=zo[i].z-ez;
            if(dx*dx+dz*dz<120*120 && dx*sy+dz*cy>0) drawZombie(&zo[i]);
        }
        drawMap(sy,cy);
        drawBullets(sy,cy);
    } else drawObby();
}

#include "games.inc"

int main(void){
    nitroFSInit(NULL);
    videoSetMode(MODE_5_3D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_TEXTURE);
    vramSetBankB(VRAM_B_TEXTURE);
    vramSetBankC(VRAM_C_SUB_BG);
    vramSetBankD(VRAM_D_MAIN_BG_0x06000000);
    bgMain=bgInit(3,BgType_Bmp16,BgSize_B16_256x256,0,0);
    bgSub=bgInitSub(3,BgType_Bmp16,BgSize_B16_256x256,0,0);
    dmaFillHalfWords(0,bgGetGfxPtr(bgSub),256*256*2);

    glInit();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ANTIALIAS);
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0,0,255,191);
    glGenTextures(NTEX,texid);
    for(int i=0;i<NTEX;i++){
        int sz = textures[i].size==128?TEXTURE_SIZE_128 : textures[i].size==64?TEXTURE_SIZE_64 : TEXTURE_SIZE_32;
        glBindTexture(0,texid[i]);
        glTexImage2D(0,0,GL_RGBA,sz,sz,0,TEXGEN_TEXCOORD|GL_TEXTURE_WRAP_S|GL_TEXTURE_WRAP_T,textures[i].data);
    }
    glGenTextures(4,bubId);
    for(int i=0;i<4;i++){
        glBindTexture(0,bubId[i]);
        glTexImage2D(0,0,GL_RGBA,TEXTURE_SIZE_64,TEXTURE_SIZE_64,0,TEXGEN_TEXCOORD,bubTex[i]);
    }
    glGenTextures(3,topId);
    for(int i=0;i<3;i++){
        glBindTexture(0,topId[i]);
        glTexImage2D(0,0,GL_RGBA,TEXTURE_SIZE_64,TEXTURE_SIZE_64,0,TEXGEN_TEXCOORD,topTex[i]);
    }
    soundEnable();
    setScene(MENU);

    while(1){
        swiWaitForVBlank();
        scanKeys();
        u32 down=keysDown(), held=keysHeld();
        touchPosition t; touchRead(&t);
        frame++;
        glPolyFmt(POLY_ALPHA(31)|POLY_CULL_BACK);
        if(scene<=AVATAR) menuFrame(down,t);
        else if(scene==HUB) hubFrame(down,t);
        else if(scene==LOADING) loadFrame();
        else if(scene==PIZZA||scene==PRISON) worldFrame(down,held,t);
        else gameFrame(down,held,t);
        glFlush(0);
    }
    return 0;
}
