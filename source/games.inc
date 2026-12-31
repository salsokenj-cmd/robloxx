/* ---------- hub, pantalla de carga, Pizzeria y Prison Life ---------- */
static const u16 *const bubTex[4]={t_cheese,t_champ,t_pepper,t_soda};
static const Mesh *const food[4]={&m_cheese,&m_champ,&m_pepper,&m_soda};
static int bubId[4], topId[3];
static const u16 *const topTex[3]={p_cheese,p_champ,p_pepper};
enum{P_NONE,P_PAUSE,P_PICK};
static int popup, job, money, dirty, loadT, loadTo;
static const Box *wb; static int wn;

/* letra igual a la del menu */
static int textw(const char *s){ int w=0; for(;*s;s++) w+=font_w[*s-32]; return w; }
static void text(int x,int y,const char *s,u16 c){
    u16 *g=bgGetGfxPtr(bgSub);
    for(;*s;s++){
        int k=*s-32;
        for(int j=0;j<14;j++) for(int i=0;i<16;i++) if(font_r[k][j]&(1<<i)) g[(y+j)*256+x+i]=c;
        x+=font_w[k];
    }
}
static void ctext(int y,const char *s){ text(128-textw(s)/2,y,s,RGB15(31,31,31)|0x8000); }

/* ---------- menu de juegos y carga ---------- */
static void startLoad(int to){ loadTo=to; setScene(LOADING); }
static void hubFrame(u32 down,touchPosition t){
    if(down&KEY_B){ setScene(MENU); return; }
    if(!(down&KEY_TOUCH)) return;
    if(t.py<28 && t.px<94) setScene(MENU);
    else if(t.py<28 && t.px<224) setScene(AVATAR);
    else if(t.py>=52 && t.py<152){
        if(t.px>=20 && t.px<120) startLoad(PIZZA);
        else if(t.px>=136 && t.px<236) startLoad(PRISON);
    }
}
static void loadFrame(void){
    loadT++;
    u16 *g=bgGetGfxPtr(bgMain);
    fillRect(g,48,150,160,10,0x8000);
    fillRect(g,50,152,loadT*156/240,6,0xFFFF);
    if(loadT>=240) setScene(loadTo);              /* 4 segundos */
}

/* ---------- fisica del mundo ---------- */
static const Box *wsolid(float x,float y,float z,float r){
    int X0=(x-r)*64,X1=(x+r)*64,Z0=(z-r)*64,Z1=(z+r)*64,Y0=y*64,Y1=Y0+5*64;
    for(int i=0;i<wn;i++){
        const Box *b=&wb[i];
        if(b->type!=2 && X1>b->x0 && X0<b->x1 && Z1>b->z0 && Z0<b->z1 && Y1>b->y0 && Y0<b->y1) return b;
    }
    return 0;
}
static int wmove(Actor *a,float dx,float dz,float r){
    float nx=a->x+dx, nz=a->z+dz;
    if(fabsf(nx)>480||fabsf(nz)>480) return 0;
    const Box *b=wsolid(nx,a->y+0.02f,nz,r);
    if(!b){ a->x=nx; a->z=nz; return 1; }
    float top=b->y1/64.0f;
    if(top-a->y<=2.1f && !wsolid(nx,top+0.02f,nz,r)){ a->x=nx; a->y=top; a->z=nz; return 1; }
    return 0;
}
static void wgrav(Actor *a){
    a->vy-=GRAV; if(a->vy<-1.5f) a->vy=-1.5f;
    float ny=a->y+a->vy; a->ground=0;
    const Box *b=wsolid(a->x,ny,a->z,0.9f);
    if(b){ if(a->vy<=0) { ny=b->y1/64.0f; a->ground=1; } else ny=a->y; a->vy=0; }
    if(ny<=0){ ny=0; a->vy=0; a->ground=1; }
    a->y=ny;
}
static float camDist(float tx,float ty,float tz,float fx,float fy,float fz,float dist){
    static const Box *near[160]; int n=0, X=tx*64, Z=tz*64, R=(dist+1)*64;
    for(int i=0;i<wn && n<160;i++){ const Box *b=&wb[i];
        if(b->type!=2 && b->x1>X-R && b->x0<X+R && b->z1>Z-R && b->z0<Z+R) near[n++]=b; }
    float d;
    for(d=1;d<dist;d+=0.4f){
        int x=(tx-fx*(d+0.6f))*64, y=(ty-fy*(d+0.6f))*64, z=(tz-fz*(d+0.6f))*64;
        for(int i=0;i<n;i++){ const Box *b=near[i];
            if(x>b->x0 && x<b->x1 && y>b->y0 && y<b->y1 && z>b->z0 && z<b->z1) return d; }
    }
    return dist;
}
static float dist2(float ax,float az,float bx,float bz){ return (ax-bx)*(ax-bx)+(az-bz)*(az-bz); }

