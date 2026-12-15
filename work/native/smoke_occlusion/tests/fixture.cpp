#include "../world.hpp"
using namespace SmokeOcclusion;
#define CHECK(test) do {if(!(test)) return __LINE__;} while(0)
// Separate entry for a simulated B420 image. Never called by smoke_test.
extern "C" int smoke_calls(Id manager,Id templates,Id token,Id expected) {
    Calls api={0x400000,manager,templates};
    Vec position={1,2,3},rotation={0,0,0};
    Id result=api.spawn(token,&position,&rotation);
    CHECK(result==expected);
    api.restoreChecked(456,123);
    Id found=0;
    CHECK(api.lookup(17,found) && found==expected);
    api.submit(found);
    return 0;
}
static const Id testWorld=9, testMesh=123, renderer=0x10000000;
struct Fake {
    Id base=0x400000,manager=0x110000,templates=0x120000;
    Id objectCursor=4,typeCursor=5,reads=0,creates=0,retires=0,lookups=0;
    bool active=true,failLookup=false,missing=false,badMesh=false,wrongCursor=false;
    struct Record {Id id; Vec pos; bool pending;};
    Record objects[10]={};
    Layer sample={.2f,0,10,2,1,8,{.2f,.2f,.2f},{0,0,0},false,true};
    bool extract(Id token,const Settings& cfg,Profile& p) {
        ++reads;Layer l;
        return token==11 && type0(*this,renderer,0x200000,sample.position,true,l) &&
               estimate(&l,1,cfg,{0,0,0,0,AutoOffset},p)==Ok;
    }
    Id resolve(Vec v){return !missing && v.x==13 && v.y==13.5f && v.z==13 ? testMesh:0;}
    bool owner(Id e){return e==testWorld && active;}
    bool privateMesh(Id id){return id==testMesh && !missing;}
    bool validSelection(Id a,Id b){return a==4 && b==5;}
    void restoreChecked(Id a,Id b){objectCursor=a;typeCursor=b;}
    Id spawn(Id m,const Vec* p,const Vec*) {
        ++creates;
        objects[creates]={creates,*p,false};
        typeCursor=m;objectCursor=wrongCursor?42:creates*0x1000;
        return creates*0x1000;
    }
    bool lookup(Id id,Id& result){
        ++lookups;
        result=objects[id].id?id*0x1000:0;
        return !failLookup;
    }
    void submit(Id address) {++retires;objects[address/0x1000].pending=true;}
    bool read(Id a,Id& out) {
        if(a==0x700000) out=base+0x4ff488;
        else if(a==0x700010) out=1;
        else if(a==0x700014) out=11;
        else if(a==manager+0x20) out=objectCursor;
        else if(a==templates+0x54) out=typeCursor;
        else if(a==0x20009c) out=0x300000;
        else if(a==0x300000) out=renderer+0x21f300;
        else if(a==0x600000) out=base+0x5174d8;
        else if(a>=0x1000 && a<0xa000) {
            switch(a%0x1000) {
            case 0:out=base+0x4fc4c0;break;
            case 4:out=badMesh?0x200:0x713e8702;break;
            case 0x10:out=objects[a/0x1000].id;break;
            case 0x14:out=testMesh;break;
            case 0x28:out=0;break;
            case 0x40:out=0x600000;break;
            default:return false;
            }
        } else return false;
        return true;
    }
    bool read(Id a,unsigned char& out){
        if(a==0x700142)out=0;
        else if(a==0x30006c)out=sample.looping;
        else if(a%0x1000==0x13d)out=0;
        else if(a%0x1000==0x142)out=objects[a/0x1000].pending;
        else return false;
        return true;
    }
    bool read(Id a,Vec& out){
        if(a==0x300018)out=sample.radius;
        else if(a%0x1000==0xb8)out=objects[a/0x1000].pos;
        else return false;
        return true;
    }
    bool read(Id a,float& out){
        switch(a-0x300000) {
        case 0x1d4:out=sample.emit;break;
        case 0x1d8:out=sample.delay;break;
        case 0x84:out=sample.ttl;break;
        case 0x80:out=sample.variation;break;
        case 0x10:out=sample.frequency;break;
        case 0x148:out=sample.size;break;
        default:return false;
        }
        return true;
    }
};
static int profile_tests() {
    const Options automatic={0,0,0,0,AutoOffset};
    Settings cfg;
    Profile p;
    Layer l={.4f,1,60,0,1,8,{.2f,.2f,.2f},{0,0,0},false,true,72};
    CHECK(estimate(&l,1,cfg,automatic,p)==Ok && p.ms==61400 && p.primary==72);
    CHECK(cfg.maxMs==90000 && p.activeMs==59400);
    CHECK(estimate(nullptr,0,cfg,{3000,3000,3000,120000,0},p)==Ok && p.activeMs==90000);
    CHECK(estimate(nullptr,0,cfg,{2999,3000,3000,120000,0},p)==TooSmall);
    CHECK(chooseGrid({67.1f,41.35f,67.1f},3000)==9);
    CHECK(chooseGrid({13,13.5f,13},3000)==4);
    CHECK(chooseGrid({18,8,18},3000)==3);
    CHECK(chooseGrid({4,4,4},4001)==gridCount);
    CHECK(chooseGrid({3,3,3},3000)==10);
    CHECK(chooseGrid({3,3,3},3001)==gridCount);
    l.looping=true;
    CHECK(estimate(&l,1,cfg,automatic,p)==Looping);
    CHECK(estimate(&l,1,cfg,{0,0,0,9000,0},p)==Ok && p.ms==9000 && p.vertical==0);
    CHECK(estimate(nullptr,0,cfg,{8000,5000,8000,5000,-250},p)==Ok &&
          p.primary==ExplicitEffect && p.vertical==-250);
    CHECK(estimate(nullptr,0,cfg,{8000,5000,8000,4000,0},p)==ShortLife);
    const Matrix rot={{0,1,0,0,-1,0,0,0,0,0,1,0,10,0,0,1}};
    const Matrix local={{1,0,0,0,0,1,0,0,0,0,1,0,0,2,3,1}};
    const Matrix world=compose(rot,local);
    Vec q=project(world,{1,2,3});
    CHECK(q.x==2 && q.y==1 && q.z==3 && pos(world).x==8 && pos(world).z==3);
    return 0;
}
extern "C" int smoke_test() {
    int result=profile_tests();
    if(result)return result;
    Fake f;
    Fake& src=f;
    Objects<Fake> engine={f,testWorld};
    const char* names[]={"e_hgr_SmokeGrenade"};
    Controller<2,3> c;
    Settings cfg;
    CHECK(!c.begin(testWorld,cfg));
    cfg.enabled=true;
    CHECK(c.begin(testWorld,cfg));
    CHECK(!c.bind(testWorld,11,"dust",names,1,src) && f.reads==0);
    CHECK(c.bind(testWorld,11,"E_HGR_SMOKEGRENADE",names,1,src));
    CHECK(c.bind(testWorld,11,names[0],names,1,src) && f.reads==1);
    Key a,b;
    CHECK(!identify(f,0x1000,1,a));
    CHECK(identify(f,0x700000,1,a) && identify(f,0x700000,2,b));
    Vec player={0,0,0},edge={0,200,0},far={0,-1,0};
    CHECK(c.start(testWorld,a,0,edge));
    CHECK(!c.start(testWorld,a,500,edge));
    CHECK(!c.start(testWorld-1,b,500,edge));
    CHECK(c.start(testWorld,b,500,player));
    CHECK(!c.needsPosition(999) && c.needsPosition(1000));
    CHECK(c.update(testWorld,999,&player,engine) && !f.creates);
    f.active=false;
    CHECK(!c.update(testWorld,1000,&player,engine) && !f.creates);
    f.active=true;
    CHECK(c.update(testWorld,1000,&player,engine) && f.creates==1);
    CHECK(f.objectCursor==4 && f.typeCursor==5);
    CHECK(c.update(testWorld,1500,&player,engine) && f.creates==2);
    const Id stable=f.lookups;
    for(Id i=0;i<100;++i) CHECK(c.update(testWorld,1500,&player,engine));
    CHECK(f.lookups==stable && f.creates==2);
    CHECK(c.update(testWorld,1510,&far,engine) && f.retires==1);
    CHECK(c.update(testWorld,1520,&player,engine) && f.creates==2);
    f.objects[1].id=0;
    CHECK(c.update(testWorld,1530,&player,engine) && f.creates==3);
    c.clear(testWorld,b);
    f.failLookup=true;
    CHECK(c.update(testWorld,1700,&player,engine) && f.retires==1);
    f.failLookup=false;
    CHECK(c.update(testWorld,1800,&player,engine) && f.retires==2);
    CHECK(c.update(testWorld,11199,&player,engine) && f.retires==2);
    CHECK(!c.needsPosition(11200));
    CHECK(c.update(testWorld,11200,nullptr,engine) && f.retires==3);
    CHECK(!c.update(testWorld,11201,&player,engine,true) && f.retires==3);
    f.objects[2].id=f.objects[3].id=0;
    CHECK(c.update(testWorld,11202,&player,engine,true) && c.tracked()==0);
    CHECK(c.invalidate(testWorld) && !c.update(testWorld,10,&player,engine));
    CHECK(c.begin(testWorld,cfg) && !c.start(testWorld,a,0,edge));
    f.sample.looping=true;
    CHECK(!c.bind(testWorld,11,names[0],names,1,src));
    f.sample.looping=false;f.sample.ttl=1.8f;
    CHECK(!c.bind(testWorld,11,names[0],names,1,src));
    f.sample.ttl=10;f.sample.size=1;
    CHECK(!c.bind(testWorld,11,names[0],names,1,src));
    f.sample.size=8;f.missing=true;
    CHECK(!c.bind(testWorld,11,names[0],names,1,src));
    f.missing=false;
    CHECK(c.bind(testWorld,11,names[0],names,1,src));
    f.badMesh=true;
    CHECK(c.start(testWorld,a,0,edge) && c.update(testWorld,1000,&player,engine));
    CHECK(c.update(testWorld,1001,&player,engine) && f.retires==4);
    f.badMesh=false;f.wrongCursor=true;
    CHECK(c.start(testWorld,b,1002,edge));
    CHECK(!c.update(testWorld,2002,&player,engine) && c.uncertain() && f.objectCursor==42);
    CHECK(f.retires==5 && f.objects[5].pending);
    CHECK(!c.start(testWorld,{11,3,1},2003,edge) && f.creates==5);
    CHECK(c.invalidate(testWorld));
    f.wrongCursor=false; f.objectCursor=4; f.typeCursor=5;
    cfg.radius=50;cfg.delayMs=500;cfg.leadMs=2000;
    CHECK(c.begin(testWorld,cfg));
    f.sample.position={1,0,0};
    CHECK(c.bind(testWorld,11,names[0],names,1,src));
    const Id time=0xffffff00u;
    const Vec axes[3]={{0,1,0},{-1,0,0},{0,0,1}};
    CHECK(c.start(testWorld,a,time,{0,49,0},axes));
    CHECK(c.start(testWorld,b,time,edge));
    CHECK(c.start(testWorld,{11,2,1},time,edge));
    CHECK(!c.start(testWorld,{11,3,1},time,player));
    CHECK(c.update(testWorld,time+499,&player,engine) && f.creates==5);
    CHECK(c.update(testWorld,time+500,&player,engine) && f.creates==6);
    CHECK(f.objects[6].pos.y==50 && f.objects[6].pos.x==0);
    CHECK(c.update(testWorld,time+10199,&player,engine) && f.retires==5);
    f.objects[6].id=77; // same address, changed identity
    CHECK(!c.update(testWorld,time+10200,&player,engine) && f.retires==5 && c.uncertain());
    CHECK(c.invalidate(testWorld));
    cfg.maxMs=2500;
    CHECK(c.begin(testWorld+1,cfg));
    CHECK(!c.start(testWorld,a,0,player) && !c.start(testWorld+1,a,0,player));
    CHECK(c.bind(testWorld+1,11,names[0],names,1,src));
    CHECK(c.start(testWorld+1,a,0,player));
    CHECK(c.needsPosition(2999) && !c.needsPosition(3000));
    return 0;
}

