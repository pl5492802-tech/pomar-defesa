// POMAR DEFESA - tower defense original para Xbox 360 (versao xsdk)
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>

#include "video.h"
#include "xsdk/kernel.h"

using std::min;
using std::max;
typedef uint32_t DWORD;
typedef uint16_t WORD;

// ---------- Desenho 2D ----------
static void P(float x,float y,DWORD c){ Vert(0,x,y,0,0,c); }
static void Tri(float ax,float ay,float bx,float by,float cx,float cy,DWORD c){ P(ax,ay,c);P(bx,by,c);P(cx,cy,c); }
static void Box(float x,float y,float w,float h,DWORD c){ Tri(x,y,x+w,y,x,y+h,c); Tri(x+w,y,x+w,y+h,x,y+h,c); }
static void Circ(float x,float y,float r,DWORD c){ for(int i=0;i<16;i++){ float a=i*.3927f,b=a+.3927f; Tri(x,y,x+cosf(a)*r,y+sinf(a)*r,x+cosf(b)*r,y+sinf(b)*r,c);} }
static void Ring(float x,float y,float r,DWORD c){ for(int i=0;i<32;i++){ float a=i*.19635f; Box(x+cosf(a)*r-2,y+sinf(a)*r-2,4,4,c);} }
static void Line(float ax,float ay,float bx,float by,float w,DWORD c){ float dx=bx-ax,dy=by-ay,l=sqrtf(dx*dx+dy*dy)+.001f,px=-dy/l*w/2,py=dx/l*w/2; Tri(ax+px,ay+py,bx+px,by+py,ax-px,ay-py,c); Tri(bx+px,by+py,bx-px,by-py,ax-px,ay-py,c); }

// ---------- Dados ----------
struct TType { const char* name; int cost; float range, cd; int dmg, pierce; DWORD col; };
static const TType TT[6]={
 {"ESTILINGUE",200,150,.70f,1,2,0xffc08040},
 {"CATAVENTO",350,100,1.1f,1,8,0xffe060c0},
 {"CANH\303O",500,160,1.5f,2,12,0xff505860},
 {"GELO",400,110,2.0f,0,20,0xff80e0ff},
 {"LASER",900,210,.45f,2,1,0xffff4040},
 {"BANANEIRA",800,60,0,0,0,0xffffe040}};
struct Tower { bool on; int type; float x,y,cd,aim,flash; int up[3],mode,spent,kills,tiros; };
struct Enemy { bool on; float s,x,y,hp,slow,stun; bool armor,camo,boss; int kind,lvl; float cd,flashBoss; }; // kind: 0 comum,1 rapido,2 resistente,3 voador,4 chefe
struct Shot  { bool on; float x,y,vx,vy,life; int dmg,pierce,owner; bool splash,pop; int last; float raio,atordoa; bool mina; int alvo1; float idade,dur; };
struct Po { float x,y,t; }; static Po po[48]; static int npo;
#define NT 60
#define NE 400
#define NS 300
static Tower tw[NT]; static Enemy en[NE]; static Shot sh[NS];
static const float MAPS[2][10][2]={
 {{-30,164},{248,164},{248,525},{432,525},{432,246},{558,246},{558,647},{749,647},{749,102},{900,102}}, // segue o mapa.png
 {{-30,360},{150,360},{150,110},{820,110},{820,610},{320,610},{320,300},{620,300},{620,460},{1030,460}}};
static int map,diff=1,money,lives,wave,sel,pick=-1,state,left,speed=1,spawned;
static float curX=500,curY=360,spawnT,cdMeteor,cdFreeze,fx;

static void PathPos(float s,float& x,float& y,bool& end){
  for(int i=0;i<9;i++){ const float*a=MAPS[map][i],*b=MAPS[map][i+1]; float l=fabsf(b[0]-a[0])+fabsf(b[1]-a[1]);
    if(s<=l){ x=a[0]+(b[0]-a[0])*s/l; y=a[1]+(b[1]-a[1])*s/l; end=false; return; } s-=l; }
  end=true;
}
static bool OnPath(float x,float y){
  for(int i=0;i<9;i++){ const float*a=MAPS[map][i],*b=MAPS[map][i+1];
    float x0=min(a[0],b[0]),x1=max(a[0],b[0]),y0=min(a[1],b[1]),y1=max(a[1],b[1]);
    float dx=x-max(x0,min(x,x1)),dy=y-max(y0,min(y,y1)); if(dx*dx+dy*dy<48*48)return true; }
  return false;
}

static bool ondaViva=false;
static void Reset(){ ondaViva=false; memset(po,0,sizeof(po)); memset(tw,0,sizeof(tw)); memset(en,0,sizeof(en)); memset(sh,0,sizeof(sh)); memset(po,0,sizeof(po));
  money=diff==0?900:diff==1?650:500; lives=diff==0?200:diff==1?100:40; wave=0; left=0; pick=-1; cdMeteor=cdFreeze=0; speed=1; }

// colisao: meia largura do corpo por tipo e nivel
static float Corpo(const Enemy&e){
  static const float R[5][3]={{19,25,32},{15,21,27},{22,29,37},{15,19,24},{30,40,50}};
  return R[e.kind][e.lvl];
}
// quem chega com a entrada cheia espera na fila, fora da tela
// ---------- Saves (pasta game:\save) ----------
#define PASTA    "game:\\save"
#define ARQ_JOGO "game:\\save\\progresso.dat"
#define ARQ_TMP  "game:\\save\\progresso.tmp"
#define ARQ_REC  "game:\\save\\recordes.dat"
struct Save { uint32_t magica,tamanho; int map,diff,money,lives,wave; Tower torres[NT]; };
static const uint32_t MAGICA=0x504F4D31;   // "POM1"
static int recorde[2][3];                  // maior onda por mapa e dificuldade
static Save guardado; static bool temSave=false;
static bool LerSave(const char* arq){
  FILE* f=fopen(arq,"rb"); if(!f)return false;
  bool ok=fread(&guardado,1,sizeof(guardado),f)==sizeof(guardado); fclose(f);
  ok=ok&&guardado.magica==MAGICA&&guardado.tamanho==sizeof(Save)&&guardado.map>=0&&guardado.map<2&&guardado.diff>=0&&guardado.diff<3&&guardado.wave>=0&&guardado.wave<50;
  for(int i=0;ok&&i<NT;i++){ const Tower&t=guardado.torres[i]; if(t.on&&(t.type<0||t.type>5||t.mode<0||t.mode>3))ok=false;
    for(int k=0;ok&&t.on&&k<3;k++) if(t.up[k]<0||t.up[k]>4)ok=false; }
  return ok;
}
static void AbrirSaves(){
  mkdir(PASTA,0777);                       // se ja existe, nao faz nada
  temSave=LerSave(ARQ_JOGO)||LerSave(ARQ_TMP);
  FILE* f=fopen(ARQ_REC,"rb"); if(f){ if(fread(recorde,1,sizeof(recorde),f)!=sizeof(recorde))memset(recorde,0,sizeof(recorde)); fclose(f); }
}
static void Salvar(){
  memset(&guardado,0,sizeof(guardado));
  guardado.magica=MAGICA; guardado.tamanho=sizeof(Save); guardado.map=map; guardado.diff=diff;
  guardado.money=money; guardado.lives=lives; guardado.wave=wave; memcpy(guardado.torres,tw,sizeof(tw));
  FILE* f=fopen(ARQ_TMP,"wb"); if(!f)return;    // grava de lado para nao estragar o save bom
  bool ok=fwrite(&guardado,1,sizeof(guardado),f)==sizeof(guardado); ok=fclose(f)==0&&ok; if(!ok)return;
  unlink(ARQ_JOGO); rename(ARQ_TMP,ARQ_JOGO); temSave=true;
}
static void ApagarSave(){ unlink(ARQ_JOGO); unlink(ARQ_TMP); temSave=false; }
static void Recorde(){
  if(wave<=recorde[map][diff])return;
  recorde[map][diff]=wave; FILE* f=fopen(ARQ_REC,"wb"); if(f){ fwrite(recorde,1,sizeof(recorde),f); fclose(f); }
}
static void Continuar(){
  if(!temSave||(!LerSave(ARQ_JOGO)&&!LerSave(ARQ_TMP)))return;
  map=guardado.map; diff=guardado.diff; Reset();
  money=guardado.money; lives=guardado.lives; wave=guardado.wave; memcpy(tw,guardado.torres,sizeof(tw));
  for(int i=0;i<NT;i++){ tw[i].cd=0; tw[i].flash=0; }
  state=1;
}

