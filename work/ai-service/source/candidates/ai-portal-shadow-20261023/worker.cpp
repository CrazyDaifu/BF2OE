// Independent portal graph shadow. No game pointers, native ABI, or path commit.
// Binary32 inputs widened to binary64; midpoint, distance, slope use double.
// h=0. Each directed departure edge is a distinct arrival state. Exact native
// FP rounding, filters, tie policy, terminal behavior remain unproven.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <queue>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
struct Vec {double x,y,z;};
struct Polygon {uint8_t degree,material;uint16_t region;uint32_t first;Vec normal;};
struct Portal {uint32_t from,to,ordinal;Vec p;};
struct Job {uint64_t id,generation;uint32_t start,goal,xyz[6],config2c,config30,flag34,slope_mode;};
struct Graph {uint64_t generation;std::vector<Polygon> polys;std::vector<Vec> vertices;std::vector<uint32_t> indices,neighbors,offsets;std::vector<float> costs;std::vector<Portal> portals;};
struct Result {std::string status;double cost=0;uint64_t expansions=0,hash=14695981039346656037ull;std::vector<uint32_t> path,steps;};
template<class T>T read(std::ifstream&in){T x{};if(!in.read(reinterpret_cast<char*>(&x),sizeof(x)))throw std::runtime_error("truncated input");return x;}
Vec readvec(std::ifstream&in){Vec v{read<float>(in),read<float>(in),read<float>(in)};if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))throw std::runtime_error("nonfinite geometry");return v;}
double length(Vec a,Vec b){const double x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return std::sqrt(x*x+y*y+z*z);}
double edge_cost(const Graph&g,const Job&j,uint32_t current,uint32_t next,Vec from,Vec to){
 const double dist=length(from,to),c=g.costs[g.polys[current].material];double result=dist*c;
 // Experimental reproduction of a local mathematical expression only. The
 // terminal segment's next normal is chosen as goal polygon normal by model.
 if(j.slope_mode==1 && (j.flag34&255)!=0 && dist>=0.25){
  const Vec n=g.polys[current].normal,m=g.polys[next].normal;
  const double a=std::max(0.0,5*n.y-4),d=std::max(0.0,5*(n.x*m.x+n.y*m.y+n.z*m.z)-4);
  const double x=4-3*a*a,y=2-d*d;result=dist*c*x*x+y*y;
 }
 if(!std::isfinite(result)||result<0)throw std::runtime_error("nonfinite or negative computed edge");return result;
}
void hashword(Result&r,uint32_t x){for(unsigned i=0;i<4;++i){r.hash^=(x>>(i*8))&255;r.hash*=1099511628211ull;}}
Result solve(const Graph&g,const Job&j){Result r;
 if(j.config2c||j.config30){r.status="unsupported_config";return r;}
 if(j.slope_mode>1){r.status="unsupported_slope_mode";return r;}
 if(j.start>=g.polys.size()||j.goal>=g.polys.size()){r.status="invalid_id";return r;}
 float raw[6];for(unsigned k=0;k<6;++k){std::memcpy(&raw[k],&j.xyz[k],4);if(!std::isfinite(raw[k])){r.status="invalid_xyz";return r;}}
 if(g.costs[g.polys[j.start].material]<0||g.costs[g.polys[j.goal].material]<0){r.status="blocked";return r;}
 const Vec start{raw[0],raw[1],raw[2]},goal{raw[3],raw[4],raw[5]};const double inf=std::numeric_limits<double>::infinity();
 std::vector<double> dist(g.portals.size()+1,inf);std::vector<uint32_t> prev(g.portals.size()+1,UINT32_MAX);
 struct Item{double d;uint32_t state;};struct Greater{bool operator()(Item a,Item b)const{return a.d!=b.d?a.d>b.d:a.state>b.state;}};
 std::priority_queue<Item,std::vector<Item>,Greater> queue;dist[0]=0;queue.push({0,0});double best=inf;uint32_t beststate=UINT32_MAX;
 while(!queue.empty()){
  const Item item=queue.top();queue.pop();if(item.d!=dist[item.state])continue;if(item.d>best)break;++r.expansions;
  const uint32_t current=item.state?g.portals[item.state-1].to:j.start;const Vec point=item.state?g.portals[item.state-1].p:start;
  if(current==j.goal){const double total=item.d+edge_cost(g,j,current,j.goal,point,goal);if(total<best||(total==best&&item.state<beststate)){best=total;beststate=item.state;}}
  for(uint32_t k=g.offsets[current];k<g.offsets[current+1];++k){const Portal&p=g.portals[k];if(p.to==UINT32_MAX||g.costs[g.polys[p.to].material]<0)continue;
   const double next=item.d+edge_cost(g,j,current,p.to,point,p.p);if(!std::isfinite(next))throw std::runtime_error("path cost overflow");const uint32_t state=k+1;
   if(next<dist[state]){dist[state]=next;prev[state]=item.state;queue.push({next,state});}
  }
 }
 if(beststate==UINT32_MAX){r.status="disconnected";return r;}
 r.status="found";r.cost=best;
 for(uint32_t s=beststate;s;s=prev[s]){if(s==UINT32_MAX||r.steps.size()>g.portals.size())throw std::runtime_error("predecessor chain");r.steps.push_back(s-1);}
 std::reverse(r.steps.begin(),r.steps.end());r.path.push_back(j.start);hashword(r,j.start);
 for(uint32_t k:r.steps){const auto&p=g.portals[k];r.path.push_back(p.to);hashword(r,p.from);hashword(r,p.ordinal);hashword(r,p.to);}return r;
}
int main(int argc,char**argv){try{
 if(argc!=3)throw std::runtime_error("usage: worker.exe input.bin threads(1..64)");const unsigned threads=static_cast<unsigned>(std::stoul(argv[2]));if(!threads||threads>64)throw std::runtime_error("thread range");
 std::ifstream in(argv[1],std::ios::binary);char magic[8];if(!in.read(magic,8)||std::memcmp(magic,"PASTAR01",8))throw std::runtime_error("bad magic");
 const uint32_t np=read<uint32_t>(in),nv=read<uint32_t>(in),ni=read<uint32_t>(in),nn=read<uint32_t>(in),nc=read<uint32_t>(in),nj=read<uint32_t>(in);
 Graph g;g.generation=read<uint64_t>(in);if(!np||np>2000000||!nv||nv>4000000||ni>20000000||nn>20000000||!nc||nc>256||nj>100000)throw std::runtime_error("size bounds");
 g.polys.resize(np);for(auto&p:g.polys){p.degree=read<uint8_t>(in);p.material=read<uint8_t>(in);p.region=read<uint16_t>(in);p.first=read<uint32_t>(in);p.normal=readvec(in);if(!p.degree||p.material>=nc||uint64_t(p.first)+p.degree>ni||uint64_t(p.first)+p.degree>nn)throw std::runtime_error("polygon range/material");}
 g.vertices.resize(nv);for(auto&v:g.vertices)v=readvec(in);
 g.indices.resize(ni);for(auto&x:g.indices){x=read<uint32_t>(in);if(x>=nv)throw std::runtime_error("vertex index");}
 g.neighbors.resize(nn);for(auto&x:g.neighbors){x=read<uint32_t>(in);if(x!=UINT32_MAX&&x>=np)throw std::runtime_error("neighbor index");}
 g.costs.resize(nc);for(auto&x:g.costs){x=read<float>(in);if(!std::isfinite(x))throw std::runtime_error("nonfinite cost");}
 g.offsets.push_back(0);for(uint32_t i=0;i<np;++i){const auto&p=g.polys[i];for(uint32_t ordinal=0;ordinal<p.degree;++ordinal){Vec a=g.vertices[g.indices[p.first+ordinal]],b=g.vertices[g.indices[p.first+(ordinal+1)%p.degree]];g.portals.push_back({i,g.neighbors[p.first+ordinal],ordinal,{(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5}});}if(g.portals.size()>20000000)throw std::runtime_error("portal count");g.offsets.push_back(static_cast<uint32_t>(g.portals.size()));}
 std::vector<Job> jobs(nj);for(auto&j:jobs){j.id=read<uint64_t>(in);j.generation=read<uint64_t>(in);j.start=read<uint32_t>(in);j.goal=read<uint32_t>(in);for(auto&x:j.xyz)x=read<uint32_t>(in);j.config2c=read<uint32_t>(in);j.config30=read<uint32_t>(in);j.flag34=read<uint32_t>(in);j.slope_mode=read<uint32_t>(in);}if(in.peek()!=EOF)throw std::runtime_error("trailing bytes");
 std::vector<Result> results(nj);std::atomic<size_t> next{0};std::atomic<bool> failed{false};std::vector<std::thread> pool;auto begin=std::chrono::steady_clock::now();
 try{for(unsigned t=0;t<threads;++t)pool.emplace_back([&]{try{for(;;){auto i=next.fetch_add(1);if(i>=jobs.size())break;results[i]=solve(g,jobs[i]);}}catch(...){failed=true;}});}catch(...){for(auto&t:pool)t.join();throw;}
 for(auto&t:pool)t.join();if(failed)throw std::runtime_error("worker calculation failed");double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
 std::cout.precision(17);std::cout<<"{\"schema\":1,\"algorithm\":\"portal-shadow-h0-double\",\"actual_threads\":"<<threads<<",\"host_wall_ms\":"<<ms<<",\"graph_generation\":"<<g.generation<<",\"results\":[";
 for(size_t i=0;i<jobs.size();++i){if(i)std::cout<<',';const auto&j=jobs[i];const auto&r=results[i];std::cout<<"{\"request_id\":"<<j.id<<",\"generation\":"<<j.generation<<",\"start\":"<<j.start<<",\"goal\":"<<j.goal<<",\"config2c\":"<<j.config2c<<",\"config30\":"<<j.config30<<",\"flag34\":"<<j.flag34<<",\"slope_mode\":"<<j.slope_mode<<",\"xyz_bits\":[";for(unsigned k=0;k<6;++k){if(k)std::cout<<',';std::cout<<j.xyz[k];}
  std::cout<<"],\"status\":\""<<r.status<<"\",\"expansions\":"<<r.expansions<<",\"cost\":"<<r.cost<<",\"path_hash\":\""<<r.hash<<"\",\"polygon_path\":[";for(size_t k=0;k<r.path.size();++k){if(k)std::cout<<',';std::cout<<r.path[k];}
  std::cout<<"],\"portal_steps\":[";for(size_t k=0;k<r.steps.size();++k){if(k)std::cout<<',';const auto&p=g.portals[r.steps[k]];std::cout<<"{\"polygon\":"<<p.from<<",\"ordinal\":"<<p.ordinal<<",\"destination\":"<<p.to<<'}';}std::cout<<"]}";
 }std::cout<<"]}\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
