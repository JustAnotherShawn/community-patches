// cutoff <pose 0..6> <count> <seed> <convexradius> <scale> [only index] : all shape pairs that do not touch. The separation distance is set to the exact distance, or -3..3 float steps or
// -0.1..0.1% next to it. Hit or no hit are both fine there, but a hit must have the right depth, direction and points. Reference: certified search in double.
#include "shapes.h"
#include <thread>
#include <atomic>
#include <mutex>
#include <map>
#include <string>
#include <cstdarg>
static bool gTrace=false;
#ifdef PATHS
thread_local std::string gPath;
#endif
static void quiet(const char*f,...){if(!gTrace)return;va_list a;va_start(a,f);vprintf(f,a);va_end(a);printf("\n");}
static const Type kA[]={BOX,BOX,BOX,HULL,TETRA,CYLINDER,CYLINDER,PLATE,NEEDLE,BOX,CAPSULE,TRI,TRI,TRI,TRI,TRI,HULL,CYLINDER,CYLINDER,BOX};
static const Type kB[]={BOX,HULL,TETRA,HULL,TETRA,CYLINDER,BOX,BOX,HULL,CAPSULE,HULL,BOX,HULL,CYLINDER,CAPSULE,TETRA,SPHERE,SPHERE,CAPSULE,CYLINDER};
constexpr int kPairs=20;
static Quat snapRot(Rng&g){ Quat q=Quat::sIdentity(); for(int i=g.n(4);i>0;--i) q=q*Quat::sRotation(i&1?Vec3::sAxisX():(g.n(2)?Vec3::sAxisY():Vec3::sAxisZ()),0.5f*JPH_PI*float(g.n(4))); if(g.n(4)==0) q=q*Quat::sRotation(Vec3::sAxisZ(),0.25f*JPH_PI); return q.Normalized(); }
struct Case { Item A,B; Mat44 ta,tb; float sep; };
static bool make(Case&c,int pose,uint64_t seed,uint64_t i,float cr,float sep,float scale) {
  Rng g{seed*0x9E3779B97F4A7C15ULL+i*0xd2b74407b1ce6e93ULL}; int k=int(i%kPairs); bool snap=pose==1||pose==2||pose==6; float s=scale;
  Type a=kA[k],b=kB[k]; float sa=s,sb=s; if(pose==4) sa=s*g.lg(20,1000); if(pose==5) {sa=s*g.lg(1,10);sb=s*g.lg(0.1f,1);}
  if(!makeItem(c.A,a,g,snap,sa,cr)||!makeItem(c.B,b,g,snap,sb,cr)) return false;
  Quat qa=Quat::sIdentity(),qb; Vec3 p; auto rq=[&]{return Quat(g.pm(),g.pm(),g.pm(),g.pm()+1e-3f).Normalized();};
  if(pose==1||pose==2||pose==6) qb=snapRot(g); else qb=rq();
  if(pose==2) { Vec3 ax=Vec3(g.pm(),g.pm(),g.pm()).NormalizedOr(Vec3::sAxisX()); if(g.n(2)) ax=g.n(2)?Vec3::sAxisX():Vec3::sAxisZ(); qb=(Quat::sRotation(ax,std::exp2(-float(3+g.n(22)))*(g.n(2)?1.f:-1.f))*qb).Normalized(); }
  if(g.n(4)==0) qa=rq();
  if(pose==1||pose==2) p=s*Vec3(float(g.n(33)-16),float(g.n(33)-16),float(g.n(33)-16))/16.0f; else p=s*0.8f*Vec3(g.pm(),g.pm(),g.pm());
  if(pose==2&&g.n(2)) p+=s*std::exp2(-float(4+g.n(20)))*Vec3(g.pm(),g.pm(),g.pm());
  if(pose==6) p=Vec3::sZero()+(g.n(2)?s*float(g.n(17)-8)/8*Vec3::sAxisY():Vec3::sZero()); // concentric, symmetric
  if(pose==3||pose==4) { // resting contact: put B at a chosen signed depth along a random or axis direction
    ref::Body x=c.A.sharp,y=c.B.sharp; place(c.A,Mat44::sRotationTranslation(qa,Vec3::sZero())); place(c.B,Mat44::sRotationTranslation(qb,Vec3::sZero()));
    ref::D3 n=g.n(2)?c.A.sharp.Y:ref::unit(ref::D3{g.pm(),g.pm(),g.pm()+1e-3}); ref::Diff m{c.A.sharp,c.B.sharp};
    double want=s*std::exp2(-double(1+g.n(18)))*(g.n(5)==0?-1:1); double h=m.H(n)-want; ref::D3 v=h*n; // H(n) with B shifted by h*n equals want
    if(pose==4) { ref::D3 t1=ref::unit(ref::cross(n,{0.3,0.5,0.8})),t2=ref::cross(n,t1); v=v+(0.3*g.pm()*sa)*t1+(0.3*g.pm()*sa)*t2; if(a!=BOX&&a!=PLATE&&a!=TRI&&a!=CYLINDER) v=h*n; }
    p=Vec3(float(v.x),float(v.y),float(v.z));
  }
  Mat44 w=Mat44::sIdentity(); if(pose!=1&&pose!=6&&g.n(3)==0) w=Mat44::sRotationTranslation(rq(),Vec3(g.pm(),g.pm(),g.pm())*5*s);
  c.ta=w*Mat44::sRotationTranslation(qa,Vec3::sZero()); c.tb=w*Mat44::sRotationTranslation(qb,p); c.sep=sep<0?(g.n(2)?0.02f*s:s*g.lg(1e-3f,1.0f)):sep*s;
  place(c.A,c.ta); place(c.B,c.tb); return true; }