static void Spawn(float s,float hp,bool armor,bool camo,bool boss,int kind=0,int lvl=0){
  for(int i=0;i<NE;i++) if(!en[i].on){ Enemy e={true,s,-99,-99,hp,0,0,armor,camo,boss,kind,lvl,6};
      if(s==0) for(int j=0;j<NE;j++) if(en[j].on&&(en[j].kind==3)==(kind==3)) e.s=min(e.s,en[j].s-(Corpo(e)+Corpo(en[j]))*.85f);
      en[i]=e; return; }
}
static void Hit(int i,int dmg,bool pop,int owner){
  Enemy&e=en[i]; if(!e.on)return; if(e.armor&&!pop)return;
  float d=min((float)dmg,e.hp); e.hp-=dmg; if(!e.boss) money+=(int)d;
  if(e.hp<=0){ e.on=false; if(owner>=0)tw[owner].kills++;
    if(e.boss){ money+=250; for(int k=0;k<6;k++) Spawn(max(0.f,e.s-k*25),6,false,false,false,0,2); } }
}

// ---------- Torres ----------
static float Range(const Tower&t){ return TT[t.type].range*(1+.18f*t.up[1]); }
static bool Sees(const Tower&t,const Enemy&e){ if(e.kind==3&&(t.type==3||(t.type==2&&t.up[1]<2)))return false; return !e.camo||t.up[1]>=2||t.type==4; }
static int Target(const Tower&t){
  int best=-1; float bv=-1e9f,r=Range(t);
  for(int i=0;i<NE;i++){ Enemy&e=en[i]; if(!e.on||e.s<0||!Sees(t,e))continue; float dx=e.x-t.x,dy=e.y-t.y,d=dx*dx+dy*dy; if(d>r*r)continue;
    float v=t.mode==0?e.s:t.mode==1?-e.s:t.mode==2?e.hp*10000+e.s:-d; if(v>bv){bv=v;best=i;} }
  return best;
}
static void Canhao(int n,int alvo){
  Tower&t=tw[n]; int a=t.up[0],b=t.up[1],c=t.up[2]; // cerco, rapida, estilhacos
  static const int DANO[5]={2,4,6,10,27}; static const float CAD[5]={1,.75f,.65f,.45f,.15f};
  t.cd=1.5f*CAD[b]; t.aim=atan2f(en[alvo].y-t.y,en[alvo].x-t.x); t.flash=.1f; t.tiros++;
  float raio=70.f+c*15+(a==4?40:0), atordoa=a==4?.6f:a==3?.3f:0;
  int q=c==4?5:(b==3?2:1);
  for(int j=0;j<q;j++){ float g=t.aim+(j-(q-1)*.5f)*.14f;
    for(int i=0;i<NS;i++) if(!sh[i].on){ Shot s={true,t.x,t.y,cosf(g)*620,sinf(g)*620,Range(t)/620+.05f,DANO[a],12+a*2+c*6,n,true,true,-1,raio,atordoa,false}; sh[i]=s; break; } }
  if(c>=2&&t.tiros%4==0) // mina deixada na estrada, onde o alvo esta
    for(int i=0;i<NS;i++) if(!sh[i].on){ Shot s={true,en[alvo].x,en[alvo].y,0,0,15,DANO[a]+c*2,12+c*6,n,true,true,-1,raio,atordoa,true}; sh[i]=s; break; }
}
static const float VPEDRA=480;
// estilingue: pesada (up0), tiro rapido (up1), estilhacar (up2)
static void Estilingue(int n,int alvo){
  Tower&t=tw[n]; int a=t.up[0],b=t.up[1],c=t.up[2];
  static const int DANO[5]={1,2,3,7,20}; static const float CAD[5]={1,.65f,.55f,.50f,.14f};
  t.cd=.70f*CAD[b]; t.aim=atan2f(en[alvo].y-t.y,en[alvo].x-t.x); t.flash=.1f; t.tiros++;
  bool quebra=a>=2||c>=2;                  // ferro e explosivos furam armadura
  bool area=a>=3||c>=2;
  float raio=40.f+c*10+(a==4?40:0), atordoa=a==4?.6f:a==3?.2f:0;
  int q=b>=3?3:1; if(c==1||c==3)q+=2; if(c==4)q+=5;
  int furos=area?6+c*4+a*2:2+a*2+c;
  float dx=en[alvo].x-t.x,dy=en[alvo].y-t.y,voo=sqrtf(dx*dx+dy*dy)/VPEDRA;
  for(int j=0;j<q;j++){ float g=t.aim+(j-(q-1)*.5f)*.13f;
    for(int i=0;i<NS;i++) if(!sh[i].on){ Shot s={true,t.x,t.y,cosf(g)*VPEDRA,sinf(g)*VPEDRA,Range(t)/VPEDRA+.15f,DANO[a],furos,n,area,quebra,-1,raio,atordoa,false};
      s.alvo1=j==q/2?alvo+1:0; s.dur=voo+.01f; sh[i]=s; break; } }
  if(c>=3&&t.tiros%4==0) // estrepes (e brasas) deixados na estrada
    for(int i=0;i<NS;i++) if(!sh[i].on){ Shot s={true,en[alvo].x,en[alvo].y,0,0,12,DANO[a]+c-2,6+c*3,n,true,true,-1,40.f+c*8,0,true}; sh[i]=s; break; }
}
static void Fire(int n){
  Tower&t=tw[n]; const TType&T=TT[t.type]; int k=Target(t); if(k<0||t.type==5)return;
  if(t.type==0){ Estilingue(n,k); return; }
  if(t.type==2){ Canhao(n,k); return; }
  int dmg=T.dmg+t.up[0]*(t.type==4?3:1), pierce=T.pierce+t.up[0]*2;
  t.cd=T.cd*(1-.2f*t.up[2]); t.aim=atan2f(en[k].y-t.y,en[k].x-t.x); t.flash=.1f;
  if(t.type==3){ float r=Range(t); int c=pierce; for(int i=0;i<NE&&c>0;i++){ Enemy&e=en[i]; float dx=e.x-t.x,dy=e.y-t.y;
      if(e.on&&Sees(t,e)&&dx*dx+dy*dy<r*r){ e.slow=1.2f+t.up[0]*.5f; if(e.boss)e.slow*=.3f; if(t.up[0])Hit(i,t.up[0],false,n); c--; } } return; }
  if(t.type==4){ Hit(k,dmg,true,n); return; }
  int count=t.type==1?8+(t.up[2]==3?8:0):1;
  for(int j=0;j<count;j++){ float a=t.aim+j*6.2832f/count;
    for(int i=0;i<NS;i++) if(!sh[i].on){ Shot s={true,t.x,t.y,cosf(a)*620,sinf(a)*620,Range(t)/620+.05f,dmg,pierce,n,t.type==2,t.type==2,-1}; sh[i]=s; break; } }
}

