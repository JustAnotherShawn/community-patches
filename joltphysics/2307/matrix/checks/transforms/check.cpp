// Sphere and sharp cylinder contacts. Usage: check [id] [scale] [order 0|1] [frame 0|1]
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <algorithm>
#include <random>
using namespace JPH;
struct D {
 double x=0,y=0,z=0;
 D operator+(D p)const{return {x+p.x,y+p.y,z+p.z};}
 D operator-(D p)const{return {x-p.x,y-p.y,z-p.z};}
 D operator*(double f)const{return {x*f,y*f,z*f};}
 double len()const{return std::hypot(std::hypot(x,z),y);}
};
static double dot(D a,D b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static D unit(D a){return a*(1./a.len());}
static D cross(D a,D b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static D val(Vec3 p){return {p[0],p[1],p[2]};}
// Signed distance to a solid cylinder. Reduce by axial symmetry to the
// closest point on the side or end segment of a 2D radial half-section.
static double sdf(double R,double H,D p) {
 double u=std::hypot(p.x,p.z),v=std::abs(p.y);
 double side=std::hypot(u-R,v-std::min(v,H));
 double end=std::hypot(u-std::min(u,R),v-H);
 double m=std::min(side,end);
 return u<R&&v<H?-m:m;
}
struct Case {float R,H,r;Vec3 p;const char *kind;};
static Case make(int k){
 std::minstd_rand stream(193313+7919*k);
 stream.discard(4);
 auto u=[&](){return double(stream()-1)/2147483646.;};
 double R=(4+stream()%45)/32.,H=(4+stream()%57)/32.,r=(4+stream()%37)/32.;
 double theta=6.283185307179586*u(),rho=0,y=0;
 // Surface contacts, positive overlap, outside and sub-tolerance offsets.
 const double gaps[]={0,-0.015625,0.015625,0.0009765625,-0.0009765625,0x1p-22,-0x1p-22};
 double gap=k%10<7?gaps[k%10]:-r*(.01+.98*u());
 const char *kind;
 switch(k/2000){
 case 0:{
    kind="rim";double t=.01+1.55*u();
    rho=R+(r+gap)*std::cos(t);y=H+(r+gap)*std::sin(t);break;}
 case 1:
    kind="side";rho=R+r+gap;y=H*.995*u();if(k%10==0)theta=0;break;
 case 2:
    kind="cap";rho=R*.995*u();y=H+r+gap;break;
 case 3:
    kind="axis";rho=k%6?std::ldexp(R,-int(3+stream()%23)):0.;
    y=k%4==0?0.:H*.45*u();break;
 case 4:{
    kind="inside_tie";
    double d=std::min(R,H)*(.1+.8*u());
    rho=R-d;y=H-d+(k%3-1)*0x1p-14;break;}
 default:
    kind="rim_center";rho=R+std::ldexp(2*u()-1,-int(2+stream()%22));
    y=H+std::ldexp(2*u()-1,-int(2+stream()%22));break;
 }
 if(stream()%2)y=-y;
 return {float(R),float(H),float(r),Vec3(float(rho*std::cos(theta)),float(y),float(rho*std::sin(theta))),kind};
}
int main(int argc,char **argv){
 int id=argc>1?atoi(argv[1]):-1,order=argc>3?atoi(argv[3]):-1;
 int choose=argc>4?atoi(argv[4]):-1;
 float scale=argc>2?float(atof(argv[2])):0;
 if(choose< -1 || choose>1 || id< -1 || id>=12000 || order < -1 || order>1 || (scale!=0&&scale!=.25f&&scale!=1&&scale!=4))return 2;
 RegisterDefaultAllocator();Factory::sInstance=new Factory();RegisterTypes();
 puts("id\tscale\trev\tkind\tR\tH\tr\tx\ty\tz\texact\thit\tdepth\tresidual\tcylgap\tspheregap\tclosure\taxisnorm\tnx\tny\tnz\tframe\tinput_drift\tbasis_drift\ttx\tty\ttz\tyx\tyy\tyz");
 for(int k=(id<0?0:id);k<(id<0?12000:id+1);k++){
  Case c=make(k);
  for(int f=0;f<2;f++)if(choose<0||choose==f)
  for(float s:{.25f,1.f,4.f})if(!scale||s==scale){
   float R=c.R*s,H=c.H*s,r=c.r*s;
   // Rigid transforms. Frame 1 also changes the sphere's basis back to
   // identity, which leaves the physical sphere unchanged.
   float ax=f?-.63f-.002f*(k%149):.37f+.003f*(k%131);
   float az=f?1.41f+.002f*(k%181):-.96f+.003f*(k%101);
   float ay=f?-.83f:.47f;
   Quat rot=(Quat::sRotation(Vec3::sAxisZ(),az)*Quat::sRotation(Vec3::sAxisY(),ay)*Quat::sRotation(Vec3::sAxisX(),ax)).Normalized();
   Vec3 t=(f?Vec3(-6.25f,2.f+.125f*(k%19),5.75f):Vec3(1.5f+.0625f*(k%23),-2.25f,.625f))*s;
   Mat44 o=Mat44::sRotationTranslation(rot,t);
   Vec3 p=o*(c.p*s);
   Mat44 m=f?Mat44::sTranslation(p):Mat44::sRotationTranslation(rot,p);
   // Double-precision orthonormal reference keeping the actual cylinder
   // axis. Rotational freedom around that axis cannot change a cylinder.
   D Y=unit(val(o.GetAxisY())),Z=unit(cross(val(o.GetAxisX()),Y)),X=unit(cross(Y,Z));
   double basis=std::max({(X-val(o.GetAxisX())).len(),(Y-val(o.GetAxisY())).len(),(Z-val(o.GetAxisZ())).len()});
   auto direction=[&](D w)->D{return {dot(w,X),dot(w,Y),dot(w,Z)};};
   auto local=[&](Vec3 v){return direction(val(v)-val(o.GetTranslation()));};
   D center=local(m.GetTranslation());
   double drift=(center-val(c.p*s)).len()/s;
   double exact=r-sdf(R,H,center);
   CylinderShape cyl(H,R,0);SphereShape ball(r);cyl.SetEmbedded();ball.SetEmbedded();
   const Shape *a=&cyl,*b=&ball;

   for(int rev=0;rev<2;rev++)if(order<0||rev==order){
    ClosestHitCollisionCollector<CollideShapeCollector> col;
    CollisionDispatch::sCollideShapeVsShape(rev?b:a,rev?a:b,Vec3::sOne(),Vec3::sOne(),rev?m:o,rev?o:m,SubShapeIDCreator(),SubShapeIDCreator(),CollideShapeSettings(),col);
    D n;double mag=0,depth=0,residual=exact,cylgap=0,spheregap=0,closure=0;
    if(col.HadHit()){
     auto contact=rev?col.mHit.Reversed():col.mHit;
     n=direction(val(contact.mPenetrationAxis));mag=n.len();
     if(mag>0)n=n*(1/mag);
     depth=contact.mPenetrationDepth;
     const D move=n*depth,q=local(contact.mContactPointOn1),w=local(contact.mContactPointOn2);
     residual=r-sdf(R,H,center+move);
     cylgap=std::abs(sdf(R,H,q));
     spheregap=std::abs((w-center).len()-r);
     closure=(w+move-q).len();
    }
    printf("%d\t%g\t%d\t%s\t%g\t%g\t%g\t%.17g\t%.17g\t%.17g\t%.17g\t%d\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%d\t%.17g\t%.17g\t%g\t%g\t%g\t%.17g\t%.17g\t%.17g\n",
     k,s,rev,c.kind,c.R,c.H,c.r,center.x/s,center.y/s,center.z/s,exact/s,int(col.HadHit()),depth/s,residual/s,cylgap/s,spheregap/s,closure/s,mag/s,n.x,n.y,n.z,f,drift,basis,t[0]/s,t[1]/s,t[2]/s,Y.x,Y.y,Y.z);
   }
  }
 }
 UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
