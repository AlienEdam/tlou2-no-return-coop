#pragma once
#include <array>
#include <cmath>

// Transform conventions and affine interpolation from Method6 r97's owner snapshot
// and native pose presenter. Matrices store the three basis vectors, then XYZ.
namespace standalone::player_math {
using Quaternion=std::array<float,4>;
using Matrix=std::array<float,16>;
struct Pose { std::array<float,4> position{},rotation{}; };
inline constexpr Matrix IdentityMatrix{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
inline Quaternion Multiply(const Quaternion& a,const Quaternion& b) {
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],
        a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
        a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],
        a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
inline std::array<float,4> BlendRotation(std::array<float,4> a,std::array<float,4> b,float t) {
    float dot=0;for(unsigned i=0;i<4;++i)dot+=a[i]*b[i];
    if(dot<0)for(auto& v:b)v=-v;
    float norm=0;for(unsigned i=0;i<4;++i){a[i]+=(b[i]-a[i])*t;norm+=a[i]*a[i];}
    norm=std::sqrt(norm);for(auto& v:a)v/=norm;return a;
}
inline Pose BlendPose(Pose a,const Pose& b,float t) {
    for(unsigned i=0;i<3;++i)a.position[i]+=(b.position[i]-a.position[i])*t;
    a.rotation=BlendRotation(a.rotation,b.rotation,t);return a;
}
inline bool Unit(const std::array<float,4>& q){
    float n{};for(float v:q){if(!std::isfinite(v))return false;n+=v*v;}return n>.98f&&n<1.02f;
}
inline bool ValidMatrix(const Matrix& m,float limit=32){
    for(unsigned j=0;j<16;++j)if(!std::isfinite(m[j])||std::fabs(m[j])>limit)return false;
    return std::fabs(m[3])+std::fabs(m[7])+std::fabs(m[11])<.001f&&std::fabs(m[15]-1)<.001f;
}
inline std::array<float,4> Rotate(const std::array<float,4>& q,const std::array<float,4>& v){
    const std::array<float,4> p{v[0],v[1],v[2],0},inv{-q[0],-q[1],-q[2],q[3]};
    auto r=Multiply(Multiply(q,p),inv);r[3]=1;return r;
}
inline Matrix MatrixFrom(const Pose& p,const std::array<float,3>& scale={1,1,1}){
    Matrix m=IdentityMatrix;
    for(unsigned j=0;j<3;++j){std::array<float,4> axis{};axis[j]=1;const auto v=Rotate(p.rotation,axis);
        for(unsigned k=0;k<3;++k)m[j*4+k]=v[k]*scale[j];}
    for(unsigned j=0;j<3;++j)m[12+j]=p.position[j];return m;
}
inline bool Decompose(const Matrix& m,Pose& p,std::array<float,3>& scale){
    if(!ValidMatrix(m,1000000))return false;
    auto a=m;
    for(unsigned j=0;j<3;++j){
        scale[j]=std::sqrt(m[j*4]*m[j*4]+m[j*4+1]*m[j*4+1]+m[j*4+2]*m[j*4+2]);
        if(scale[j]<.0001f||scale[j]>32)return false;
        for(unsigned k=0;k<3;++k)a[j*4+k]/=scale[j];
    }
    // Fast SRT decomposition; the affine path below handles shear/reflection.
    for(unsigned j=0;j<3;++j)for(unsigned k=j+1;k<3;++k)
        if(std::fabs(a[j*4]*a[k*4]+a[j*4+1]*a[k*4+1]+a[j*4+2]*a[k*4+2])>.002f)return false;
    const float determinant=a[0]*(a[5]*a[10]-a[6]*a[9])-a[4]*(a[1]*a[10]-a[2]*a[9])+a[8]*(a[1]*a[6]-a[2]*a[5]);
    if(determinant<.99f)return false;
    auto& q=p.rotation;const float trace=a[0]+a[5]+a[10];
    if(trace>0){const float s=std::sqrt(trace+1)*2;q={(a[6]-a[9])/s,(a[8]-a[2])/s,(a[1]-a[4])/s,.25f*s};}
    else if(a[0]>a[5]&&a[0]>a[10]){const float s=std::sqrt(1+a[0]-a[5]-a[10])*2;q={.25f*s,(a[4]+a[1])/s,(a[8]+a[2])/s,(a[6]-a[9])/s};}
    else if(a[5]>a[10]){const float s=std::sqrt(1+a[5]-a[0]-a[10])*2;q={(a[4]+a[1])/s,.25f*s,(a[9]+a[6])/s,(a[8]-a[2])/s};}
    else {const float s=std::sqrt(1+a[10]-a[0]-a[5])*2;q={(a[8]+a[2])/s,(a[9]+a[6])/s,.25f*s,(a[1]-a[4])/s};}
    p.position={m[12],m[13],m[14],1};return Unit(q);
}
struct Affine {
    Pose rigid{};
    // QR decomposition: a proper rotation times an upper triangular matrix.
    // Signed Z scale carries reflection; XY/XZ/YZ carry hierarchy shear.
    std::array<float,6> upper{}; // XX, YY, ZZ, XY, XZ, YZ
};
inline bool DecomposeAffine(const Matrix& m,Affine& out){
    if(!ValidMatrix(m,1000000))return false;
    using Axis=std::array<double,3>;
    const auto dot=[](const Axis& a,const Axis& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    const Axis a{m[0],m[1],m[2]},b{m[4],m[5],m[6]},c{m[8],m[9],m[10]};
    const double xx=std::sqrt(dot(a,a));if(xx<.000001)return false;
    Axis x=a;for(auto& v:x)v/=xx;
    const double xy=dot(x,b);Axis y=b;for(unsigned j=0;j<3;++j)y[j]-=x[j]*xy;
    const double yy=std::sqrt(dot(y,y));if(yy<.000001)return false;
    for(auto& v:y)v/=yy;
    const Axis z{x[1]*y[2]-x[2]*y[1],x[2]*y[0]-x[0]*y[2],x[0]*y[1]-x[1]*y[0]};
    const double xz=dot(x,c),yz=dot(y,c),zz=dot(z,c);
    Matrix rotation=IdentityMatrix;
    for(unsigned j=0;j<3;++j){rotation[j]=static_cast<float>(x[j]);rotation[4+j]=static_cast<float>(y[j]);
        rotation[8+j]=static_cast<float>(z[j]);rotation[12+j]=m[12+j];}
    std::array<float,3> unused{};if(!Decompose(rotation,out.rigid,unused))return false;
    out.upper={static_cast<float>(xx),static_cast<float>(yy),static_cast<float>(zz),
        static_cast<float>(xy),static_cast<float>(xz),static_cast<float>(yz)};return true;
}
inline bool RigidRoot(const Matrix& world,Pose& root){
    std::array<float,3> scale{};
    if(Decompose(world,root,scale))return true;
    Affine affine{};
    if(!DecomposeAffine(world,affine)||std::abs(affine.upper[2])<.0001f)return false;
    root=affine.rigid;return true;
}
inline bool UsableRigRoot(const Matrix& world){
    Pose pose{};
    return RigidRoot(world,pose);
}
inline Matrix MatrixFromAffine(const Affine& a){
    const auto r=MatrixFrom(a.rigid);auto m=r;const auto& u=a.upper;
    for(unsigned j=0;j<3;++j){m[j]=r[j]*u[0];m[4+j]=r[j]*u[3]+r[4+j]*u[1];
        m[8+j]=r[j]*u[4]+r[4+j]*u[5]+r[8+j]*u[2];}
    return m;
}
inline bool BlendMatrix(const Matrix& a,const Matrix& b,float t,Matrix& out){
    if(!std::isfinite(t)||t<0||t>1||!ValidMatrix(a,1000000)||!ValidMatrix(b,1000000))return false;
    if(a==b||t==0){out=a;return true;}if(t==1){out=b;return true;}
    Pose x,y;std::array<float,3> sx{},sy{};
    if(Decompose(a,x,sx)&&Decompose(b,y,sy)){
        for(unsigned j=0;j<3;++j)sx[j]=std::lerp(sx[j],sy[j],t);
        out=MatrixFrom(BlendPose(x,y,t),sx);return true;
    }
    Affine ax,ay;
    if(DecomposeAffine(a,ax)&&DecomposeAffine(b,ay)){
        ax.rigid=BlendPose(ax.rigid,ay.rigid,t);
        for(unsigned j=0;j<6;++j)ax.upper[j]=std::lerp(ax.upper[j],ay.upper[j],t);
        out=MatrixFromAffine(ax);if(ValidMatrix(out,1000000))return true;
    }
    // Degenerate bone transforms have no unique rotation. Interpolate only
    // that matrix, preserving affine structure and exact endpoints. Never hold
    // the entire moving character because one extra bone collapses an axis.
    for(unsigned j=0;j<16;++j)out[j]=std::lerp(a[j],b[j],t);
    return true;
}
}