// ---------- Ondas ----------
static void StartWave(){ if(left>0)return; wave++; left=10+wave*3; spawned=0; spawnT=0; }
// ate onde o inimigo i pode andar sem entrar em quem vai na frente (voadores so esbarram em voadores)
static float Limite(int i){
  const Enemy&e=en[i]; float lim=1e9f;
  for(int j=0;j<NE;j++){ const Enemy&o=en[j]; if(j==i||!o.on||(o.kind==3)!=(e.kind==3))continue;
    if(o.s>e.s||(o.s==e.s&&j<i)) lim=min(lim,o.s-(Corpo(e)+Corpo(o))*.85f); }
  return lim;
}
static void Update(float dt){
  if(left>0&&(spawnT-=dt)<=0){
    static const float HPK[4][3]={{1,3,6},{1,2,4},{5,12,24},{3,6,12}};
    int lvl=wave<12?0:wave<28?1:2; if(lvl<2&&spawned%6==5&&wave>5)lvl++;
    int kind=0; if(wave>=3&&spawned%4==1)kind=1; if(wave>=5&&spawned%5==3)kind=2; if(wave>=7&&spawned%6==4)kind=3;
    float hp=HPK[kind][lvl]+(wave>25?(wave-25)/2:0);
    if(wave%10==0&&left==1) Spawn(0,(float)(wave*wave*(diff+1)*2),false,false,true,4,wave<30?0:wave<50?1:2);
    else Spawn(0,hp,kind==2&&wave>=14&&spawned%2==0,wave>=8&&spawned%9==4,false,kind,lvl);
    spawned++; left--; spawnT=max(.12f,.75f-wave*.014f);
  }
  bool alive=left>0;
  for(int i=0;i<NE;i++){ Enemy&e=en[i]; if(!e.on)continue; alive=true;
    static const float VK[5]={80,150,48,75,35};
    float v=VK[e.kind]+e.lvl*6+diff*8;
    if(e.boss&&(e.cd-=dt)<=0){ e.cd=9.f-e.lvl*2; // ataque especial: atordoa torres proximas
      for(int t=0;t<NT;t++){ float dx=tw[t].x-e.x,dy=tw[t].y-e.y; if(tw[t].on&&dx*dx+dy*dy<200*200)tw[t].cd=2.f+e.lvl; } e.flashBoss=.4f; }
    if(e.flashBoss>0)e.flashBoss-=dt;
    if(e.stun>0){e.stun-=dt;v=0;} if(e.slow>0){e.slow-=dt;v*=.45f;}
    e.s=max(e.s,min(e.s+v*dt,Limite(i))); bool end; PathPos(e.s,e.x,e.y,end);
    if(end){ e.on=false; lives-=e.boss?100:(int)ceilf(e.hp); } }
  for(int i=0;i<NT;i++) if(tw[i].on){ if(tw[i].flash>0)tw[i].flash-=dt; if((tw[i].cd-=dt)<=0)Fire(i); }
  for(int i=0;i<48;i++) if(po[i].t>0)po[i].t-=dt;
  for(int i=0;i<NS;i++){ Shot&s=sh[i]; if(!s.on)continue; s.idade+=dt;
    if(s.alvo1){ const Enemy&a=en[s.alvo1-1]; float dx=a.x-s.x,dy=a.y-s.y,d=sqrtf(dx*dx+dy*dy);
      if(!a.on||s.last==s.alvo1-1||d>250)s.alvo1=0; else if(d>1){ s.vx=dx/d*VPEDRA; s.vy=dy/d*VPEDRA; } }
    s.x+=s.vx*dt; s.y+=s.vy*dt; if((s.life-=dt)<=0){s.on=false;continue;}
    for(int k=0;k<NE;k++){ Enemy&e=en[k]; if(!e.on||k==s.last||!Sees(tw[s.owner],e))continue; float dx=e.x-s.x,dy=e.y-s.y,r=e.boss?40.f:18.f;
      if(dx*dx+dy*dy>r*r)continue;
      if(tw[s.owner].type==0){ Po n={s.x,s.y,.25f}; po[npo++%48]=n; }
      if(s.splash){ int c=s.pierce; for(int j=0;j<NE&&c>0;j++){ float ax=en[j].x-s.x,ay=en[j].y-s.y; if(en[j].on&&ax*ax+ay*ay<s.raio*s.raio&&Sees(tw[s.owner],en[j])){ if(s.atordoa>0)en[j].stun=en[j].boss?.1f:s.atordoa; Hit(j,s.dmg,true,s.owner);c--;} } s.on=false; }
      else { Hit(k,s.dmg,s.pop,s.owner); s.last=k; if(--s.pierce<=0||e.armor)s.on=false; }
      break; } }
  if(cdMeteor>0)cdMeteor-=dt; if(cdFreeze>0)cdFreeze-=dt; if(fx>0)fx-=dt;
  if(lives<=0){ lives=0; state=3; Recorde(); ApagarSave(); return; }
  if(ondaViva&&!alive){ money+=100+wave; for(int i=0;i<NT;i++) if(tw[i].on&&tw[i].type==5) money+=80+tw[i].up[0]*60+tw[i].up[1]*30+tw[i].up[2]*40;
    if(wave>=50)state=4;
    Recorde(); if(state==4)ApagarSave(); else if(state!=3)Salvar(); }
  ondaViva=alive;
}

