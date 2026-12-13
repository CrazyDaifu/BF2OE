#include "../src/batch_math_capture.hpp"
#include <map>
#include <cassert>
#include <cstdio>
#include <type_traits>
using namespace hudbatchmath;
struct Memory{std::map<uint32_t,uint32_t> m;bool operator()(uint32_t p,uint32_t& v){auto i=m.find(p);if(i==m.end())return false;v=i->second;return true;}
 void f(uint32_t p,float x){uint32_t b;std::memcpy(&b,&x,4);m[p]=b;}
 void matrix(uint32_t p,const hudmath::Matrix& x){for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)f(p+16*i+4*j,x[i][j]);}};
int main(){Memory m;const uint32_t b=0x10000000,r=0x20000000,k=0x21000000;
 m.m[r]=b+0x1e0468;m.m[r+0xf8]=k;m.m[k]=b+0x21c968;m.m[k+0x18]=1;m.m[k+0x428]=0;
 m.f(k+0x28,.01f);m.f(k+0x2c,1);m.f(k+0x34,800);m.f(k+0x38,600);
 auto w=hudmath::identity(),v=w,p=w;w[1][1]=-1;p[0][0]=2.f/800;p[1][1]=2.f/600;p[3][2]=-.01f;
 m.matrix(k+0x3c,w);m.matrix(k+0x13c,p);m.matrix(b+0x247b18,v);
 Source s;assert(captureSource(m,b,r,1,s));assert(s.world==w&&s.view==v&&s.projection==p);
 Source bad;assert(!captureSource(m,0xfffffff0,r,1,bad));assert(!captureSource(m,b,r,0,bad));
 auto save=m.m[k+0x428];m.m.erase(k+0x428);assert(!captureSource(m,b,r,1,bad));assert(!bad.camera);m.m[k+0x428]=save;
 // Actual layout receipts, including this diagnostic's owned Entry detour.
 const uint32_t exe=0x400000,hook=0x30000000;std::map<uint32_t,uint32_t> bytes;
 auto byte=[&](uint32_t p,uint32_t& v){auto i=bytes.find(p);if(i==bytes.end())return false;v=i->second;return true;};
 const uint32_t va[]={0x77d178,0x77d1ec,0x82d315,0x82d386,0x7c1e6e,0x7ad488,0x752b53,0x752b91};
 const unsigned sizes[]={6,6,5,5,5,5,7,7};
 const unsigned char data[][7]={{0xd9,0x86,0x80,7,0,0},{0xd9,0x86,0x80,7,0,0},{0x8b,3,0x52,0x8b,0xcb},{0x8b,0x16,0x53,0x8b,0xce},{0x8b,0x45,0x10,0xd9,0},{0x68,0,0,0x48,0x44},{0xc7,0x45,0xc,0,0,0x48,0x44},{0xc7,0x45,0xf8,0,0,0xc8,0xc3}};
 for(unsigned i=0;i<8;++i)for(unsigned j=0;j<sizes[i];++j)bytes[va[i]+j]=data[i][j];
 m.m[0x937820]=0x8358b0;m.m[0x937824]=0x8358f0;m.m[0x937828]=0x835940;
 s.domainSites=captureNativeLayoutSites(m,byte,exe,hook);assert(s.domainSites==NativeDomainMask);
 bytes[0x82d386]=0xe9;m.m[0x82d387]=hook-(0x82d386+5);assert(captureNativeLayoutSites(m,byte,exe,hook)==NativeDomainMask);
 m.m[0x82d387]++;assert(captureNativeLayoutSites(m,byte,exe,hook)!=NativeDomainMask);m.m[0x82d387]--;
 bytes[0x77d178]=0xe9;assert(captureNativeLayoutSites(m,byte,exe,hook)!=NativeDomainMask);bytes[0x77d178]=0xd9;
 Emission e;e.observe(7,0,6,&s);e.observe(7,6,9,&s);assert(e.valid);
 DrawEvidence d;assert(certify(e,7,9,&s,d).reason==Reason::ViewportMissing);
 d.viewportObserved=true;d.target=12;d.width=d.targetWidth=1920;d.height=d.targetHeight=1080;
 assert(certify(e,7,9,&s,d)); // B does not depend on old effect binding
 d.bindingObserved=true;bad=s;bad.domainSites=0;Emission noDomain;noDomain.observe(7,0,6,&bad);assert(certify(noDomain,7,6,&bad,d).reason==Reason::LayoutMissing);
 d.layoutObserved=true;d.layoutState=1;d.boundWorld=w;d.boundView=v;d.boundProjection=p;
 assert(certify(e,7,9,&s,d)); // Unknown old shader semantics is not a B blocker
 d.semantics=hudmath::Semantics::HadamardWorldViewProjectionRowVector;
 auto c=certify(e,7,9,&s,d);assert(c);assert(std::fabs(c.rows[0][0]*960-1.8)<1e-6);
 assert(certify(e,8,9,&s,d).reason==Reason::GenerationMismatch);assert(certify(e,7,6,&s,d).reason==Reason::GenerationMismatch);
 bad=s;bad.camera++;assert(certify(e,7,9,&bad,d).reason==Reason::EmissionChanged);
 bad=s;bad.world[0][0]=.75f;assert(certify(e,7,9,&bad,d).reason==Reason::EmissionChanged);
 d.boundWorld[0][0]=2;assert(certify(e,7,9,&s,d));d.boundWorld=w;
 d.layoutState=2;assert(certify(e,7,9,&s,d)); // Raw native-domain receipt, not injected flags, controls Bd.layoutState=1;
 e.observe(7,9,12,nullptr);assert(!e.valid);e.observe(7,12,15,&s);assert(!e.valid);e.observe(8,0,6,&s);assert(e.valid);
 e.observe(8,9,12,&s);assert(!e.valid);e.observe(9,0,6,&s);assert(e.valid);
 bad=s;bad.dirty=1;e.observe(10,0,6,&bad);assert(!e.valid);
 Recorder recorder;recorder.record(2,7,&s,d,c);assert(recorder.counts[0]==1&&recorder.admittedFields[2].present);recorder.record(2,8,&s,d,c);assert(recorder.first[0].generation==7&&recorder.counts[0]==2);
 static_assert(std::is_trivially_copyable<Source>::value&&std::is_trivially_copyable<Emission>::value&&std::is_trivially_copyable<DrawEvidence>::value&&std::is_trivially_copyable<Certificate>::value&&std::is_trivially_copyable<Recorder>::value,"protocol types");
 puts("PASS batch math: actual memory reads, interval continuity, delayed source, native layout receipts, old-effect independence, missing viewport/domain, bounded recorder, target rows");
}