/* ---------- vehiculo (moto o patrulla) ---------- */
static Actor veh; static int riding; static float vspeed;
static void vehicleDrive(u32 held){
    if(held&KEY_UP) vspeed+=0.025f; else if(held&KEY_DOWN) vspeed-=0.035f; else vspeed*=0.95f;
    if(vspeed>0.9f) vspeed=0.9f;
    if(vspeed<-0.3f) vspeed=-0.3f;
    if(held&KEY_LEFT) veh.yaw+=2.5f;
    if(held&KEY_RIGHT) veh.yaw-=2.5f;
    float a=veh.yaw*M_PI/180;
    if(!wmove(&veh,sinf(a)*vspeed,cosf(a)*vspeed,scene==PRISON?3.0f:1.6f)) vspeed*=-0.3f;
    wgrav(&veh);
    pl.x=veh.x; pl.z=veh.z; pl.y=veh.y; pl.yaw=veh.yaw; pl.vy=0; pl.ground=1;
    camYaw=a;
}
/* X: subir o bajar. Devuelve 1 si la tecla se uso */
static int vehicleToggle(void){
    dirty=1;
    if(riding){
        float a=veh.yaw*M_PI/180, s=scene==PRISON?6:4;
        if(wsolid(veh.x+cosf(a)*s,veh.y+0.1f,veh.z-sinf(a)*s,0.9f)) s=-s;
        pl.x=veh.x+cosf(a)*s; pl.z=veh.z-sinf(a)*s; riding=0; vspeed=0; return 1;
    }
    if(veh.alive && dist2(pl.x,pl.z,veh.x,veh.z)<(scene==PRISON?121:64)){ riding=1; return 1; }
    return 0;
}

/* ---------- pizzeria ---------- */
#define MAXC 5
static Actor cust[MAXC]; static int order[MAXC], leaving[MAXC];
static int ticket[MAXC], nextTicket;
static float doorX, doorZ, getX, getZ;
static int custT, ovenT, ovenFull, baked, horder[5], hdone, hand, handT, waitT, msgT;
static float SX,SZ;
#define CASHX 39
#define CASHZ 414
#define OVENX 57
#define OVENZ 380
#define BIKEX 40
#define BIKEZ 250
static void newRound(void){ for(int i=0;i<5;i++) horder[i]=rand()%4; hdone=0; hand=-1; waitT=0; dirty=1; }
static void pizzaStart(void){
    wb=pizza_boxes; wn=pizza_count; SX=p_shop[0]; SZ=p_shop[1];
    memset(cust,0,sizeof(cust)); custT=240; ovenFull=0; baked=0; money=0; msgT=0; newRound();
    memset(&veh,0,sizeof(veh)); veh.x=BIKEX; veh.z=BIKEZ; veh.y=1; veh.alive=1; veh.yaw=180;
    pl.x=CASHX; pl.z=CASHZ; pl.y=1;
}
/* numero de la casa sin entregar mas cercana */
static int nextHouse(void){
    int best=-1; float bd=1e9f;
    for(int i=0;i<5;i++) if(!(hdone&(1<<i))){
        float d=dist2(pl.x,pl.z,p_house[i][0],p_house[i][1]); if(d<bd){bd=d;best=i;}
    }
    return best;
}
static void pizzaUpdate(u32 down,touchPosition t){
    if(--custT<=0){                       /* un cliente cada 4 segundos */
        for(int i=0;i<MAXC;i++) if(!cust[i].alive){
            memset(&cust[i],0,sizeof(Actor)); cust[i].alive=1; cust[i].x=CASHX; cust[i].z=CASHZ+40;
            order[i]=rand()%4; leaving[i]=0; ticket[i]=nextTicket++; break;
        }
        custT=240; dirty=1;
    }
    int first=-1;
    for(int i=0;i<MAXC;i++){
        Actor *c=&cust[i]; if(!c->alive) continue;
        int slot=0;
        for(int j=0;j<MAXC;j++) if(cust[j].alive && !leaving[j] && ticket[j]<ticket[i]) slot++;
        float tx=leaving[i]?CASHX+24:CASHX, tz=leaving[i]?CASHZ+28:CASHZ+11+slot*4;
        if(!leaving[i] && !slot) first=i;
        float dx=tx-c->x, dz=tz-c->z, d=sqrtf(dx*dx+dz*dz);
        if(d>0.5f){ c->x+=dx/d*0.2f; c->z+=dz/d*0.2f; c->yaw=atan2f(dx,dz)*180/M_PI; c->walk+=0.16f; }
        else { c->walk=0; if(leaving[i]) c->alive=0; else c->yaw=180; }
    }
    if(job==0 && (down&KEY_TOUCH) && t.py<45 && t.px>=50 && first>=0 && dist2(pl.x,pl.z,CASHX,CASHZ)<144){
        int k=(t.px-50)/53; if(k>3) k=3;
        if(k==order[first] && dist2(cust[first].x,cust[first].z,CASHX,CASHZ+11)<4){ leaving[first]=1; money+=10; msgT=60; }
        else msgT=-60;
        dirty=1;
    }
    if(ovenFull && ovenT>0 && --ovenT%15==0) dirty=1;
    if(job==1 && (down&KEY_Y) && dist2(pl.x,pl.z,OVENX,OVENZ)<100){
        if(!ovenFull){ ovenFull=1; ovenT=300; }
        else if(ovenT==0){ ovenFull=0; baked++; money+=15; }
        dirty=1;
    }
    if(job==2){
        if(waitT>0){ if(--waitT==0) newRound(); else if(waitT%60==0) dirty=1; }
        else if(hand<0){
            int h=nextHouse();
            if(h>=0 && dist2(pl.x,pl.z,p_house[h][0],p_house[h][1])<144){
                static const s8 dir[5]={-1,1,-1,-1,1};
                hand=h; handT=270;
                doorX=p_house[h][0]+dir[h]*7; doorZ=p_house[h][1];
                float dx=pl.x-doorX, dz=pl.z-doorZ, d=sqrtf(dx*dx+dz*dz)+0.01f, k=d-(riding?4.5f:3);
                if(k<2) k=2;
                if(k>14) k=14;
                getX=doorX+dx/d*k; getZ=doorZ+dz/d*k; vspeed=0;
            }
        } else if(--handT<=0){
            hdone|=1<<hand; hand=-1; money+=20; dirty=1;
            if(hdone==31) waitT=600;              /* 10 segundos */
        }
    }
    if(msgT>0){ if(--msgT==0) dirty=1; } else if(msgT<0){ if(++msgT==0) dirty=1; }
}