// ---------- Controle ----------
static float Snap(float v){ return floorf(v/40)*40+20; }
static bool Livre(float x,float y){
  if(x<20||x>980||y<20||y>700||OnPath(x,y))return false;
  for(int i=0;i<NT;i++) if(tw[i].on&&fabsf(tw[i].x-x)<38&&fabsf(tw[i].y-y)<38)return false;
  return true;
}
static int Near(){ for(int i=0;i<NT;i++) if(tw[i].on){ float dx=tw[i].x-curX,dy=tw[i].y-curY; if(dx*dx+dy*dy<30*30)return i; } return -1; }
static int UpCost(const Tower&t,int p){ return TT[t.type].cost*(t.up[p]+1)*(t.up[p]+1)/2; }
static bool CanUp(const Tower&t,int p){ if(t.up[p]>=((t.type==0||t.type==2)?4:3))return false; if(t.up[p]==2) for(int i=0;i<3;i++) if(t.up[i]>=3)return false; return true; }
static void Input(float dt){
  static WORD old=0; static bool oldRT=false; INPUT_STATE x; memset(&x,0,sizeof(x)); if(XamInputGetState(0,0,&x)!=0) memset(&x,0,sizeof(x));
  WORD b=x.gamepad.buttons, p=b&~old; old=b; bool rt=x.gamepad.right_trigger>100, prt=rt&&!oldRT; oldRT=rt;
  if(state==0){ if(p&(INPUT_GAMEPAD_DPAD_LEFT|INPUT_GAMEPAD_DPAD_RIGHT))map^=1;
    if(p&INPUT_GAMEPAD_DPAD_UP)diff=(diff+1)%3; if(p&INPUT_GAMEPAD_DPAD_DOWN)diff=(diff+2)%3;
    if(p&INPUT_GAMEPAD_X)Continuar(); else if(p&(INPUT_GAMEPAD_A|INPUT_GAMEPAD_START)){Reset();state=1;} return; }
  if(state>=3){ if(p&INPUT_GAMEPAD_START)state=0; return; }
  if(p&INPUT_GAMEPAD_BACK)state=state==1?2:1;
  if(state==2){ if(p&INPUT_GAMEPAD_Y)state=0; return; }   // Y na pausa: volta ao lobby
  float lx=x.gamepad.thumb_lx/32767.f, ly=x.gamepad.thumb_ly/32767.f;
  if(fabsf(lx)>.2f)curX+=lx*520*dt; if(fabsf(ly)>.2f)curY-=ly*520*dt;
  curX=max(20.f,min(curX,980.f)); curY=max(20.f,min(curY,700.f));
  if(p&INPUT_GAMEPAD_X)sel=(sel+1)%6;
  if(p&INPUT_GAMEPAD_B)pick=-1;
  if(prt)speed=speed%3+1;
  if(p&INPUT_GAMEPAD_START)StartWave();
  if(p&INPUT_GAMEPAD_A){ int n=Near();
    if(n>=0)pick=n; else if(Livre(Snap(curX),Snap(curY))&&money>=TT[sel].cost)
      for(int i=0;i<NT;i++) if(!tw[i].on){ memset(&tw[i],0,sizeof(Tower)); tw[i].on=true; tw[i].type=sel; tw[i].x=Snap(curX); tw[i].y=Snap(curY); tw[i].spent=TT[sel].cost; money-=TT[sel].cost; pick=i; break; } }
  if(pick>=0){ Tower&t=tw[pick];
    static const WORD D[3]={INPUT_GAMEPAD_DPAD_LEFT,INPUT_GAMEPAD_DPAD_UP,INPUT_GAMEPAD_DPAD_RIGHT};
    for(int k=0;k<3;k++) if((p&D[k])&&CanUp(t,k)&&money>=UpCost(t,k)){ int c=UpCost(t,k); money-=c; t.spent+=c; t.up[k]++; }
    if(p&INPUT_GAMEPAD_DPAD_DOWN)t.mode=(t.mode+1)%4;
    if(p&INPUT_GAMEPAD_Y){ money+=t.spent*7/10; t.on=false; for(int i=0;i<NS;i++) if(sh[i].owner==pick)sh[i].on=false; pick=-1; } }
  if(left==0&&!ondaViva&&wave>0&&(p&(INPUT_GAMEPAD_A|INPUT_GAMEPAD_Y|INPUT_GAMEPAD_DPAD_LEFT|INPUT_GAMEPAD_DPAD_UP|INPUT_GAMEPAD_DPAD_RIGHT|INPUT_GAMEPAD_DPAD_DOWN)))Salvar();
  if((p&INPUT_GAMEPAD_LEFT_SHOULDER)&&cdMeteor<=0){ cdMeteor=45; fx=.3f; for(int i=0;i<NE;i++) if(en[i].on)Hit(i,4+wave/3,true,-1); }
  if((p&INPUT_GAMEPAD_RIGHT_SHOULDER)&&cdFreeze<=0){ cdFreeze=30; for(int i=0;i<NE;i++) if(en[i].on)en[i].stun=en[i].boss?1.f:4.f; }
}

