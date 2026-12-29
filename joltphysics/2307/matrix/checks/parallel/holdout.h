// New 15,000 poses per pair, generated directly from (family, id).
// Inputs are rounded to float before the independent reference is applied.
struct Stream {
    uint64_t state;
    uint32_t next() {
        uint64_t x=(state+=0x9e3779b97f4a7c15ULL);
        x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
        x=(x^(x>>27))*0x94d049bb133111ebULL;
        return uint32_t((x^(x>>31))>>32);
    }
    double unit(){return double(next())*0x1p-32;}
    float dim(){return (4+next()%61)*0x1p-5f;}
    double sign(){return next()&1?1.:-1.;}
};
static Size heldSize(Stream &rng,int k){
    Size s{rng.dim(),rng.dim(),rng.dim(),rng.dim()};
    if(k<5000 && k%5==2) {
        // Ensure exact dyadic 3:4:5 tangency in the XZ plane.
        s.ar=(1+rng.next()%12)*5.f/32;
        s.br=(1+rng.next()%12)*5.f/32;
    }
    return s;
}
static Vec3 heldOffset(Stream &rng,Core c,int k,const char *&kind) {
    const double R=c.radius,H=c.half,A=R+c.dilate,B=H+c.dilate;
    double dx,dz;
    do {dx=2*rng.unit()-1;dz=2*rng.unit()-1;} while(dx*dx+dz*dz>1 || dx*dx+dz*dz<.0001);
    double norm=std::hypot(dx,dz);
    dx/=norm; dz/=norm;
    double rho,y;
    if(k<5000){
        if(k%5<3){
            kind="exact_side";
            const double xs[]={1,0,.6},zs[]={0,1,.8};
            dx=xs[k%5]*rng.sign(); dz=zs[k%5]*rng.sign();
            rho=A; y=H*rng.unit()*.999;
        } else {
            kind="exact_cap";
            rho=R*rng.unit()*.999; y=B;
        }
    } else if(k<10000) {
        double e=rng.sign()*std::ldexp(1.,-int(6+rng.next()%19));
        if(k%5<2){
            kind="near_side";
            rho=A+e; y=H*rng.unit();
        } else if(k%5<4) {
            kind="near_cap";
            rho=R*rng.unit(); y=B+e;
        } else {
            kind="near_rim";
            double s=.05+.90*rng.unit(),t=std::sqrt(1-s*s);
            rho=R+s*(c.dilate+e); y=H+t*(c.dilate+e);
        }
    } else {
        kind="random";
        rho=A*1.25*rng.unit();
        y=B*1.25*rng.unit();
        if(k%4==0) rho*=std::ldexp(1.,-int(1+rng.next()%20));
    }
    return Vec3(float(rho*dx),float(y*rng.sign()),float(rho*dz));
}