/* ---------- prison life ---------- */
#define MAXN 10                                   /* 0-4 policias, 5-9 criminales */
static Actor npc[MAXN]; static int wpn[MAXN], cd[MAXN], team, myWpn, spawnT, swingT;
static const s16 TS[2][2]={{250,-90},{250,70}};
#define PADX 215
#define PADZ -10
static int onPad;
static void prisonSpawnPlayer(void){ pl.x=TS[team][0]-14; pl.z=TS[team][1]; pl.y=1; pl.hp=100; riding=0; dirty=1; }
static void prisonStart(void){
    wb=jail_boxes; wn=jail_count; memset(npc,0,sizeof(npc)); memset(&veh,0,sizeof(veh));
    spawnT=30; myWpn=0; onPad=0; swingT=0; prisonSpawnPlayer();
}
static void hurt(Actor *a,int dmg){ a->hp-=dmg; if(a->hp<=0) a->alive=0; }
static int blocked(float x,float y,float z,float tx,float ty,float tz){
    for(int k=1;k<8;k++){ float f=k/8.0f; if(wsolid(x+(tx-x)*f,y+(ty-y)*f-2.5f,z+(tz-z)*f,0.1f)) return 1; }
    return 0;
}
static void tracer(float x,float y,float z,float tx,float ty,float tz){
    float dx=tx-x,dy=ty-y,dz=tz-z,d=sqrtf(dx*dx+dy*dy+dz*dz)+0.001f;
    for(int i=0;i<MAXB;i++) if(bullets[i].dist<=0){ bullets[i]=(Bullet){x,y,z,dx/d,dy/d,dz/d,d}; return; }
}
static void prisonUpdate(u32 held){
    if(--spawnT<=0){                              /* uno de cada bando cada 2 segundos */
        for(int s=0;s<2;s++) for(int i=s*5;i<s*5+3;i++) if(!npc[i].alive){     /* maximo 3 por bando */
            memset(&npc[i],0,sizeof(Actor)); npc[i].alive=1; npc[i].hp=100;
            npc[i].x=TS[s][0]+(i%5)*5-10; npc[i].z=TS[s][1]; npc[i].y=1;
            wpn[i]=rand()&1; cd[i]=60; break;
        }
        spawnT=120;
    }
    for(int i=0;i<MAXN;i++){
        Actor *a=&npc[i]; if(!a->alive) continue;
        int s=i/5, tg=-2; float best=1e9f;
        for(int j=(1-s)*5;j<(1-s)*5+5;j++) if(npc[j].alive){
            float d=dist2(a->x,a->z,npc[j].x,npc[j].z); if(d<best){best=d;tg=j;}
        }
        if(team!=s && dist2(a->x,a->z,pl.x,pl.z)<best){ best=dist2(a->x,a->z,pl.x,pl.z); tg=-1; }
        if(cd[i]>0) cd[i]--;
        if(tg>-2){
            Actor *e=tg<0?&pl:&npc[tg];
            float dx=e->x-a->x, dz=e->z-a->z, d=sqrtf(best)+0.001f, range=wpn[i]?4.0f:30.0f;
            a->yaw=atan2f(dx,dz)*180/M_PI;
            if(d>range){
                if(!wmove(a,dx/d*0.13f,dz/d*0.13f,0.9f)) wmove(a,dz/d*0.13f,-dx/d*0.13f,0.9f);
                a->walk+=0.15f;
            } else {
                a->walk=0;
                if(!cd[i] && (wpn[i] || !blocked(a->x,a->y+3.5f,a->z,e->x,e->y+3,e->z))){
                    cd[i]=wpn[i]?45:70;
                    if(!wpn[i]) tracer(a->x,a->y+3.5f,a->z,e->x,e->y+3,e->z);
                    if(tg<0){ pl.hp-=wpn[i]?12:6; dirty=1; }
                    else hurt(e,wpn[i]?20:14);
                }
            }
        }
        wgrav(a);
    }
    if(pl.hp<=0){ prisonSpawnPlayer(); return; }
    if(pl.hp<100 && frame%40==0){ pl.hp++; dirty=1; }
    /* placa: aparece la patrulla cada vez que te paras encima */
    int on=!riding && dist2(pl.x,pl.z,PADX,PADZ)<16;
    if(on && !onPad){ memset(&veh,0,sizeof(veh)); veh.alive=1; veh.x=PADX+16; veh.z=PADZ; veh.y=1; }
    onPad=on; (void)held;
}
static void attack(float fx,float fy,float fz){
    int foe=(1-team)*5;
    if(myWpn==1){
        swingT=16; float a=pl.yaw*M_PI/180;
        for(int i=foe;i<foe+5;i++) if(npc[i].alive && dist2(npc[i].x,npc[i].z,pl.x+sinf(a)*3,pl.z+cosf(a)*3)<16) hurt(&npc[i],35);
        return;
    }
    int hit=-1; float bt=120;
    for(int i=foe;i<foe+5;i++) if(npc[i].alive){
        float cx=npc[i].x-ex, cy=npc[i].y+3-ey, cz=npc[i].z-ez, k=cx*fx+cy*fy+cz*fz;
        if(k<0||k>bt) continue;
        float px=cx-fx*k, py=cy-fy*k, pz=cz-fz*k;
        if(px*px+pz*pz<5 && fabsf(py)<3.5f){ hit=i; bt=k; }
    }
    addBullet(fx,fy,fz,hit>=0?bt:80);
    if(hit>=0 && !blocked(pl.x,pl.y+3.5f,pl.z,npc[hit].x,npc[hit].y+3,npc[hit].z)) hurt(&npc[hit],34);
    if(noise>=0) soundKill(noise);
    noise=soundPlayNoise(2000,100,64); noiseT=4;
}