// ---------- Mapa PNG animado ----------
// imagem na tela; "d" desloca apenas o topo
static void Img(const Tex* t,float x,float y,float w,float h,float u0,float v0,float u1,float v1,DWORD c=0xffffffff,float d=0){
  Vert(t,x+d,y,u0,v0,c); Vert(t,x+w+d,y,u1,v0,c); Vert(t,x,y+h,u0,v1,c);
  Vert(t,x+w+d,y,u1,v0,c); Vert(t,x+w,y+h,u1,v1,c); Vert(t,x,y+h,u0,v1,c);
}
static DWORD Cor(float r,float g,float b,float a){ return (DWORD)(a*255)<<24|(DWORD)(r*255)<<16|(DWORD)(g*255)<<8|(DWORD)(b*255); }
static Tex *texMapa,*texMon,*texCan,*texEst,*texPanda,*texPedra,*texTipo[5],*texTorre[6],*texHud,*texFonte;
static float tempo;
static const short PL[][4]={{207,61,28,23},{354,57,39,30},{480,24,29,23},{677,28,52,30},{751,46,31,32},{21,246,28,26},{140,249,28,23},{164,265,24,25},{89,338,26,21},{151,461,32,35},{177,409,23,23},{367,236,24,28},{323,340,23,22},{307,458,24,30},{500,351,29,33},{605,175,26,29},{458,177,28,23},{532,137,20,19},{543,77,23,21},{673,258,24,28},{832,270,39,33},{927,315,49,36},{932,269,23,28},{874,182,27,21},{901,367,27,21},{830,411,26,22},{904,485,20,28},{811,562,20,28},{647,555,37,36},{926,601,23,28},{828,701,37,32},{429,615,26,29},{490,495,18,19},{416,685,24,21},{322,673,31,23},{250,701,23,30},{203,718,49,35},{498,718,29,32},{79,564,20,25},{203,718,39,28},{934,56,71,63},{974,193,65,61},{983,418,61,61},{979,548,55,63},{18,562,57,63},{44,657,68,52},{7,312,61,63},{55,33,58,49}};
static void Quad(float x,float y,float w,float h,float d){
  Img(texMapa,x,y,w,h,x/1000,y/720,(x+w)/1000,(y+h)/720,0xffffffff,d);
}
static void DrawMapa(){
  Quad(0,0,1000,720,0);
  for(int i=0;i<sizeof(PL)/sizeof(PL[0]);i++){
    float w=PL[i][2],h=PL[i][3]; // vento em rajadas; objetos grandes balancam mais devagar
    float vento=.6f+.4f*sinf(tempo*.7f-PL[i][0]*.008f);
    float d=sinf(tempo*(w>50?1.4f:2.8f)+PL[i][0]*.03f+PL[i][1]*.05f)*(w>50?2.5f:4.f)*vento;
    Quad(PL[i][0]-w/2,PL[i][1]-h,w,h,d); }
}
// folhas ao vento e borboletas
static void DrawVida(){
  for(int i=0;i<14;i++){ float x=fmodf(i*173+tempo*(30+i*3),1000.f),y=fmodf(i*97+tempo*14,720.f)+sinf(tempo*2+i)*12;
    float a=tempo*3+i; Tri(x,y,x+cosf(a)*8,y+sinf(a)*8,x-sinf(a)*4,y+cosf(a)*4,i&1?0xff8bc34a:0xffc8a040); }
  for(int i=0;i<4;i++){ float x=150+i*230+sinf(tempo*.5f+i*2)*90,y=200+(i%2)*330+sinf(tempo*.9f+i)*60,w=2+fabsf(sinf(tempo*12+i))*6;
    DWORD c=i&1?0xffffe060:0xffffffff; Tri(x,y,x-w,y-5,x-w,y+4,c); Tri(x,y,x+w,y-5,x+w,y+4,c); }
}

// ---------- Monstros ----------
// folha propria de um monstro: mon_<nome>.png, 4 quadros x 3 niveis, celulas de 160x120, pes na linha 116
static void DrawAndando(const Enemy&e,int n){
  static const float ALT[5][3]={{30,40,52},{36,46,60},{42,54,68},{36,46,58},{58,78,98}};   // altura na tela
  bool voa=e.kind==3, gelo=e.slow>0||e.stun>0;
  // quem anda da o passo conforme o caminho; a vespa bate as asas o tempo todo
  int q= voa ? (e.stun>0?0:((int)(tempo*16)+n)&3) : ((int)(e.s/(e.kind==4?14:10)))&3;
  float nx,ny; bool end; PathPos(e.s+4,nx,ny,end);
  float u0=q*.25f,u1=u0+.25f,v0=e.lvl/3.f,v1=(e.lvl+1)/3.f;
  if(!end&&nx<e.x-1){ float t=u0;u0=u1;u1=t; }
  float pe=e.y+ALT[e.kind][e.lvl]/2;
  if(voa){ Flush(); Box(e.x-10,pe-2,20,5,0x40000000); pe-=10+sinf(tempo*5+n)*3; }
  Img(texTipo[e.kind],e.x-80,pe-116,160,120,u0,v0,u1,v1,Cor(gelo?.6f:1,gelo?.9f:1,1,e.camo?.45f:1));
}
static void DrawMonstros(){
  for(int i=0;i<NE;i++){ Enemy&e=en[i]; if(!e.on)continue;
    if(texTipo[e.kind]){ DrawAndando(e,i); continue; }
    if(!texMon)continue;
    float esc=.45f, pulo=sinf(tempo*(e.kind==1?14.f:7.f)+i);
    float w=288*esc*(1-pulo*.04f),h=192*esc*(1+pulo*.06f);
    static const short ALT[15]={64,95,115,60,83,104,78,112,135,56,78,111,118,151,183}; // altura visivel de cada sprite
    // o centro do corpo fica sobre a linha invisivel no meio da estrada
    float x0=e.x-w/2,y0=e.y+ALT[e.kind*3+e.lvl]*esc/2-h-(e.kind==3?pulo*3:0);
    bool gelo=e.slow>0||e.stun>0;
    DWORD tinta=Cor(gelo?.6f:1,gelo?.9f:1,1,e.camo?.45f:1);
    float nx,ny; bool end; PathPos(e.s+4,nx,ny,end);
    float u0=(e.kind==4?12+e.lvl:e.kind*3+e.lvl)%3/3.f,u1=u0+1/3.f,v0=e.kind/5.f,v1=v0+.2f;
    if(!end&&nx<e.x-1){ float t=u0;u0=u1;u1=t; }
    Img(texMon,x0,y0,w,h,u0,v0,u1,v1,tinta); }
}

// ---------- Canhoes ----------
static const Tex* Arte(int tipo){ return tipo==0?texEst:tipo==2?texCan:0; }
// panda no estilingue base: panda.png tem 4x2 quadros de 360x240
static bool Panda(const Tower&t){ return t.type==0&&texPanda&&!t.up[0]&&!t.up[1]&&!t.up[2]; }
static void DrawPanda(const Tower&t){
  int q=0;                                  // sem ter atirado: pegando a pedra
  if(t.tiros>0){
    if(t.cd<=0)q=2;                         // carregado, esperando alvo
    else { float p=1-t.cd/.70f;             // .70 = intervalo de tiro do estilingue base
      if(p<0)q=7; else if(p<.12f)q=6; else if(p<.28f)q=7; else q=min(5,(int)((p-.28f)/.72f*6)); } }
  const float k=.34f; bool esq=cosf(t.aim)<0;
  float w=360*k,h=240*k,x0=t.x-(esq?360-160:160)*k,y0=t.y+24-215*k;
  float u0=(q%4)*.25f,u1=u0+.25f,v0=(q/4)*.5f,v1=v0+.5f; if(esq){ float x=u0;u0=u1;u1=x; }
  Img(texPanda,x0,y0,w,h,u0,v0,u1,v1);
}
static void DrawTorreArte(const Tower&t){
  int lin=0; for(int k=1;k<3;k++) if(t.up[k]>t.up[lin])lin=k;
  int col=min(3,t.up[lin]); if(col==0)lin=0;
  float u0=col*.25f,u1=u0+.25f,v0=lin/3.f,v1=(lin+1)/3.f;
  if((t.type==3||t.type==4)&&cosf(t.aim)<0){ float x=u0;u0=u1;u1=x; }   // vira o canhao para o alvo
  Img(texTorre[t.type],t.x-48,t.y+22-92,96,96,u0,v0,u1,v1);
}
static void DrawCanhoes(){
  for(int gy=20;gy<=700;gy+=40) for(int i=0;i<NT;i++){ Tower&t=tw[i]; if(!t.on||(int)t.y!=gy)continue;
    if(texTorre[t.type]){ DrawTorreArte(t); continue; }
    if(Panda(t)){ DrawPanda(t); continue; }
    if(!Arte(t.type))continue;
    int lin=0; for(int k=1;k<3;k++) if(t.up[k]>t.up[lin])lin=k;
    int col=t.up[lin]; if(col==0)lin=0;
    float w=t.type==0?96.f:264*.42f,h=t.type==0?72.f:176*.42f,x0=t.x-w/2-(t.flash>0?cosf(t.aim)*4:0),y0=t.y+24-h; // recuo do tiro
    float u0=col/5.f,u1=u0+.2f,v0=lin/3.f,v1=(lin+1)/3.f; if(cosf(t.aim)<0){ float x=u0;u0=u1;u1=x; }
    Img(Arte(t.type),x0,y0,w,h,u0,v0,u1,v1); }
}

