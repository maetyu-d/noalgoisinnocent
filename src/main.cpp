#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

constexpr double PI = 3.14159265358979323846;
constexpr double INF = std::numeric_limits<double>::infinity();

struct V {
  double x=0,y=0,z=0;
  V operator+(V b)const{return{x+b.x,y+b.y,z+b.z};}
  V operator-(V b)const{return{x-b.x,y-b.y,z-b.z};}
  V operator-()const{return{-x,-y,-z};}
  V operator*(double s)const{return{x*s,y*s,z*s};}
  V operator/(double s)const{return{x/s,y/s,z/s};}
  V operator*(V b)const{return{x*b.x,y*b.y,z*b.z};}
  V& operator+=(V b){x+=b.x;y+=b.y;z+=b.z;return *this;}
};
V operator*(double s,V a){return a*s;}
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V cross(V a,V b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double length(V a){return std::sqrt(dot(a,a));}
V unit(V a){double l=length(a);return l>0?a/l:V{};}
V clampv(V a,double lo=0,double hi=1){return{std::clamp(a.x,lo,hi),std::clamp(a.y,lo,hi),std::clamp(a.z,lo,hi)};}
double maxc(V a){return std::max({a.x,a.y,a.z});}
V mix(V a,V b,double t){return a*(1-t)+b*t;}

struct RNG {
  uint64_t s;
  explicit RNG(uint64_t seed):s(seed?seed:1){}
  uint64_t u64(){s+=0x9E3779B97F4A7C15ull;uint64_t z=s;z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
  double next(){return (u64()>>11)*(1.0/9007199254740992.0);}
  int integer(int n){return std::min(n-1,int(next()*n));}
};

struct Material { V base; double rough=.72, metallic=0; };
struct Box { V lo,hi; int mat=0; };
struct Ray { V o,d; };
struct Hit { double t=INF; V p,n; int mat=-1; };
struct Bounds {
  V lo{INF,INF,INF},hi{-INF,-INF,-INF};
  void include(V p){lo.x=std::min(lo.x,p.x);lo.y=std::min(lo.y,p.y);lo.z=std::min(lo.z,p.z);hi.x=std::max(hi.x,p.x);hi.y=std::max(hi.y,p.y);hi.z=std::max(hi.z,p.z);}
  void include(const Box&b){include(b.lo);include(b.hi);}
};

struct Options {
  int width=960,height=640,samples=32,bounces=5,depth=6,anchors=100,threads=0;
  uint32_t seed=284731; double scale=.68,branch=.66,turn=.58,voidChance=.12;
  double globalSize=1,featureScale=1,frameThickness=12;
  double yaw=-41.25,pitch=32.1,fov=38,zoom=1,aperture=.012,exposure=1.15;
  bool monochrome=false,ground=true;
  std::string mode="organic",furnitureForm="table-seating",output="growth.png",background="black",lighting="softbox",material="original";
  double lightIntensity=1;
};

static const std::array<V,6> dirs={V{1,0,0},V{-1,0,0},V{0,1,0},V{0,-1,0},V{0,0,1},V{0,0,-1}};
bool same(V a,V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
bool opposite(V a,V b){return same(a,-b);}

struct Generator {
  Options o; RNG rng; std::vector<Box> boxes; std::vector<Material> materials;
  double rootL=.82,rootW=.13;
  explicit Generator(Options x):o(std::move(x)),rng(o.seed){
    std::array<V,7> colors={V{.52,.055,.035},V{.94,.43,.055},V{.025,.20,.31},
      V{.08,.31,.10},V{.72,.65,.48},V{.055,.052,.045},V{.31,.12,.08}};
    if(o.mode!="organic") colors={V{.62,.59,.52},V{.39,.38,.34},V{.15,.15,.135},
      V{.73,.69,.59},V{.24,.07,.045},V{.035,.12,.16},V{.48,.46,.41}};
    if(o.material=="concrete") colors={V{.58,.56,.52},V{.42,.41,.39},V{.72,.69,.63},V{.31,.31,.30},V{.64,.61,.55},V{.22,.22,.21},V{.49,.47,.43}};
    if(o.material=="metal") colors={V{.18,.20,.23},V{.32,.35,.39},V{.08,.09,.11},V{.48,.51,.54},V{.26,.29,.32},V{.12,.13,.15},V{.38,.40,.43}};
    if(o.material=="clay") colors={V{.50,.16,.08},V{.68,.27,.12},V{.34,.09,.045},V{.76,.40,.22},V{.58,.22,.11},V{.25,.065,.03},V{.43,.12,.055}};
    if(o.material=="ivory") colors={V{.78,.73,.62},V{.58,.55,.49},V{.88,.84,.73},V{.42,.41,.38},V{.69,.65,.57},V{.27,.27,.26},V{.53,.50,.45}};
    for(size_t i=0;i<colors.size();++i){
      V c=o.monochrome?V{dot(colors[i],{.2126,.7152,.0722}),dot(colors[i],{.2126,.7152,.0722}),dot(colors[i],{.2126,.7152,.0722})}:colors[i];
      materials.push_back({c,o.material=="metal"?.24:(i==5?.32:.7),o.material=="metal"?.82:(i==5?.45:.02)});
    }
  }
  int mat(){ static const int weights[12]={0,1,1,2,3,4,4,4,5,0,3,6}; return weights[rng.integer(12)]; }
  void addBox(V lo,V hi,int m=-1){boxes.push_back({lo,hi,m<0?mat():m});}
  void add(V a,V b,double w,int m=-1){
    V lo{std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)};
    V hi{std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)};
    if(a.x==b.x){lo.x-=w*.5;hi.x+=w*.5;} if(a.y==b.y){lo.y-=w*.5;hi.y+=w*.5;} if(a.z==b.z){lo.z-=w*.5;hi.z+=w*.5;}
    boxes.push_back({lo,hi,m<0?mat():m});
  }
  std::vector<V> nextDirs(V cur,int count){
    std::vector<V> pool; for(V d:dirs)if(!opposite(d,cur))pool.push_back(d);
    if(o.mode=="ordered"){
      if(rng.next()>o.turn*.68)pool={cur};
    } else if(rng.next()>o.turn) pool={cur};
    std::vector<V> out;if(rng.next()>.12)out.push_back(cur);
    while((int)out.size()<count&&!pool.empty()){int i=rng.integer((int)pool.size());V d=pool[i];pool.erase(pool.begin()+i);if(std::none_of(out.begin(),out.end(),[&](V q){return same(q,d);}))out.push_back(d);}
    if(out.empty())out.push_back(cur);return out;
  }
  void grow(V p,V d,double len,double w,int level){
    if(level>o.depth||len<.025)return;
    if(o.mode!="organic"){double module=rootL*(o.mode=="brutalist"?.5:.35);len=std::max(module,std::round(len/module)*module);if(o.mode=="brutalist"&&level<2)len*=1.28;}
    if(o.mode=="brutalist")w*=level<2?2.15:(level<4?1.65:1.28);
    V e=p+d*len;
    if(rng.next()>o.voidChance){add(p,e,w);if(rng.next()<.74){double r=w*(.55+.38);boxes.push_back({e-V{r,r,r},e+V{r,r,r},mat()});}}
    if(level==o.depth)return;
    int children=1;
    if(o.mode=="brutalist"){if(level<3&&rng.next()<o.branch*.54)children++;if(level<2&&rng.next()<o.branch*.18)children++;}
    else {if(rng.next()<o.branch*(o.mode=="ordered"?.88:1))children++;if(rng.next()<o.branch*(o.mode=="ordered"?.30:.38))children++;if(level<2&&rng.next()<o.branch*.1)children++;}
    auto nds=nextDirs(d,children);
    for(size_t i=0;i<nds.size();++i){
      double jitter=o.mode=="brutalist"?(std::array<double,4>{.84,1,1,1.16})[rng.integer(4)]:(.78+rng.next()*.42);
      double cw=o.mode=="brutalist"?w*(i? .74:.88):w*(.72+.17*o.scale)*(i?.86:1);
      double off=w*(o.mode=="organic"?(.18+rng.next()*.35):(.25+.25*rng.integer(4)));
      grow(e+nds[i]*off,nds[i],len*o.scale*jitter,cw,level+1);
    }
    if(level>1&&rng.next()<o.branch*(o.mode=="brutalist"?.16:.32)){
      std::vector<V> sides;for(V q:dirs)if(!same(q,d)&&!opposite(q,d))sides.push_back(q);V s=sides[rng.integer(4)];
      double l=o.mode=="organic"?len*(.25+rng.next()*.35)*o.scale:rootL*(.5+.25*rng.integer(5));
      add(e,e+s*l,w*(o.mode=="brutalist"?.78:.48));
    }
  }
  void addCellFrame(const Box&cell,double shell,int material){
    V size=cell.hi-cell.lo;
    double t=std::min(.14,std::max(.025,shell*2.4))*o.featureScale;
    double tx=std::min(size.x*.45,size.x*t),ty=std::min(size.y*.45,size.y*t),tz=std::min(size.z*.45,size.z*t);
    for(int iy=0;iy<2;iy++)for(int iz=0;iz<2;iz++){
      double y=iy?cell.hi.y-ty:cell.lo.y,z=iz?cell.hi.z-tz:cell.lo.z;
      addBox({cell.lo.x,y,z},{cell.hi.x,y+ty,z+tz},material);
    }
    for(int ix=0;ix<2;ix++)for(int iz=0;iz<2;iz++){
      double x=ix?cell.hi.x-tx:cell.lo.x,z=iz?cell.hi.z-tz:cell.lo.z;
      addBox({x,cell.lo.y,z},{x+tx,cell.hi.y,z+tz},material);
    }
    for(int ix=0;ix<2;ix++)for(int iy=0;iy<2;iy++){
      double x=ix?cell.hi.x-tx:cell.lo.x,y=iy?cell.hi.y-ty:cell.lo.y;
      addBox({x,y,cell.lo.z},{x+tx,y+ty,cell.hi.z},material);
    }
  }
  void subdivideCell(Box b,int level){
    V s=b.hi-b.lo;double minimum=o.globalSize*(.08+.22*o.scale);
    bool cx=s.x>minimum*2.05,cy=s.y>minimum*2.05,cz=s.z>minimum*2.05;
    double stopBias=.08+(1-o.scale)*.28+level*(.055+(1-o.scale)*.08);
    bool stop=level>=o.depth||(!cx&&!cy&&!cz)||(level>1&&rng.next()<stopBias);
    if(stop){
      if(rng.next()<=o.voidChance)return;
      int material=mat();
      // Weighted motif selection from the source: only "blank" is a solid cell.
      double r=rng.next()*5.2;
      bool blank=r>4.75;
      double shell=.012+rng.next()*.024;
      if(blank)addBox(b.lo,b.hi,material);else addCellFrame(b,shell,material);
      return;
    }
    std::array<int,3> axes{};int n=0;if(cx)axes[n++]=0;if(cy)axes[n++]=1;if(cz)axes[n++]=2;
    if(!n){addBox(b.lo,b.hi);return;}
    int axis=axes[rng.integer(n)];double size=axis==0?s.x:(axis==1?s.y:s.z);
    double edge=.12+o.scale*.28,cut=size*(edge+rng.next()*(1-2*edge));
    Box a=b,c=b;if(axis==0){a.hi.x=a.lo.x+cut;c.lo.x=a.hi.x;}else if(axis==1){a.hi.y=a.lo.y+cut;c.lo.y=a.hi.y;}else{a.hi.z=a.lo.z+cut;c.lo.z=a.hi.z;}
    subdivideCell(a,level+1);subdivideCell(c,level+1);
  }
  void buildVolumetric(){
    double s=o.globalSize;
    subdivideCell({{-s,-s,-s},{s,s,s},0},0);
    // Outer reference cage from the source generator.
    double p=.012*o.featureScale;
    Box outer{{-s*1.035,-s*1.035,-s*1.035},{s*1.035,s*1.035,s*1.035},4};
    addCellFrame(outer,p,4);
  }
  void furnitureLeaf(const Box&b,bool forceSolid,bool noVoid){
    if(!noVoid&&rng.next()<=o.voidChance)return;
    int material=mat();
    // Essential furniture members are always solid. Nonessential braces retain
    // the source generator's weighted solid/hollow-cell treatment.
    double motif=rng.next()*5.2;
    if(forceSolid||motif>4.75){addBox(b.lo,b.hi,material);return;}
    double shell=.012+rng.next()*.024;
    V size=b.hi-b.lo;
    double t=std::min(.20,std::max(.018,shell*2.4*(o.frameThickness/12.0)));
    double tx=std::min(size.x*.45,size.x*t),ty=std::min(size.y*.45,size.y*t),tz=std::min(size.z*.45,size.z*t);
    for(int iy=0;iy<2;iy++)for(int iz=0;iz<2;iz++){double y=iy?b.hi.y-ty:b.lo.y,z=iz?b.hi.z-tz:b.lo.z;addBox({b.lo.x,y,z},{b.hi.x,y+ty,z+tz},material);}
    for(int ix=0;ix<2;ix++)for(int iz=0;iz<2;iz++){double x=ix?b.hi.x-tx:b.lo.x,z=iz?b.hi.z-tz:b.lo.z;addBox({x,b.lo.y,z},{x+tx,b.hi.y,z+tz},material);}
    for(int ix=0;ix<2;ix++)for(int iy=0;iy<2;iy++){double x=ix?b.hi.x-tx:b.lo.x,y=iy?b.hi.y-ty:b.lo.y;addBox({x,y,b.lo.z},{x+tx,y+ty,b.hi.z},material);}
  }
  void subdivideFurniture(Box b,int level,bool forceSolid,bool noVoid){
    V s=b.hi-b.lo;double minimum=o.globalSize*(.08+.22*o.scale);
    bool cx=s.x>minimum*2.05,cy=s.y>minimum*2.05,cz=s.z>minimum*2.05;
    double stopBias=.08+(1-o.scale)*.28+level*(.055+(1-o.scale)*.08);
    if(level>=o.depth||(!cx&&!cy&&!cz)||(level>1&&rng.next()<stopBias)){furnitureLeaf(b,forceSolid,noVoid);return;}
    std::array<int,3> axes{};int n=0;if(cx)axes[n++]=0;if(cy)axes[n++]=1;if(cz)axes[n++]=2;
    if(!n){furnitureLeaf(b,forceSolid,noVoid);return;}
    int axis=axes[rng.integer(n)];double size=axis==0?s.x:(axis==1?s.y:s.z),edge=.12+o.scale*.28,cut=size*(edge+rng.next()*(1-2*edge));
    Box a=b,c=b;if(axis==0){a.hi.x=a.lo.x+cut;c.lo.x=a.hi.x;}else if(axis==1){a.hi.y=a.lo.y+cut;c.lo.y=a.hi.y;}else{a.hi.z=a.lo.z+cut;c.lo.z=a.hi.z;}
    subdivideFurniture(a,level+1,forceSolid,noVoid);subdivideFurniture(c,level+1,forceSolid,noVoid);
  }
  void furniturePiece(double cx,double cy,double cz,double w,double h,double d,bool solid=true,bool essential=true){
    double s=o.globalSize;Box b{{(cx-w*.5)*s,(cy-h*.5)*s,(cz-d*.5)*s},{(cx+w*.5)*s,(cy+h*.5)*s,(cz+d*.5)*s},0};
    subdivideFurniture(b,std::max(0,o.depth-2),solid,essential);
  }
  void chair(double cx,double cz,double k,double backDir=-1){
    double seatY=-.18,legY=-.57,backZ=cz+backDir*.30*k;
    furniturePiece(cx,seatY,cz,.82*k,.17,.72*k);
    for(double dx:{-.31,.31})for(double dz:{-.25,.25})furniturePiece(cx+dx*k,legY,cz+dz*k,.15*k,.70,.15*k);
    for(double dx:{-.31,.31})furniturePiece(cx+dx*k,.19,backZ,.15*k,.88,.15*k);
    furniturePiece(cx,.42,backZ,.72*k,.34,.16*k);
  }
  void table(double w=1.45,double d=.88,double y=.28){
    furniturePiece(0,y,0,w,.18,d);
    for(double x:{-w*.36,w*.36})for(double z:{-d*.34,d*.34})furniturePiece(x,-.31,z,.19,1.02,.19);
    // One central stretcher fitted to the clear span between the left and
    // right leg assemblies. Subtract one leg width so its ends meet, rather
    // than overlap, the legs' inner faces.
    furniturePiece(0,-.47,0,std::max(.08,w*.72-.19),.16,.16,false,false);
  }
  void buildFurniture(){
    const std::string&t=o.furnitureForm;
    if(t=="chair")chair(0,0,1,-1);
    else if(t=="bench"){furniturePiece(0,-.15,0,1.58,.20,.66);furniturePiece(-.61,-.58,0,.20,.78,.58);furniturePiece(.61,-.58,0,.20,.78,.58);furniturePiece(0,.25,-.25,1.58,.78,.15);furniturePiece(0,.02,-.17,1.22,.15,.22,false,false);}
    else if(t=="table")table();
    else if(t=="shelving"){furniturePiece(-.70,0,0,.17,1.82,.56);furniturePiece(.70,0,0,.17,1.82,.56);for(double y:{-.84,-.30,.24,.82})furniturePiece(0,y,0,1.55,.14,.58);furniturePiece(0,0,-.24,1.38,1.68,.10,false,false);}
    else if(t=="structure"){subdivideFurniture({{-o.globalSize,-o.globalSize,-o.globalSize},{o.globalSize,o.globalSize,o.globalSize},0},0,false,false);}
    else {table(1.18,.58,.18);chair(0,.68,.54,1);chair(0,-.68,.54,-1);}
  }
  void build(){
    if(o.mode=="volumetric"){buildVolumetric();return;}
    if(o.mode=="furniture"){buildFurniture();return;}
    std::vector<V> anchors{{0,0,0}};
    for(int i=1;i<o.anchors;i++){
      bool placed=false;
      for(int attempt=0;attempt<40&&!placed;attempt++){
        int pi=rng.next()<.78?std::max(0,(int)anchors.size()-1-rng.integer(std::min(28,(int)anchors.size()))):rng.integer((int)anchors.size());
        V p=anchors[pi],d=dirs[rng.integer(6)],sa=dirs[rng.integer(6)],sb=dirs[rng.integer(6)];
        double step=rootL*(1.4+rng.next()*3.4),lat=step*(rng.next()-.5)*.55,lat2=step*(rng.next()-.5)*.32;
        V c=p+d*step+sa*lat+sb*lat2;
        if(o.mode!="organic"){double g=rootL*(o.mode=="brutalist"?.75:.5);c={std::round(c.x/g)*g,std::round(c.y/g)*g,std::round(c.z/g)*g};}
        double nearest=INF;for(V q:anchors)nearest=std::min(nearest,length(c-q));
        if(nearest>rootL*.72){anchors.push_back(c);placed=true;}
      }
      if(!placed)anchors.push_back(anchors[rng.integer((int)anchors.size())]+dirs[rng.integer(6)]*rootL*(1.4+rng.next()*3.4));
    }
    for(size_t i=0;i<anchors.size();++i){
      int shoots=i==0?10:3+rng.integer(3);
      for(int s=0;s<shoots;s++)grow(anchors[i],dirs[rng.integer(6)],rootL*(.82+rng.next()*.42),rootW,0);
      double r=rootW*.9;boxes.push_back({anchors[i]-V{r,r,r},anchors[i]+V{r,r,r},i?mat():4});
      if(o.mode=="brutalist"&&rng.next()<.72){
        int axis=rng.integer(3);double lng=rootL*(2+rng.integer(4)),med=rootL*(1+.5*rng.integer(3)),thick=rootW*(3.2+1.4*rng.integer(3));
        V sz{med,med,med};if(axis==0)sz={lng,thick,med};if(axis==1)sz={thick,lng,med};if(axis==2)sz={med,thick,lng};
        boxes.push_back({anchors[i]-sz*.5,anchors[i]+sz*.5,mat()});
      }
    }
  }
};

bool intersectBox(const Box&b,const Ray&r,double tmax,Hit&h){
  double tn=1e-5,tf=tmax;int axis=-1;double sign=1;
  for(int a=0;a<3;a++){double ro=a==0?r.o.x:(a==1?r.o.y:r.o.z),rd=a==0?r.d.x:(a==1?r.d.y:r.d.z),lo=a==0?b.lo.x:(a==1?b.lo.y:b.lo.z),hi=a==0?b.hi.x:(a==1?b.hi.y:b.hi.z);
    if(std::abs(rd)<1e-12){if(ro<lo||ro>hi)return false;continue;}
    double a0=(lo-ro)/rd,a1=(hi-ro)/rd,s=-1;if(a0>a1){std::swap(a0,a1);s=1;}
    if(a0>tn){tn=a0;axis=a;sign=s;}tf=std::min(tf,a1);if(tn>tf)return false;
  }
  if(tn<h.t&&tn<tmax){h.t=tn;h.p=r.o+r.d*tn;h.n={0,0,0};if(axis==0)h.n.x=sign;if(axis==1)h.n.y=sign;if(axis==2)h.n.z=sign;h.mat=b.mat;return true;}return false;
}

struct Node { Bounds b; int left=-1,right=-1,start=0,count=0; };
struct Scene {
  std::vector<Box> boxes;std::vector<Material> mats;std::vector<int> order;std::vector<Node> nodes;
  int build(int start,int end){
    Node n;for(int i=start;i<end;i++)n.b.include(boxes[order[i]]);int id=(int)nodes.size();nodes.push_back(n);int count=end-start;
    if(count<=6){nodes[id].start=start;nodes[id].count=count;return id;}
    V ext=n.b.hi-n.b.lo;int a=ext.y>ext.x?1:0;if((a==0?ext.x:ext.y)<ext.z)a=2;int mid=(start+end)/2;
    std::nth_element(order.begin()+start,order.begin()+mid,order.begin()+end,[&](int i,int j){V ci=(boxes[i].lo+boxes[i].hi)*.5,cj=(boxes[j].lo+boxes[j].hi)*.5;return(a==0?ci.x:a==1?ci.y:ci.z)<(a==0?cj.x:a==1?cj.y:cj.z);});
    nodes[id].left=build(start,mid);nodes[id].right=build(mid,end);return id;
  }
  void finish(){order.resize(boxes.size());std::iota(order.begin(),order.end(),0);nodes.reserve(boxes.size()*2);build(0,(int)boxes.size());}
  bool boundsHit(const Bounds&b,const Ray&r,double maxT)const{
    double lo=1e-5,hi=maxT;for(int a=0;a<3;a++){double ro=a==0?r.o.x:a==1?r.o.y:r.o.z,rd=a==0?r.d.x:a==1?r.d.y:r.d.z,mn=a==0?b.lo.x:a==1?b.lo.y:b.lo.z,mx=a==0?b.hi.x:a==1?b.hi.y:b.hi.z;if(std::abs(rd)<1e-12){if(ro<mn||ro>mx)return false;continue;}double t0=(mn-ro)/rd,t1=(mx-ro)/rd;if(t0>t1)std::swap(t0,t1);lo=std::max(lo,t0);hi=std::min(hi,t1);if(lo>hi)return false;}return true;
  }
  bool hit(const Ray&r,double maxT,Hit&h)const{
    std::array<int,128> stack{};int sp=0;stack[sp++]=0;bool any=false;
    while(sp){int id=stack[--sp];const Node&n=nodes[id];if(!boundsHit(n.b,r,std::min(maxT,h.t)))continue;if(n.count){for(int i=0;i<n.count;i++)any|=intersectBox(boxes[order[n.start+i]],r,std::min(maxT,h.t),h);}else{if(sp<126){stack[sp++]=n.left;stack[sp++]=n.right;}}}return any;
  }
};

V cosineHemisphere(V n,RNG&rng){
  double a=2*PI*rng.next(),rr=std::sqrt(rng.next()),z=std::sqrt(std::max(0.0,1-rr*rr));
  V t=unit(std::abs(n.x)>.5?cross({0,1,0},n):cross({1,0,0},n)),b=cross(n,t);
  return unit(t*(rr*std::cos(a))+b*(rr*std::sin(a))+n*z);
}
V environment(V d,const Options&o){
  if(o.background=="black")return{0,0,0};
  double t=.5*(d.y+1);V sky=mix({.035,.045,.065},{.38,.50,.68},std::pow(std::max(0.0,t),.55));
  double sun=std::pow(std::max(0.0,dot(d,unit(V{-.45,.8,.3}))),900);return sky+V{8.0,6.5,4.5}*sun;
}
V trace(const Scene&s,Ray ray,RNG&rng,const Options&o,V lightC,double lightR,V lightColor){
  V radiance{},throughput{1,1,1};
  for(int bounce=0;bounce<o.bounces;bounce++){
    Hit h;if(!s.hit(ray,INF,h)){radiance+=throughput*environment(ray.d,o);break;}
    const Material&m=s.mats[h.mat];
    // Rectangular area light sampled explicitly.
    V lp=lightC+V{(rng.next()*2-1)*lightR,0,(rng.next()*2-1)*lightR};
    V to=lp-h.p;double dist2=dot(to,to),dist=std::sqrt(dist2);V ld=to/dist;
    double cosS=std::max(0.0,dot(h.n,ld)),cosL=std::max(0.0,ld.y);
    if(cosS>0&&cosL>0){Hit shadow;Ray sr{h.p+h.n*1e-4,ld};if(!s.hit(sr,dist-2e-4,shadow)){double area=4*lightR*lightR,pdf=dist2/(cosL*area);V Li=lightColor*(18*o.lightIntensity);radiance+=throughput*m.base*Li*(cosS/(PI*pdf));}}
    double metalProb=m.metallic;
    if(rng.next()<metalProb){
      V refl=ray.d-h.n*(2*dot(ray.d,h.n));V fuzz=cosineHemisphere(h.n,rng);ray={h.p+h.n*1e-4,unit(mix(refl,fuzz,m.rough*m.rough*.35))};throughput=throughput*mix(m.base,V{.88,.9,.92},.25);
    }else{ray={h.p+h.n*1e-4,cosineHemisphere(h.n,rng)};throughput=throughput*m.base;}
    if(bounce>3){double p=std::clamp(maxc(throughput),.08,.94);if(rng.next()>p)break;throughput=throughput/p;}
  }
  return radiance;
}

uint32_t crc32(const uint8_t*d,size_t n){uint32_t c=~0u;for(size_t i=0;i<n;i++){c^=d[i];for(int k=0;k<8;k++)c=(c>>1)^(0xEDB88320u&-(int)(c&1));}return~c;}
uint32_t adler32(const uint8_t*d,size_t n){uint32_t a=1,b=0;for(size_t i=0;i<n;i++){a=(a+d[i])%65521;b=(b+a)%65521;}return(b<<16)|a;}
void be32(std::vector<uint8_t>&v,uint32_t x){v.push_back(x>>24);v.push_back(x>>16);v.push_back(x>>8);v.push_back(x);}
void chunk(std::vector<uint8_t>&png,const char*t,const std::vector<uint8_t>&data){be32(png,(uint32_t)data.size());size_t p=png.size();png.insert(png.end(),t,t+4);png.insert(png.end(),data.begin(),data.end());be32(png,crc32(png.data()+p,4+data.size()));}
uint32_t crcUpdate(uint32_t c,const uint8_t*d,size_t n){for(size_t i=0;i<n;i++){c^=d[i];for(int k=0;k<8;k++)c=(c>>1)^(0xEDB88320u&-(int)(c&1));}return c;}
void writeBE(std::ofstream&f,uint32_t x){uint8_t b[4]={(uint8_t)(x>>24),(uint8_t)(x>>16),(uint8_t)(x>>8),(uint8_t)x};f.write((char*)b,4);}
bool writePNG(const std::string&fn,int w,int h,const std::vector<uint8_t>&rgb){
  std::ofstream f(fn,std::ios::binary);if(!f)return false;
  const uint8_t sig[8]={137,80,78,71,13,10,26,10};f.write((char*)sig,8);
  std::vector<uint8_t> ih;be32(ih,w);be32(ih,h);ih.insert(ih.end(),{8,2,0,0,0});
  writeBE(f,(uint32_t)ih.size());f.write("IHDR",4);f.write((char*)ih.data(),ih.size());
  uint32_t hc=~0u;hc=crcUpdate(hc,(const uint8_t*)"IHDR",4);hc=crcUpdate(hc,ih.data(),ih.size());writeBE(f,~hc);
  uint32_t rowBytes=1u+3u*(uint32_t)w,idatLen=2u+(uint32_t)h*(5u+rowBytes)+4u;
  writeBE(f,idatLen);f.write("IDAT",4);uint32_t crc=~0u;crc=crcUpdate(crc,(const uint8_t*)"IDAT",4);
  auto put=[&](const uint8_t*d,size_t n){f.write((const char*)d,n);crc=crcUpdate(crc,d,n);};
  const uint8_t zh[2]={0x78,0x01};put(zh,2);uint32_t aa=1,bb=0;
  for(int y=0;y<h;y++){
    uint16_t len=(uint16_t)rowBytes,nlen=~len;uint8_t head[5]={(uint8_t)(y==h-1),uint8_t(len),uint8_t(len>>8),uint8_t(nlen),uint8_t(nlen>>8)};put(head,5);
    uint8_t filter=0;put(&filter,1);bb=(bb+aa)%65521;
    const uint8_t*row=rgb.data()+(size_t)y*w*3;put(row,(size_t)w*3);
    for(int x=0;x<w*3;x++){aa=(aa+row[x])%65521;bb=(bb+aa)%65521;}
  }
  uint32_t ad=(bb<<16)|aa;uint8_t ab[4]={(uint8_t)(ad>>24),(uint8_t)(ad>>16),(uint8_t)(ad>>8),(uint8_t)ad};put(ab,4);writeBE(f,~crc);
  writeBE(f,0);f.write("IEND",4);writeBE(f,0xAE426082u);return(bool)f;
}
V aces(V x,double exposure){x=x*exposure;auto f=[](double v){return std::clamp((v*(2.51*v+.03))/(v*(2.43*v+.59)+.14),0.0,1.0);};return{f(x.x),f(x.y),f(x.z)};}

void help(){
  std::cout<<"Recursive Growth offline path tracer\n\n"
  <<"  --preset preview|high|final|maximum   Quality preset\n  --width N --height N          Resolution\n"
  <<"  --samples N --bounces N      Path tracing quality\n  --seed N --depth N --anchors N\n"
  <<"  --mode organic|ordered|brutalist|volumetric|furniture\n"
  <<"  --furniture-form table-seating|chair|bench|table|shelving|structure\n"
  <<"  --scale X --global-size X --feature-scale X --frame-thickness X\n"
  <<"  --branch X --turn X --void X\n"
  <<"  --yaw DEG --pitch DEG --fov DEG --zoom X --aperture X\n"
  <<"  --background black|studio --lighting softbox|dramatic|warm\n"
  <<"  --material original|concrete|metal|clay|ivory --light-intensity X\n"
  <<"  --exposure X --monochrome --no-ground\n"
  <<"  --threads N --output FILE.png\n";
}
int main(int argc,char**argv){
  Options o;
  auto need=[&](int&i){if(i+1>=argc){std::cerr<<"Missing value after "<<argv[i]<<"\n";std::exit(2);}return std::string(argv[++i]);};
  for(int i=1;i<argc;i++){std::string a=argv[i];
    if(a=="--help"||a=="-h"){help();return 0;}
    else if(a=="--preset"){std::string p=need(i);if(p=="preview"){o.width=960;o.height=640;o.samples=32;o.bounces=5;}else if(p=="high"){o.width=1920;o.height=1080;o.samples=256;o.bounces=7;}else if(p=="final"){o.width=3200;o.height=2000;o.samples=1024;o.bounces=9;}else if(p=="maximum"){o.width=12000;o.height=10000;o.samples=512;o.bounces=9;}else{std::cerr<<"Unknown preset\n";return 2;}}
    else if(a=="--width")o.width=std::stoi(need(i));else if(a=="--height")o.height=std::stoi(need(i));else if(a=="--samples")o.samples=std::stoi(need(i));else if(a=="--bounces")o.bounces=std::stoi(need(i));
    else if(a=="--seed")o.seed=(uint32_t)std::stoul(need(i));else if(a=="--depth")o.depth=std::stoi(need(i));else if(a=="--anchors")o.anchors=std::stoi(need(i));else if(a=="--threads")o.threads=std::stoi(need(i));
    else if(a=="--scale")o.scale=std::stod(need(i));else if(a=="--global-size")o.globalSize=std::stod(need(i));else if(a=="--feature-scale")o.featureScale=std::stod(need(i));else if(a=="--frame-thickness")o.frameThickness=std::stod(need(i));else if(a=="--branch")o.branch=std::stod(need(i));else if(a=="--turn")o.turn=std::stod(need(i));else if(a=="--void")o.voidChance=std::stod(need(i));
    else if(a=="--yaw")o.yaw=std::stod(need(i));else if(a=="--pitch")o.pitch=std::stod(need(i));else if(a=="--fov")o.fov=std::stod(need(i));else if(a=="--zoom")o.zoom=std::stod(need(i));else if(a=="--aperture")o.aperture=std::stod(need(i));else if(a=="--exposure")o.exposure=std::stod(need(i));
    else if(a=="--mode")o.mode=need(i);else if(a=="--furniture-form")o.furnitureForm=need(i);else if(a=="--output")o.output=need(i);else if(a=="--background")o.background=need(i);else if(a=="--lighting")o.lighting=need(i);else if(a=="--material")o.material=need(i);else if(a=="--light-intensity")o.lightIntensity=std::stod(need(i));else if(a=="--monochrome")o.monochrome=true;else if(a=="--no-ground")o.ground=false;else{std::cerr<<"Unknown option: "<<a<<"\n";return 2;}
  }
  if(o.width<1||o.height<1||o.samples<1||o.bounces<1||o.anchors<1){std::cerr<<"Numeric options must be positive\n";return 2;}
  std::cout<<"Generating seed "<<o.seed<<"...\n";Generator g(o);g.build();
  Bounds world;for(const Box&b:g.boxes)world.include(b);V center=(world.lo+world.hi)*.5,ext=world.hi-world.lo;double radius=.5*length(ext);
  if(o.ground){double y=world.lo.y-.18;g.materials.push_back({o.monochrome?V{.13,.13,.13}:V{.12,.13,.15},.82,0});g.boxes.push_back({{center.x-radius*2.3,y-.08,center.z-radius*2.3},{center.x+radius*2.3,y,center.z+radius*2.3},(int)g.materials.size()-1});}
  Scene scene;scene.boxes=std::move(g.boxes);scene.mats=std::move(g.materials);scene.finish();
  // The HTML generator's positive pitch is an elevated view. In this native
  // Y-up camera that means looking downward, hence the negative Y component.
  double yaw=o.yaw*PI/180,pitch=o.pitch*PI/180;V forward{std::cos(pitch)*std::sin(yaw),-std::sin(pitch),std::cos(pitch)*std::cos(yaw)};
  V cam=center-forward*(radius/(std::tan(o.fov*PI/360))*.76/std::max(.05,o.zoom));V right=unit(cross(forward,{0,1,0})),up=unit(cross(right,forward));
  double aspect=(double)o.width/o.height,tanF=std::tan(o.fov*PI/360),focus=length(center-cam);V lightC=center+V{-radius*.35,radius*1.25,-radius*.15};double lightR=radius*.48;V lightColor{1,.92,.78};
  if(o.lighting=="dramatic"){lightC=center+V{-radius*.9,radius*.65,radius*.25};lightR=radius*.18;lightColor={.72,.82,1};}
  if(o.lighting=="warm"){lightC=center+V{radius*.45,radius*.85,-radius*.6};lightR=radius*.34;lightColor={1,.53,.25};}
  std::vector<uint8_t> rgb((size_t)o.width*o.height*3);std::atomic<int> nextRow{0},done{0};int nt=o.threads>0?o.threads:std::max(1u,std::thread::hardware_concurrency());
  auto worker=[&](int tid){for(;;){int y=nextRow.fetch_add(1);if(y>=o.height)break;for(int x=0;x<o.width;x++){V sum{};RNG rng(((uint64_t)o.seed<<32)^((uint64_t)y*o.width+x)^((uint64_t)tid<<56));for(int s=0;s<o.samples;s++){double px=((x+rng.next())/o.width*2-1)*aspect*tanF,py=(1-(y+rng.next())/o.height*2)*tanF;V dir=unit(forward+right*px+up*py);V origin=cam;if(o.aperture>0){double a=2*PI*rng.next(),rr=o.aperture*radius*std::sqrt(rng.next());V lens=right*(std::cos(a)*rr)+up*(std::sin(a)*rr);origin+=lens;dir=unit(cam+dir*focus-origin);}sum+=trace(scene,{origin,dir},rng,o,lightC,lightR,lightColor);}V c=aces(sum/o.samples,o.exposure);c={std::pow(c.x,1/2.2),std::pow(c.y,1/2.2),std::pow(c.z,1/2.2)};size_t i=((size_t)y*o.width+x)*3;rgb[i]=(uint8_t)std::lround(c.x*255);rgb[i+1]=(uint8_t)std::lround(c.y*255);rgb[i+2]=(uint8_t)std::lround(c.z*255);}done++;}};
  std::cout<<scene.boxes.size()<<" boxes, "<<scene.nodes.size()<<" BVH nodes, "<<nt<<" threads\n";
  std::vector<std::thread> threads;for(int i=0;i<nt;i++)threads.emplace_back(worker,i);
  auto last=std::chrono::steady_clock::now();while(done<o.height){std::this_thread::sleep_for(std::chrono::milliseconds(250));auto now=std::chrono::steady_clock::now();if(now-last>std::chrono::milliseconds(500)){double percent=100.0*done.load()/o.height;std::cout<<"\rRendering "<<std::fixed<<std::setprecision(2)<<percent<<"%"<<std::flush;last=now;}}
  for(auto&t:threads)t.join();std::cout<<"\rRendering 100.00%\nWriting "<<o.output<<"...\n";
  if(!writePNG(o.output,o.width,o.height,rgb)){std::cerr<<"Could not write output\n";return 1;}std::cout<<"Done.\n";return 0;
}