/* ---------- HUD ---------- */
static void worldHud(void){
    u16 *g=bgGetGfxPtr(bgSub); dirty=0;
    if(scene==PRISON){
        if(popup){ showBg(bgSub,popup==P_PAUSE?bg_pause_prison_bin:bg_team_bin); return; }
        showBg(bgSub,bg_prison_bin);
        fillRect(g,myWpn?114:60,37,34,3,0x8000|RGB15(31,31,0));      /* arma elegida */
        fillRect(g,78,183,100,6,0x8000|5);                           /* barra de vida del mapa zombie */
        if(pl.hp>0) fillRect(g,78,183,pl.hp,6,0x8000|(27<<5)|4);
        return;
    }
    if(popup){ showBg(bgSub,popup==P_PAUSE?bg_pause_pizza_bin:bg_jobs_bin); return; }
    showBg(bgSub,bg_pizza_bin);
    static const u16 jc[3]={RGB15(5,15,27),RGB15(27,17,3),RGB15(25,5,5)};
    fillRect(g,39,48,180,86,RGB15(31,31,31)|0x8000);            /* mismo estilo que el menu */
    fillRect(g,41,50,176,82,RGB15(1,0,5)|0x8000);
    fillRect(g,52,56,153,22,jc[job]|0x8000);
    ctext(60,job==0?"Cajero":job==1?"Cocinero":"Repartidor");
    char n[20]; sprintf(n,"Dinero: $%d",money); ctext(84,n);
    fillRect(g,52,102,153,22,RGB15(10,10,10)|0x8000);
    if(job==0) ctext(106,msgT>0?"Bien!":msgT<0?"Ese no es":"Toca el pedido");
    if(job==1){
        ctext(106,!ovenFull?"Y junto al horno":ovenT?"Horneando...":"Y para sacar");
        if(ovenFull) fillRect(g,52,125,(300-ovenT)*153/300,4,RGB15(31,16,0)|0x8000);
    }
    if(job==2) ctext(106,waitT?"Espera los pedidos":riding?"Sigue la flecha":"X para subir a la moto");
}
static void jobStart(void){                 /* cada trabajo empieza en su puesto */
    riding=0; vspeed=0; pl.vy=0; pl.y=1;
    if(job==0){ pl.x=CASHX; pl.z=CASHZ; camYaw=0; }
    else if(job==1){ pl.x=OVENX-6; pl.z=OVENZ+3; camYaw=(float)M_PI/2; }
    else { pl.x=BIKEX+5; pl.z=BIKEZ; camYaw=(float)M_PI; }
    pl.yaw=camYaw*180/M_PI;
    hand=-1;
    memset(&veh,0,sizeof(veh));
    if(job==2){ veh.alive=1; veh.x=pl.x-4.5f; veh.z=pl.z; veh.y=1; veh.yaw=180; }   /* moto al lado */
}
static void popupTouch(u32 down,touchPosition t){
    if(down&KEY_START && popup==P_PAUSE){ popup=P_NONE; dirty=1; return; }
    if(!(down&KEY_TOUCH) || t.px<52 || t.px>204) return;
    int y0=(scene==PRISON && popup==P_PAUSE)?38:58, n=(y0==38)?4:(popup==P_PICK&&scene==PRISON)?2:3;
    int b=(t.py-y0)/40;
    if(t.py<y0 || b>=n || (t.py-y0)%40>=30) return;
    if(popup==P_PICK){
        popup=P_NONE;
        if(scene==PIZZA){ job=b; jobStart(); } else { team=b; prisonSpawnPlayer(); }
    } else if(scene==PRISON){
        if(b==2){ setScene(MENU); return; }
        if(b==0) prisonSpawnPlayer();
        popup=b==1?P_PICK:P_NONE;
    } else {
        if(b==1){ setScene(MENU); return; }
        popup=b==0?P_PICK:P_NONE;
    }
    dirty=1;
}