// ---------- Painel ----------
static void Sprite(const Tex* t,float u0,float v0,float u1,float v1,float x,float y,float w,float h){
  if(t)Img(t,x,y,w,h,u0,v0,u1,v1);
}
static void Icone(int i,float x,float y,float t){ Sprite(texHud,i*.1f,0,(i+1)*.1f,1,x,y,t,t); }
static const unsigned char LARG[224]={7,9,10,17,14,20,17,6,9,9,10,17,8,8,8,7,14,14,14,14,14,14,14,14,14,14,8,8,17,17,17,11,20,15,15,15,16,14,14,16,17,7,7,15,13,20,17,17,14,17,15,14,14,16,15,22,15,14,14,9,7,9,17,10,10,13,14,12,14,13,9,14,14,7,7,13,7,21,14,14,14,14,10,12,9,14,13,18,13,13,12,14,7,14,17,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,9,14,14,13,14,7,10,10,20,11,13,17,0,20,10,10,17,9,9,10,15,13,8,10,9,11,13,20,20,20,11,15,15,15,15,15,15,21,15,14,14,14,14,7,7,7,7,17,17,17,17,17,17,17,17,17,16,16,16,16,14,15,14,13,13,13,13,13,13,21,12,13,13,13,13,7,7,7,7,14,14,14,14,14,14,14,17,14,14,14,14,14,13,14,13};
// fonte lisa (fonte.png), com sombra; os acentos usam codigos Latin-1
static void Text(float x,float y,float s,DWORD c,const char* t){
  if(!texFonte){ // sem fonte.png: usa a fonte bitmap do xsdk
    int esc=s<5?1:s<8?2:s<11?3:4;
    TextoBitmap((int)x+1,(int)y+1,esc,0xd0000000,t); TextoBitmap((int)x,(int)y,esc,c,t); return; }
  float e=(s<2.8f?2.8f:s)*5.f/(float)17;
  for(int passo=0;passo<2;passo++){
    DWORD cor=passo==0?0xd8000000:(c|0xff000000);
    float px=x+(passo?0:2),py=y+(passo?0:2)-7*e;
    for(const unsigned char*p=(const unsigned char*)t;*p;p++){ int i=*p-32; if(i<0)continue;
      float u0=(i%16)*32/512.f,v0=(i/16)*32/448.f,u1=u0+32/512.f,v1=v0+32/448.f,l=32*e,qx=px-2*e;
      Img(texFonte,qx,py,l,l,u0,v0,u1,v1,cor); px+=LARG[i]*e; } }
}
static void Card(float x,float y,float w,float h,DWORD borda,DWORD fundo){ Box(x,y,w,h,borda); Box(x+3,y+3,w-6,h-6,fundo); }
static void DrawTower(int type,float x,float y,float a);
static void Painel(){
  char s[64]; DWORD W=0xffffffff,AZ=0xff34424f,BD=0xff56687a,OURO=0xffffd860,VD=0xff3f8f3a;
  Box(1000,0,280,720,0xff1c2630);
  Card(1006,6,268,122,0xff8a5a34,0xff253240);
  Icone(0,1016,15,26); sprintf(s,"DINHEIRO: %d",money); Text(1050,19,3.5f,OURO,s);
  Icone(1,1016,53,26); sprintf(s,"VIDAS: %d",lives); Text(1050,57,3.5f,0xffff6a5a,s);
  Icone(2,1016,91,26); sprintf(s,"ONDA: %d/50",wave); Text(1050,95,3.5f,W,s);
  Card(1212,88,56,32,BD,AZ); sprintf(s,"X%d",speed); Text(1228,97,3,W,s);
  int tipo=pick>=0?tw[pick].type:sel;
  Card(1006,136,268,126,0xffa8703c,0xff4a3628);
  Card(1014,146,84,84,OURO,AZ);
  if(Arte(tipo))Sprite(Arte(tipo),0,0,.2f,1/3.f,1016,tipo==0?158:162,80,tipo==0?60:54); else if(texTorre[tipo])Sprite(texTorre[tipo],0,0,.25f,1/3.f,1016,147,80,80); else DrawTower(tipo,1056,188,-.6f);
  Text(1108,154,3.5f,OURO,TT[tipo].name);
  Icone(0,1108,182,18); sprintf(s,"%d",TT[tipo].cost); Text(1132,184,3,W,s);
  Card(1108,208,24,22,W,AZ); Text(1115,212,3,W,"X"); Text(1140,212,3,W,"TROCA");
  if(pick>=0&&tipo==0){ static const char*NE0[3][4]={{"PEDRA PESADA","MUNI\307\303O DE FERRO","ESTILINGUE DE S\315TIO","CATAPULTA DE IMPACTO"},{"EL\301STICO DUPLO","MIRA DE PRECIS\303O","TIRO TRIPLO","BATERIA DE EL\301STICO"},{"SACO DE ESTILHA\307OS","PEDRAS EXPLOSIVAS","CHUTE DE ESTREPES","CHUVA DE ESTILHA\307OS"}};
    const Tower&t=tw[pick]; int lin=0; for(int k=1;k<3;k++) if(t.up[k]>t.up[lin])lin=k; if(t.up[lin]) Text(1018,240,2.5f,OURO,NE0[lin][t.up[lin]-1]); }
  if(pick>=0&&tipo==2){ static const char*NOME[3][4]={{"BALA PESADA","PERFURADOR","MARTELO DE CERCO","CATACLISMO"},{"P\323LVORA R\301PIDA","MIRA ELEVADA","CANO DUPLO","BATERIA AUTOM\301TICA"},{"ESTILHA\307OS","CARGA DE MINAS","MORTEIRO DE IMPACTO","TEMPESTADE DE CINZAS"}};
    const Tower&t=tw[pick]; int lin=0; for(int k=1;k<3;k++) if(t.up[k]>t.up[lin])lin=k; if(t.up[lin]) Text(1018,240,3,OURO,NOME[lin][t.up[lin]-1]); }
  Text(1086,272,3.5f,0xffc8d4e0,"MELHORIAS");
  if(pick>=0){ Tower&t=tw[pick]; int cap=(t.type==0||t.type==2)?4:3;
    static const char*U[3]={"ESQ: FOR\307A","CIMA: ALCANCE","DIR: RITMO"},*UC[3]={"ESQ: CERCO","CIMA: R\301PIDA","DIR: \301REA"},*UE[3]={"ESQ: PESADA","CIMA: R\301PIDO","DIR: LASCAS"};
    for(int k=0;k<3;k++){ float y=294+k*56.f; Card(1006,y,268,52,BD,AZ); Icone(3+k,1012,y+5,42);
      Text(1062,y+10,2.5f,W,t.type==0?UE[k]:t.type==2?UC[k]:U[k]);
      for(int q=0;q<cap;q++) Card(1062+q*14.f,y+30,12,12,BD,q<t.up[k]?0xff50c8ff:0xff1c2630);
      sprintf(s,"%d/%d",t.up[k],cap); Text(1124,y+31,2.5f,W,s);
      bool pode=CanUp(t,k), tem=pode&&money>=UpCost(t,k);
      Card(1192,y+6,76,40,pode?(tem?0xff80d060:BD):OURO,pode?(tem?VD:0xff454d55):0xff8a6420);
      if(pode){ Text(1200,y+12,2.5f,W,"CUSTA"); sprintf(s,"%d",UpCost(t,k)); Text(1200,y+29,2.5f,OURO,s); }
      else Text(1198,y+20,2.75f,W,t.up[k]>=cap?"M\301XIMO":"TRAVA"); }
    static const char*M[4]={"PRIMEIRO","\332LTIMO","FORTE","PERTO"};
    Card(1006,466,268,104,BD,AZ);
    Icone(9,1016,474,22); Text(1046,479,3,W,"ALVO:"); Card(1112,472,150,28,BD,0xff1c2630); sprintf(s,"%s",M[t.mode]); Text(1132,479,3,W,s);
    sprintf(s,"Y: VENDER %d",t.spent*7/10); Text(1018,512,3,OURO,s);
    Icone(8,1016,536,22); sprintf(s,"ABATES: %d",t.kills); Text(1046,541,3,W,s);
  } else { Card(1006,294,268,276,BD,AZ); Text(1020,320,3,W,"A: COLOCAR TORRE"); Text(1020,350,3,W,"X: TROCAR TORRE"); Text(1020,380,3,W,"A NA TORRE: VER"); }
  Card(1006,578,130,52,BD,AZ); Icone(6,1012,583,42); Text(1062,590,2.5f,W,"LB"); sprintf(s,"METEORO"); Text(1062,610,2.5f,0xffffa040,s);
  Card(1144,578,130,52,BD,AZ); Icone(7,1150,583,42); Text(1200,590,2.5f,W,"RB"); Text(1194,610,2,0xff80e0ff,"CONGELAR");
  if(cdMeteor>0){ sprintf(s,"%d",(int)cdMeteor); Box(1012,583,42,42,0xa0000000); Text(1024,598,3,W,s); }
  if(cdFreeze>0){ sprintf(s,"%d",(int)cdFreeze); Box(1150,583,42,42,0xa0000000); Text(1162,598,3,W,s); }
  Card(1006,640,268,38,0xff80d060,left>0?0xff454d55:VD); Text(1022,652,3,W,"START  INICIAR ONDA");
  sprintf(s,"RT  VELOCIDADE X%d",speed); Text(1032,692,3,W,s);
}