int main(int argc,char**argv){int pose=atoi(argv[1]);uint64_t n=strtoull(argv[2],0,0),seed=strtoull(argv[3],0,0);float cr=float(atof(argv[4])),scale=float(atof(argv[5]));int64_t only=argc>6?atoll(argv[6]):-1;
  RegisterDefaultAllocator();Factory::sInstance=new Factory();RegisterTypes();JPH::Trace=quiet;
  struct T{long g=0,q=0,hit=0,d1=0,d2=0,a1=0,a5=0,p1=0,miss=0,fh=0,push=0,bad=0;double wd=0,wa=0,wp=0;}tot[2];std::map<std::string,std::array<long,2>> by;std::atomic<uint64_t> next{0};std::mutex mu;
  auto work=[&]{T t[2];std::map<std::string,std::array<long,2>> b2;for(;;){uint64_t b=next.fetch_add(128);if(b>=n)break;for(uint64_t i=b;i<std::min(n,b+128);++i){if(only>=0&&int64_t(i)!=only)continue;Case c;if(!make(c,pose,seed,i,cr,0.0f,scale))continue;double size=min(c.A.size,c.B.size);
     auto rd=ref::certify({c.A.round,c.B.round,{}},1e-7*size,40000);if(rd.hi-rd.lo>1e-6*size||rd.hi>-1e-3*size||rd.hi<-0.5*size)continue;double d=-0.5*(rd.lo+rd.hi);ref::D3 dir=ref::unit(rd.n);Lim L{rd.lo,rd.hi,rd.n},H=(c.A.hasRound||c.B.hasRound)?depthOf(c.A.sharp,c.B.sharp,1e-5*size):L;++t[0].g;
     for(int k=0;k<14;++k)for(int rev=0;rev<2;++rev){float sep=float(d);int m=k<7?0:1;if(m==0){for(int j=0;j<std::abs(k-3);++j)sep=std::nextafter(sep,k<3?0.0f:1e9f);}else sep*=1.0f+1e-3f*float(k-10)/3;
       Res r=query(c.A,c.ta,c.B,c.tb,rev,sep,L,L,1e-7*size);T&z=t[m];++z.q;if(!r.hit){if(sep>d+1e-3*size)++z.miss;continue;}++z.hit;if(sep<d-1e-3*size)++z.fh;double ed=std::abs(r.depth+d)/size;double ca=ref::dot(ref::unit(d3(r.axis)),dir),an=std::acos(std::min(1.0,std::max(-1.0,ca)))*57.29578;
       // the true points are not always unique (parallel faces), so check that they lie on the shapes and are the reported distance apart
       double ep=std::max({ref::len((d3(r.p1)-d3(r.p2))-r.depth*ref::unit(d3(r.axis))),outside(c.A.round,d3(r.p1)),outside(c.B.round,d3(r.p2))})/size;
       {Res r2=query(c.A,c.ta,c.B,c.tb,rev,sep,H,L,1e-5*size);z.bad+=std::max({r2.e[LOW],r2.e[HIGH],r2.e[RESID],r2.e[WITNESS]})>1e-3*size;}z.push+=r.depth>1e-3*size&&d>1e-3*size;z.d1+=ed>1e-3;z.d2+=ed>1e-2;z.a1+=an>1;z.a5+=an>5;z.p1+=ep>1e-2;z.wd=std::max(z.wd,ed);z.wa=std::max(z.wa,an);z.wp=std::max(z.wp,ep);auto&bb=b2[std::string(kTypeName[c.A.type])+"-"+kTypeName[c.B.type]];++bb[1];if(ed>1e-3||an>1)++bb[0];
       if((ed>1e-3||an>1)&&(only>=0||getenv("SHOW"))){std::lock_guard<std::mutex>l(mu);static int s=0;if(s++<30)printf("i %llu k %d rev %d %s-%s size %.4g dist %.9g sep %.9g depth %.6g angle %.3g points %.3g\n",(unsigned long long)i,k,rev,kTypeName[c.A.type],kTypeName[c.B.type],size,d,sep,r.depth,an,ep);} } }}
    std::lock_guard<std::mutex>l(mu);for(int m=0;m<2;++m){T&a=tot[m];T&z=t[m];a.g+=z.g;a.q+=z.q;a.hit+=z.hit;a.d1+=z.d1;a.d2+=z.d2;a.a1+=z.a1;a.a5+=z.a5;a.p1+=z.p1;a.miss+=z.miss;a.fh+=z.fh;a.push+=z.push;a.bad+=z.bad;a.wd=std::max(a.wd,z.wd);a.wa=std::max(a.wa,z.wa);a.wp=std::max(a.wp,z.wp);}for(auto&x:b2)for(int j=0;j<2;++j)by[x.first][j]+=x.second[j];};
  int nt=only>=0?1:(getenv("NT")?atoi(getenv("NT")):8);std::vector<std::thread> th;for(int i=0;i<nt;++i)th.emplace_back(work);for(auto&x:th)x.join();
  for(int m=0;m<2;++m){T&z=tot[m];printf("pose %d r %g scale %g %-22s pairs %6ld queries %8ld hits %7ld | depth off >0.1%% %5ld >1%% %5ld (worst %.2g) direction >1 deg %5ld >5 deg %5ld (worst %.3g) points off >1%% %5ld (%.2g) | clear miss %ld false hit %ld | reported as overlapping %ld | wrong for the sharp shapes too %ld\n",pose,cr,scale,m?"within 0.1%":"within 3 float steps",tot[0].g,z.q,z.hit,z.d1,z.d2,z.wd,z.a1,z.a5,z.wa,z.p1,z.wp,z.miss,z.fh,z.push,z.bad);}
  if(getenv("PAIRS"))for(auto&z:by)if(z.second[0])printf("   %-20s wrong %ld of %ld hits\n",z.first.c_str(),z.second[0],z.second[1]);}