/* ---------- dibujo del mundo ---------- */
static void drawWorld(float fx,float fz){
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_NONE);
    glBindTexture(0,0); glBegin(GL_QUADS);
    int gx=pl.x>360?360:pl.x<-360?-360:pl.x, gz=pl.z>360?360:pl.z<-360?-360:pl.z;
    quad(scene==PIZZA?RGB15(9,18,7):RGB15(14,15,9),(gx-130)*64,-30,(gz-130)*64,(gx+130)*64,-30,(gz-130)*64,
         (gx+130)*64,-30,(gz+130)*64,(gx-130)*64,-30,(gz+130)*64);
    int px=ex*64, py=ey*64, pz=ez*64, ifx=fx*256, ifz=fz*256;
    for(int pass=0;pass<2;pass++) for(int i=0;i<wn;i++){
        const Box *b=&wb[i];
        int x0=b->x0,y0=b->y0,z0=b->z0,x1=b->x1,y1=b->y1,z1=b->z1;
        int nx=px<x0?x0-px:px>x1?px-x1:0, nz=pz<z0?z0-pz:pz>z1?pz-z1:0;
        if(nx>90*64||nz>90*64) continue;
        if((nx>35*64||nz>35*64)!=pass) continue;       /* lo cercano se dibuja primero */
        if(pass && x1-x0<3*64 && z1-z0<3*64 && y1-y0<4*64) continue;
        int far1=((ifx>0?x1:x0)-px)/256*ifx+((ifz>0?z1:z0)-pz)/256*ifz;
        if(far1<-8*64) continue;                  /* detras de la camara */
        u16 c=b->c;
        if(py>y1) quad(c,x0,y1,z1, x1,y1,z1, x1,y1,z0, x0,y1,z0);
        if(b->type==2) continue;
        if(py<y0) quad(shadeC(c,9),x0,y0,z0, x1,y0,z0, x1,y0,z1, x0,y0,z1);
        if(pz>z1) quad(shadeC(c,13),x0,y0,z1, x1,y0,z1, x1,y1,z1, x0,y1,z1);
        if(pz<z0) quad(shadeC(c,10),x1,y0,z0, x0,y0,z0, x0,y1,z0, x1,y1,z0);
        if(px>x1) quad(shadeC(c,11),x1,y0,z1, x1,y0,z0, x1,y1,z0, x1,y1,z1);
        if(px<x0) quad(shadeC(c,12),x0,y0,z0, x0,y0,z1, x0,y1,z1, x0,y1,z0);
    }
    glEnd();
}
static void drawAt(const Mesh *m,float x,float y,float z,float yaw){
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_NONE);
    glPushMatrix(); glTranslatef(U(x),U(y),U(z)); glRotatef(yaw,0,1,0); drawMesh(m); glPopMatrix(1);
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_BACK);
}
/* pizza del modelo con su imagen encima */
static void drawFood(int k,float x,float y,float z){
    drawAt(food[k],x,y,z,0);
    if(k==3) return;
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_NONE);
    glPushMatrix(); glTranslatef(U(x),U(y+(k==1?0.55f:0.45f)),U(z));
    glBindTexture(0,topId[k]); glBegin(GL_QUADS); glColor(RGB15(31,31,31));
    glTexCoord2t16(0,0); glVertex3v16(-80,0,80);
    glTexCoord2t16(1023,0); glVertex3v16(80,0,80);
    glTexCoord2t16(1023,1023); glVertex3v16(80,0,-80);
    glTexCoord2t16(0,1023); glVertex3v16(-80,0,-80);
    glEnd(); glPopMatrix(1);
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_BACK);
}
static void slab(float x,float y,float z,float w,float h,float d,u16 c){
    int X=x*64,Y=y*64,Z=z*64,W=w*32,H=h*64,D=d*32;
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_NONE); glBindTexture(0,0); glBegin(GL_QUADS);
    quad(c,X-W,Y+H,Z-D, X+W,Y+H,Z-D, X+W,Y+H,Z+D, X-W,Y+H,Z+D);
    quad(shadeC(c,11),X-W,Y,Z+D, X+W,Y,Z+D, X+W,Y+H,Z+D, X-W,Y+H,Z+D);
    quad(shadeC(c,11),X-W,Y,Z-D, X+W,Y,Z-D, X+W,Y+H,Z-D, X-W,Y+H,Z-D);
    quad(shadeC(c,9),X-W,Y,Z-D, X-W,Y,Z+D, X-W,Y+H,Z+D, X-W,Y+H,Z-D);
    quad(shadeC(c,9),X+W,Y,Z-D, X+W,Y,Z+D, X+W,Y+H,Z+D, X+W,Y+H,Z-D);
    glEnd(); glPolyFmt(POLY_ALPHA(31)|POLY_CULL_BACK);
}
static void bubble(int k,float x,float y,float z){
    float a=camYaw; int rx=-cosf(a)*96, rz=sinf(a)*96;
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_NONE);
    glPushMatrix(); glTranslatef(U(x),U(y),U(z));
    glBindTexture(0,bubId[k]); glBegin(GL_QUADS); glColor(RGB15(31,31,31));
    glTexCoord2t16(0,1023); glVertex3v16(-rx,0,-rz);
    glTexCoord2t16(1023,1023); glVertex3v16(rx,0,rz);
    glTexCoord2t16(1023,0); glVertex3v16(rx,192,rz);
    glTexCoord2t16(0,0); glVertex3v16(-rx,192,-rz);
    glEnd(); glPopMatrix(1);
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_BACK);
}
/* bate empunado: el pomo queda en la mano y el golpe baja hacia delante */
static void drawBat(const Mesh *m,int swing){
    glPushMatrix(); glTranslatef(U(-1.5f),U(3.5f),U(1.5f));
    glRotatef(55-swing*6,1,0,0);                /* m: punta gruesa hacia -z, pomo hacia +z */
    drawAt(m,0,0,-1.5f,0);
    glPopMatrix(1);
}
/* personaje con las animaciones del jugador. kind: 0 noob, 1 policia, 2 criminal */
static void drawGuy(const Actor *a,int kind,int weapon){
    static const Mesh *const P[3][5]={{&noob_legl,&noob_legr,&noob_torso,&noob_arml,&noob_armr},
        {&cop_legl,&cop_legr,&cop_torso,&cop_arml,&cop_armr},{&crim_legl,&crim_legr,&crim_torso,&crim_arml,&crim_armr}};
    const Mesh *const *m=P[kind];
    float sw=a->walk>0?sinf(a->walk)*57:0, idle=sinf(frame/60.0f+a->x)*6, al=sw?sw:idle;
    glPushMatrix(); glTranslatef(U(a->x),U(a->y),U(a->z)); glRotatef(a->yaw,0,1,0);
    limb(m[0],2,-sw); limb(m[1],2,sw); drawMesh(m[2]); limb(m[3],3.5f,weapon==-2?-90:al);
    limb(m[4],3.5f,weapon==-2?-90:weapon<0?-al:-90);
    glPushMatrix(); glTranslatef(0,U(3.95f),0); drawMesh(kind==1?&cop_head:kind==2?&crim_head:&noob_head); drawMesh(&noob_face); glPopMatrix(1);
    if(kind) drawAt(kind==1?&m_hatcop:&m_hatcrim,0,3.95f,0,0);
    if(weapon==0){ glPushMatrix(); glTranslatef(U(-1.5f),U(3.7f),U(2.0f)); drawMesh(&gun_model); glPopMatrix(1); }
    if(weapon==1) drawBat(&m_batlo,0);
    glPopMatrix(1);
}
static void drawArrow(float tx,float tz){
    float a=atan2f(tx-pl.x,tz-pl.z)*180/M_PI;
    glPolyFmt(POLY_ALPHA(31)|POLY_CULL_NONE); glBindTexture(0,0);
    glPushMatrix(); glTranslatef(U(pl.x),U(pl.y+7.5f),U(pl.z)); glRotatef(a,0,1,0);
    glBegin(GL_TRIANGLES); glColor(RGB15(31,28,0));
    glVertex3v16(0,0,192); glVertex3v16(-96,0,64); glVertex3v16(96,0,64);
    glEnd();
    glBegin(GL_QUADS);
    glVertex3v16(-32,0,64); glVertex3v16(32,0,64); glVertex3v16(32,0,-64); glVertex3v16(-32,0,-64);
    glEnd(); glPopMatrix(1); glPolyFmt(POLY_ALPHA(31)|POLY_CULL_BACK);
}