// ---------- Render ----------
static void DrawTower(int type,float x,float y,float a){
  Circ(x,y,20,0xff303030); Circ(x,y,17,TT[type].col);
  if(type==5){ for(int i=0;i<3;i++)Circ(x-9+i*9,y-4,5,0xff30a030); return; }
  if(type==1){ for(int i=0;i<4;i++){float b=a+i*1.5708f; Tri(x,y,x+cosf(b)*24,y+sinf(b)*24,x+cosf(b+.7f)*16,y+sinf(b+.7f)*16,0xffffffff);} return; }
  Line(x,y,x+cosf(a)*26,y+sinf(a)*26,type==2?12.f:6.f,0xff202020); Circ(x,y,7,0xffffffff);
}
// pedra girando, em arco, com rastro
static void DrawPedra(const Shot&p){
  const Tower&t=tw[p.owner];
  float k=p.dur>0?min(1.f,p.idade/p.dur):1.f;
  float alt=p.mina?0:(1-k)*28+sinf(k*3.14159f)*16;       // sai da altura da forquilha
  float x=p.x,y=p.y-alt, r=t.up[0]>=4?15.f:t.up[0]?11.f:8.f;
  if(p.atordoa>.5f) for(int i=3;i>0;i--) Circ(x-p.vx*.014f*i,y-p.vy*.014f*i,r*(1-.2f*i),0x60ff7010);
  else for(int i=3;i>0;i--) Circ(x-p.vx*.012f*i,y-p.vy*.012f*i,r*(.7f-.15f*i),0x50e8e0d0);
  Circ(p.x,p.y+4,r*.6f,0x40000000);                      // sombra no chao
  DWORD c=p.atordoa>.5f?0xffffa050:0xffffffff;
  if(!texPedra){ Circ(x,y,r*.8f,0xff8c8c94); return; }
  float g=p.idade*14, ax=cosf(g)*r, ay=sinf(g)*r;        // meia diagonal girada
  float px[4]={x-ax+ay,x+ax+ay,x-ax-ay,x+ax-ay}, py[4]={y-ay-ax,y+ay-ax,y-ay+ax,y+ay+ax};
  static const float U[4]={0,1,0,1},V[4]={0,0,1,1}; static const int I[6]={0,1,2,1,3,2};
  for(int i=0;i<6;i++){ int n=I[i]; Vert(texPedra,px[n],py[n],U[n],V[n],c); }
}
static void Render(){
  char s[96]; DWORD W=0xffffffff;
  Box(0,0,1280,720,map?0xff3d6b7a:0xff3f7d3a);
  if(state==0){} else if(map==0&&texMapa){ DrawMapa(); }
  else for(int i=0;i<9;i++){ const float*a=MAPS[map][i],*b=MAPS[map][i+1]; Line(a[0],a[1],b[0],b[1],46,0xffc9a36a); Circ(b[0],b[1],23,0xffc9a36a); }
  if(state==0){
    if(map==0&&texMapa){ Img(texMapa,0,0,1280,720,0,0,1,1); }     // o cenario cobre a tela toda no lobby
    else Box(0,0,1280,720,map?0xff3d6b7a:0xff3f7d3a);
    Card(276,96,728,528,0xffa8703c,0xf0101820);
    Text(372,140,12,0xffffe040,"POMAR DEFESA");
    sprintf(s,"MAPA %d - DIRECIONAL ESQ/DIR",map+1); Text(372,260,5,W,s);
    sprintf(s,"%s - CIMA/BAIXO",diff==0?"F\301CIL":diff==1?"NORMAL":"DIF\315CIL"); Text(372,310,5,W,s);
    sprintf(s,"RECORDE: ONDA %d",recorde[map][diff]); Text(372,366,5,0xffffd860,s);
    Card(360,424,560,62,0xff80d060,0xff3f8f3a); Text(384,438,6,W,"A - NOVO JOGO");
    if(temSave){ sprintf(s,"X - CONTINUAR (ONDA %d)",guardado.wave); Card(360,506,560,62,0xff50c8ff,0xff24506c); Text(384,520,5,W,s); }
    return; }
  { float gx=Snap(curX),gy=Snap(curY); // um so quadrado sob o cursor: verde livre, vermelho bloqueado
    if(pick<0){ bool ok=Livre(gx,gy); DWORD f=ok?0x5050ff60:0x50ff4030,b=ok?0xd080ff90:0xd0ff7060;
      Box(gx-19,gy-19,38,38,f); Box(gx-19,gy-19,38,2,b); Box(gx-19,gy+17,38,2,b); Box(gx-19,gy-17,2,34,b); Box(gx+17,gy-17,2,34,b); }
    float cx=pick>=0?tw[pick].x:gx,cy=pick>=0?tw[pick].y:gy,r=pick>=0?Range(tw[pick]):TT[sel].range;
    bool ok=pick>=0||Livre(gx,gy);
    for(int i=0;i<64;i++){ float u=i*.09817f,v=u+.09817f,ax=cx+cosf(u)*r,ay=cy+sinf(u)*r,bx=cx+cosf(v)*r,by=cy+sinf(v)*r;
      Tri(cx,cy,ax,ay,bx,by,ok?0x3060ff70:0x30ff5040); Line(ax,ay,bx,by,3,ok?0xc070ff80:0xc0ff6050); } }
  for(int i=0;i<NT;i++) if(tw[i].on){ Tower&t=tw[i]; if(!Arte(t.type)&&!Panda(t)&&!texTorre[t.type])DrawTower(t.type,t.x,t.y,t.aim);
    if(t.type==4&&t.flash>0){ Line(t.x,t.y-(texTorre[4]?34:0),t.x+cosf(t.aim)*Range(t),t.y+sinf(t.aim)*Range(t),3,0xffff8080); }
    if(t.type==3&&t.flash>0) Ring(t.x,t.y,Range(t),0xffc0f0ff); }
  static const DWORD HC[5]={0xff50a030,0xff3070e0,0xffe03030,0xfff0d020,0xff8030c0};
  for(int i=0;i<NE;i++){ Enemy&e=en[i]; if(!e.on)continue;
    if(e.armor)Ring(e.x,e.y,22,0xffc0c8d0);
    if(!texMon&&!texTipo[e.kind])Circ(e.x,e.y,e.boss?38.f:10.f+e.lvl*4,HC[e.kind]);
    if(e.flashBoss>0)Ring(e.x,e.y,200*(1-e.flashBoss/.4f),0xffc060ff); }
  DrawCanhoes();
  DrawMonstros();
  for(int i=0;i<NE;i++) if(en[i].on&&en[i].boss){ sprintf(s,"%d",(int)en[i].hp); Text(en[i].x-20,en[i].y-(texTipo[4]?72:55),3,W,s); }
  for(int i=0;i<48;i++) if(po[i].t>0){ float k=po[i].t/.25f; DWORD c=(DWORD)(k*150)<<24|0xd8c8a8;
    for(int j=0;j<5;j++){ float a=j*1.2566f; Circ(po[i].x+cosf(a)*(1-k)*18,po[i].y+sinf(a)*(1-k)*12,3+4*k,c); } }
  for(int i=0;i<NS;i++) if(sh[i].on){ Shot&p=sh[i];
    if(tw[p.owner].type==0&&!p.mina){ DrawPedra(p); continue; }
    bool fogo=p.atordoa>.5f; Circ(p.x,p.y,fogo?13.f:p.splash?8.f:4.f,fogo?0xffff6010:tw[p.owner].type==0?0xff8c8c94:0xff101010);
    if(p.mina){ Line(p.x-11,p.y,p.x+11,p.y,3,0xff303030); Line(p.x,p.y-11,p.x,p.y+11,3,0xff303030); Circ(p.x,p.y,3,0xffff3030); } }
  DrawVida();
  Line(curX-14,curY,curX+14,curY,3,W); Line(curX,curY-14,curX,curY+14,3,W);
  if(fx>0)Box(0,0,1000,720,0x60ff8000);
  Painel();
  if(state==2){ Text(400,330,10,W,"PAUSA"); Text(340,400,4,W,"Y - VOLTAR AO LOBBY"); }
  if(state>=3){ Box(200,260,600,200,0xe0000000); Text(260,300,10,W,state==3?"DERROTA":"VIT\323RIA"); Text(260,400,4,W,"APERTE START"); }
}

int main(void){
  if(!VideoAbrir())return 1;
  AbrirSaves();
  texMapa=TexCarregar("game:\\mapa.png");       // sem o PNG, usa o mapa simples
  texMon=TexCarregar("game:\\monstros.png");
  texCan=TexCarregar("game:\\canhoes.png");
  texEst=TexCarregar("game:\\estilingue.png");
  texPanda=TexCarregar("game:\\panda.png");
  texPedra=TexCarregar("game:\\pedra.png");
  texTorre[1]=TexCarregar("game:\\torre_catavento.png");
  texTorre[3]=TexCarregar("game:\\torre_gelo.png");
  texTorre[4]=TexCarregar("game:\\torre_laser.png");
  texTorre[5]=TexCarregar("game:\\torre_bananeira.png");
  { static const char* M[5]={"game:\\mon_comum.png","game:\\mon_rapido.png","game:\\mon_resistente.png","game:\\mon_voador.png","game:\\mon_chefe.png"};
    for(int i=0;i<5;i++)texTipo[i]=TexCarregar(M[i]); }
  texHud=TexCarregar("game:\\hud.png");
  texFonte=TexCarregar("game:\\fonte.png");
  for(;;){
    tempo+=1/60.f;
    Input(1/60.f);
    if(state==1) for(int i=0;i<speed&&state==1;i++) Update(1/60.f);
    if(!VideoComecar())break;
    Render();
    VideoTerminar();
  }
  return 0;
}