/* ---------- un fotograma de pizza o prison ---------- */
static void worldFrame(u32 down,u32 held,touchPosition t){
    static int lx,ly,drag;
    if(popup){ popupTouch(down,t); if(scene!=PIZZA && scene!=PRISON) return; }
    else if((down&KEY_START) || (down&KEY_TOUCH && t.px<46 && t.py<45)){ popup=P_PAUSE; dirty=1; down=0; }
    if(!popup && (held&KEY_TOUCH) && t.py>45){
        if(drag){ camYaw-=(t.px-lx)*0.018f; camPitch+=(t.py-ly)*0.012f; }
        lx=t.px; ly=t.py; drag=1;
    } else drag=0;
    if(camPitch<-0.1f) camPitch=-0.1f;
    if(camPitch>1.2f) camPitch=1.2f;
    if(!popup){
        if(held&KEY_L) camYaw+=0.05f;
        if(held&KEY_R) camYaw-=0.05f;
        int used=(down&KEY_X)?vehicleToggle():0;
        moving=0;
        if(riding) vehicleDrive(held);
        else {
            float sy=sinf(camYaw), cy=cosf(camYaw), mx=0,mz=0;
            if(held&KEY_UP){ mx+=sy; mz+=cy; }
            if(held&KEY_DOWN){ mx-=sy; mz-=cy; }
            if(held&KEY_RIGHT){ mx-=cy; mz+=sy; }
            if(held&KEY_LEFT){ mx+=cy; mz-=sy; }
            float len=sqrtf(mx*mx+mz*mz); moving=len>0.1f;
            if(moving){
                mx*=SPEED/len; mz*=SPEED/len; wmove(&pl,mx,0,0.9f); wmove(&pl,0,mz,0.9f);
                pl.yaw=atan2f(mx,mz)*180/M_PI; pl.walk+=0.16f;
            }
            if(scene==PRISON) pl.yaw=camYaw*180/M_PI;
            if((held&(KEY_A|KEY_B)) && pl.ground) pl.vy=JUMP;
            wgrav(&pl);
        }
        if(scene==PIZZA) pizzaUpdate(down,t);
        else {
            if((down&KEY_TOUCH) && t.py<45 && t.px>=50 && t.px<156){ myWpn=t.px>=103; dirty=1; }
            prisonUpdate(held);
        }
        float cp=cosf(camPitch), sy=sinf(camYaw), cy=cosf(camYaw);
        if(shootCd) shootCd--;
        if(scene==PRISON && !riding && !used && (held&KEY_X) && !shootCd){ shootCd=20; attack(sy*cp,-sinf(camPitch),cy*cp); }
    }
    if(noise>=0 && --noiseT<=0){ soundKill(noise); noise=-1; }
    if(dirty) worldHud();

    float cp=cosf(camPitch), sy=sinf(camYaw), cy=cosf(camYaw), fx=sy*cp, fy=-sinf(camPitch), fz=cy*cp;
    float tx=pl.x, ty=pl.y+5.0f, tz=pl.z, dist=riding?(scene==PRISON?26:20):15;
    if(scene==PRISON && !riding){ tx-=cy*2.5f; tz+=sy*2.5f; dist=13; }
    dist=camDist(tx,ty,tz,fx,fy,fz,dist);
    ex=tx-fx*dist; ey=ty-fy*dist; ez=tz-fz*dist;
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(65,256.0f/192.0f,0.03f,4.0f);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    gluLookAt(U(ex),U(ey),U(ez), U(ex+fx*20),U(ey+fy*20),U(ez+fz*20), 0,1,0);

    if(!popup){ animatePlayer(); updateBullets(); }
    int kind=scene==PRISON?team+1:0;
    if(!riding){
        glPushMatrix();
        if(scene==PIZZA) drawNoob(pl.x,pl.y,pl.z,pl.yaw,pp,0);
        else {
            Actor me=pl; me.walk=moving?pl.walk:0;
            drawGuy(&me,kind,myWpn==0?0:-1);
            if(myWpn==1){                          /* bate, con golpe */
                if(swingT>0) swingT--;
                glPushMatrix(); glTranslatef(U(pl.x),U(pl.y),U(pl.z)); glRotatef(pl.yaw,0,1,0);
                drawBat(&m_bat,swingT); glPopMatrix(1);
            }
        }
        glPopMatrix(1);
    } else {                                       /* sentado en el vehiculo */
        glPushMatrix(); glTranslatef(0,U(scene==PIZZA?0.6f:-0.8f),0);
        Pose sit={-60,-60,-90,-90}; drawNoob(pl.x,pl.y,pl.z,pl.yaw,sit,0); glPopMatrix(1);
    }
    if(veh.alive && dist2(pl.x,pl.z,veh.x,veh.z)<8000) drawAt(scene==PIZZA?&m_moto:&m_car,veh.x,veh.y,veh.z,veh.yaw);
    if(scene==PIZZA){
        for(int i=0;i<MAXC;i++) if(cust[i].alive){
            drawGuy(&cust[i],0,-1);
            if(!leaving[i]) bubble(order[i],cust[i].x,cust[i].y+5.5f,cust[i].z);
        }
        for(int k=0;k<4;k++) drawFood(k,CASHX-5+k*3.3f,3.2f,CASHZ+6);   /* en el mostrador */
        if(ovenFull) drawFood(2,OVENX,5.5f,OVENZ);
        if(job==1) drawArrow(OVENX,OVENZ);
        if(job==2 && !waitT){
            int h=hand>=0?hand:nextHouse();
            if(h>=0){
                float hx=p_house[h][0], hz=p_house[h][1];
                drawArrow(hx,hz); bubble(horder[h],hx,8,hz);
                if(hand>=0){   /* sale de la puerta, recibe el pedido y regresa */
                    float k=handT>180?(270-handT)/90.0f:handT<90?handT/90.0f:1;
                    Actor c={0}; c.x=doorX+(getX-doorX)*k; c.z=doorZ+(getZ-doorZ)*k;
                    c.walk=(handT>180||handT<90)?frame*0.18f:0;
                    float tx=handT<90?doorX:pl.x, tz=handT<90?doorZ:pl.z;
                    if(handT>180){ tx=getX; tz=getZ; }
                    c.yaw=atan2f(tx-c.x,tz-c.z)*180/M_PI;
                    int has=handT<135;
                    drawGuy(&c,0,(has||handT<165)?-2:-1);
                    float a=c.yaw*M_PI/180;
                    if(has) drawFood(horder[hand],c.x+sinf(a)*2.2f,c.y+3.3f,c.z+cosf(a)*2.2f);
                }
            }
        }
    } else {
        for(int i=0;i<MAXN;i++) if(npc[i].alive){
            float dx=npc[i].x-ex, dz=npc[i].z-ez;
            if(dx*dx+dz*dz<100*100 && dx*sy+dz*cy>0) drawGuy(&npc[i],i/5+1,wpn[i]);
        }
        slab(PADX,0,PADZ,7,0.2f,7,RGB15(4,10,31));           /* placa de la patrulla */
    }
    drawBullets(sy,cy);
    drawWorld(sy,cy);
    if(scene==PRISON){                                       /* mira */
        static int shown=-1; int want=!popup&&!riding&&myWpn==0;
        if(shown!=want){
            shown=want; u16 *g=bgGetGfxPtr(bgMain); const u16 *c=(const u16*)crosshair_bin;
            for(int y=0;y<CROSS_H;y++) for(int x=0;x<CROSS_W;x++)
                g[(96-CROSS_H/2+y)*256+128-CROSS_W/2+x]=want&&(c[y*CROSS_W+x]&0x8000)?c[y*CROSS_W+x]:0;
        }
        if(popup) shown=-1;
    }
}
static void worldStart(void){
    popup=P_PICK; riding=0; vspeed=0; veh.alive=0; camPitch=0.35f; camYaw=scene==PIZZA?(float)M_PI:(float)M_PI/2;
    pl.vy=0; pl.hp=100;
    if(scene==PIZZA) pizzaStart(); else { team=0; prisonStart(); }
    pl.yaw=camYaw*180/M_PI; dirty=1;
}
