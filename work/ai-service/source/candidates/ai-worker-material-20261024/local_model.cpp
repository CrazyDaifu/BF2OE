// Native-shape policy shadow. No game pointers or live path commit.
// Binary32 portal points match prepared nodes; distance/slope use double.
// Shared polygon nodes, f=g+h, goal discovery stop, newf+.5<oldf.
// GLOBAL MIN F/FIFO is a model policy: native two-tier frontier is not cloned.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <intrin.h>
#include <mutex>
#include <limits>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <memory>
#include "prepared_core.hpp"
#include <fcntl.h>
#include <io.h>
#include "../ai-worker-transport-20261024/worker_execution_observation.hpp"
struct Vec {double x,y,z;};
struct Polygon {uint8_t degree,material;uint16_t region;uint32_t first;Vec normal;};
struct Portal {uint32_t from,to,ordinal;Vec p;};
struct Job {uint64_t id,generation;uint32_t start,goal,xyz[6],config2c,config30,flag34,slope_mode;bool owned_sets=false;std::vector<uint32_t> alternate_goals,allowed_regions;prepared::MaterialOverrides material_overrides;};
struct Graph {uint64_t generation;std::vector<Polygon> polys;std::vector<Vec> vertices;std::vector<uint32_t> indices,neighbors,offsets;std::vector<float> costs;std::vector<Portal> portals;};
struct Result {std::string status,terminal_reason,prepared_status="not_found";uint32_t terminal_polygon=UINT32_MAX;double cost=0;uint64_t expansions=0,updates=0,reopens=0,hash=14695981039346656037ull,finished_tsc=0;uint32_t finished_aux=0;std::vector<uint32_t> path,steps,prepared_words;};
template<class T>T read(std::istream&in){T x{};if(!in.read(reinterpret_cast<char*>(&x),sizeof(x)))throw std::runtime_error("truncated input");return x;}
Vec readvec(std::istream&in){Vec v{read<float>(in),read<float>(in),read<float>(in)};if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))throw std::runtime_error("nonfinite geometry");return v;}
double length(Vec a,Vec b){const double x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return std::sqrt(x*x+y*y+z*z);}
uint32_t material(const Graph&g,const Job&j,uint32_t id){return prepared::material(id,g.polys.at(id).material,&j.material_overrides);}
double edge_cost(const Graph&g,const Job&j,uint32_t current,uint32_t next,Vec from,Vec to){
 const double c=g.costs[material(g,j,current)];if(c<0)return -1.0;
 const double dist=length(from,to);double result=dist*c;
 // Binary64 approximation of a local expression, not x87 equivalence.
 if(j.slope_mode==1 && (j.flag34&255)!=0 && dist>=0.25){
  const Vec n=g.polys[current].normal,m=g.polys[next].normal;
  const double a=std::max(0.0,5*n.y-4),d=std::max(0.0,5*(n.x*m.x+n.y*m.y+n.z*m.z)-4);
  const double x=4-3*a*a,y=2-d*d;result=dist*c*x*x+y*y;
 }
 if(!std::isfinite(result)||result<0)throw std::runtime_error("nonfinite or negative computed edge");return result;
}
void hashword(Result&r,uint32_t x){for(unsigned i=0;i<4;++i){r.hash^=(x>>(i*8))&255;r.hash*=1099511628211ull;}}
Result solve(const Graph&g,const Job&j){Result r;
 if(!j.owned_sets&&(j.config2c||j.config30)){r.status="unsupported_config";return r;}
 if((!j.config2c&&!j.alternate_goals.empty())||(!j.config30&&!j.allowed_regions.empty())){r.status="invalid_owned_config";return r;}
 if(j.slope_mode>1){r.status="unsupported_slope_mode";return r;}
 if(j.start>=g.polys.size()||j.goal>=g.polys.size()){r.status="invalid_id";return r;}
 float raw[6];for(unsigned k=0;k<6;++k){std::memcpy(&raw[k],&j.xyz[k],4);if(!std::isfinite(raw[k])){r.status="invalid_xyz";return r;}}
 const Vec start{raw[0],raw[1],raw[2]},goal{raw[3],raw[4],raw[5]};
 if(j.start==j.goal){r.status="found";r.path.push_back(j.start);r.terminal_polygon=j.start;r.terminal_reason="same_polygon";hashword(r,j.start);return r;}
 if(g.costs[material(g,j,j.goal)]<0&&j.alternate_goals.empty()){
  // A current-snapshot certificate only. The game owner must recheck the live
  // goal material, selected cost and request identity before an early failure.
  // Same-polygon, invalid input and owned-config branches remain above/distinct.
  if(!j.config2c&&!j.config30){r.status="negative_goal";r.terminal_reason="negative_goal";r.terminal_polygon=j.goal;r.cost=g.costs[material(g,j,j.goal)];}
  else r.status="blocked";
  return r;
 }
 struct Node{
  double g=0,f=0;
  Vec point{};
  uint32_t parent=UINT32_MAX,portal=UINT32_MAX,version=0;
  uint16_t epoch=0;
  bool closed=false,visited=false;
 };
 static_assert(sizeof(Node)==56);
 // A pool thread solves one job at a time, across immutable graph contexts.
 // Bound retained storage to 3.5 MiB. Oversized jobs own their array even on failure.
 constexpr size_t retain_limit=65536;
 static thread_local std::vector<Node> cache;
 static thread_local uint16_t epoch=0;
 const size_t count=g.polys.size();
 std::vector<Node> transient;
 if(count>cache.size())std::vector<Node>().swap(cache);
 auto&nodes=count>retain_limit?transient:cache;
 if(nodes.empty())nodes.resize(count);
 if(++epoch==0){
  // A later job can revisit the tail of a larger graph.
  for(auto&node:nodes)node.epoch=0;
  epoch=1;
 }
 struct Item{double f;uint64_t serial;uint32_t poly,version;};struct Greater{bool operator()(Item a,Item b)const{return a.f!=b.f?a.f>b.f:a.serial>b.serial;}};
 std::priority_queue<Item,std::vector<Item>,Greater> queue;uint64_t serial=0;
 nodes[j.start]=Node{};
 nodes[j.start].epoch=epoch;
 nodes[j.start].point=start;nodes[j.start].f=length(start,goal);queue.push({nodes[j.start].f,serial++,j.start,0});bool found=false;
 while(!queue.empty()&&!found){auto item=queue.top();queue.pop();Node&current=nodes[item.poly];if(current.closed||item.version!=current.version)continue;++r.expansions;
  for(uint32_t k=g.offsets[item.poly];k<g.offsets[item.poly+1];++k){const Portal&p=g.portals[k];if(p.to==UINT32_MAX||g.costs[material(g,j,p.to)]<0)continue;
   if(j.config30&&std::find(j.allowed_regions.begin(),j.allowed_regions.end(),g.polys[p.to].region)==j.allowed_regions.end())continue;
   if(p.to==current.parent||p.to==j.start)continue;
   Node&candidate=nodes[p.to];const bool newly_seen=candidate.epoch!=epoch;const double edge=edge_cost(g,j,item.poly,p.to,current.point,p.p);
   // D8E40 returns the edge itself when <=0; it does not add parent.g.
   const double newg=edge>0?current.g+edge:edge;const double newf=newg+length(p.p,goal);if(!std::isfinite(newf))throw std::runtime_error("path cost overflow");
   if(!newly_seen&&!(newf+0.5<candidate.f))continue;
   if(newly_seen){
    candidate.epoch=epoch;
    candidate.version=0;
    candidate.visited=false;
   }else{
    ++r.updates;
    if(candidate.closed)++r.reopens;
   }
   candidate.closed=false;candidate.g=newg;candidate.f=newf;candidate.point=p.p;candidate.parent=item.poly;candidate.portal=k;++candidate.version;
   if(newly_seen&&(p.to==j.goal||std::find(j.alternate_goals.begin(),j.alternate_goals.end(),p.to)!=j.alternate_goals.end())){r.cost=newg+edge_cost(g,j,item.poly,p.to,p.p,goal);r.terminal_polygon=p.to;r.terminal_reason=p.to==j.goal?"goal":"alternate_goal";found=true;break;}
   queue.push({newf,serial++,p.to,candidate.version});
  }
  current.closed=true;
 }
 if(!found){r.status="disconnected";return r;}
 r.status="found";
 for(uint32_t p=r.terminal_polygon;p!=j.start;p=nodes[p].parent){if(p==UINT32_MAX||nodes[p].visited){r.status="model_parent_cycle";r.path.clear();r.steps.clear();r.cost=0;r.terminal_polygon=UINT32_MAX;r.terminal_reason.clear();return r;}nodes[p].visited=true;r.steps.push_back(nodes[p].portal);}
 std::reverse(r.steps.begin(),r.steps.end());r.path.push_back(j.start);hashword(r,j.start);
 for(uint32_t k:r.steps){const auto&p=g.portals[k];r.path.push_back(p.to);hashword(r,p.from);hashword(r,p.ordinal);hashword(r,p.to);}return r;
}
struct Stamp {uint64_t tsc;uint32_t aux;};
Stamp stamp(){unsigned aux=0;const uint64_t t=__rdtscp(&aux);_mm_lfence();return {t,aux};}
void require_clock(){int regs[4];__cpuid(regs,static_cast<int>(0x80000000u));if(static_cast<unsigned>(regs[0])<0x80000001u)throw std::runtime_error("RDTSCP unavailable");__cpuid(regs,static_cast<int>(0x80000001u));if(!(regs[3]&(1<<27)))throw std::runtime_error("RDTSCP unavailable");}
Job readjob(std::istream&in){Job j;j.id=read<uint64_t>(in);j.generation=read<uint64_t>(in);j.start=read<uint32_t>(in);j.goal=read<uint32_t>(in);for(auto&x:j.xyz)x=read<uint32_t>(in);j.config2c=read<uint32_t>(in);j.config30=read<uint32_t>(in);j.flag34=read<uint32_t>(in);j.slope_mode=read<uint32_t>(in);return j;}
void readsets(std::istream&in,Job&j){
 const auto na=read<uint32_t>(in),nr=read<uint32_t>(in);if(na>1000000||nr>65536)throw std::runtime_error("owned set count bounds");
 j.owned_sets=true;j.alternate_goals.resize(na);j.allowed_regions.resize(nr);
 for(auto&x:j.alternate_goals)x=read<uint32_t>(in);
 for(auto&x:j.allowed_regions){x=read<uint32_t>(in);if(x>65535)throw std::runtime_error("allowed region is not uint16");}
}
void read_material_overrides(std::istream&in,Job&j,const Graph&g){
 const auto count=read<uint32_t>(in);if(count>2)throw std::runtime_error("material override count");
 j.material_overrides.reserve(count);uint32_t previous=0;
 for(uint32_t i=0;i<count;++i){
  prepared::MaterialOverride patch{read<uint32_t>(in),read<uint32_t>(in),read<uint32_t>(in)};
  if(patch.polygon>=g.polys.size()||patch.after>=g.costs.size()||patch.before!=g.polys[patch.polygon].material||patch.before==patch.after||
    (patch.polygon!=j.start&&patch.polygon!=j.goal)||(i&&patch.polygon<=previous))throw std::runtime_error("material override identity/order/bounds");
  previous=patch.polygon;j.material_overrides.push_back(patch);
 }
}
std::vector<Job> load(std::istream&in,Graph&g){
char magic[8];if(!in.read(magic,8)||std::memcmp(magic,"PASTAR01",8))throw std::runtime_error("bad magic");
 const uint32_t np=read<uint32_t>(in),nv=read<uint32_t>(in),ni=read<uint32_t>(in),nn=read<uint32_t>(in),nc=read<uint32_t>(in),nj=read<uint32_t>(in);
 g=Graph{};g.generation=read<uint64_t>(in);if(!np||np>2000000||!nv||nv>4000000||ni>20000000||nn>20000000||!nc||nc>256||nj>100000)throw std::runtime_error("size bounds");
 g.polys.resize(np);for(auto&p:g.polys){p.degree=read<uint8_t>(in);p.material=read<uint8_t>(in);p.region=read<uint16_t>(in);p.first=read<uint32_t>(in);p.normal=readvec(in);if(!p.degree||p.material>=nc||uint64_t(p.first)+p.degree>ni||uint64_t(p.first)+p.degree>nn)throw std::runtime_error("polygon range/material");}
 g.vertices.resize(nv);for(auto&v:g.vertices)v=readvec(in);
 g.indices.resize(ni);for(auto&x:g.indices){x=read<uint32_t>(in);if(x>=nv)throw std::runtime_error("vertex index");}
 g.neighbors.resize(nn);for(auto&x:g.neighbors){x=read<uint32_t>(in);if(x!=UINT32_MAX&&x>=np)throw std::runtime_error("neighbor index");}
 g.costs.resize(nc);for(auto&x:g.costs){x=read<float>(in);if(!std::isfinite(x))throw std::runtime_error("nonfinite cost");}
 g.offsets.push_back(0);for(uint32_t i=0;i<np;++i){const auto&p=g.polys[i];for(uint32_t ordinal=0;ordinal<p.degree;++ordinal){Vec a=g.vertices[g.indices[p.first+ordinal]],b=g.vertices[g.indices[p.first+(ordinal+1)%p.degree]];g.portals.push_back({i,g.neighbors[p.first+ordinal],ordinal,{prepared::portal_midpoint(a.x,b.x),prepared::portal_midpoint(a.y,b.y),prepared::portal_midpoint(a.z,b.z)}});}if(g.portals.size()>20000000)throw std::runtime_error("portal count");g.offsets.push_back(static_cast<uint32_t>(g.portals.size()));}

 std::vector<Job> jobs(nj);for(auto&j:jobs)j=readjob(in);if(in.peek()!=EOF)throw std::runtime_error("trailing bytes");return jobs;
}
static constexpr uint32_t PREPARED_BASE=0x10000;
static const prepared::Geometry* prepared_geometry=nullptr;
std::unique_ptr<prepared::Geometry> load_prepared_geometry(const std::filesystem::path& path){
 std::ifstream file(path,std::ios::binary);std::vector<unsigned char> raw((std::istreambuf_iterator<char>(file)),{});
 if(raw.size()<40||std::memcmp(raw.data(),"PASTAR01",8))throw std::runtime_error("prepared graph header");
 auto word=[&](size_t off){uint32_t value;std::memcpy(&value,raw.data()+off,4);return value;};
 const uint32_t np=word(8),nv=word(12),ni=word(16),nn=word(20),nc=word(24);
 if(word(28)||uint64_t(40)+uint64_t(np)*20+uint64_t(nv)*12+uint64_t(ni+uint64_t(nn))*4+uint64_t(nc)*4!=raw.size())throw std::runtime_error("prepared graph shape");
 const auto* polys=raw.data()+40;const auto* vertices=polys+size_t(np)*20;const auto* indices=vertices+size_t(nv)*12;
 const auto* neighbors=indices+size_t(ni)*4;const auto* costs=neighbors+size_t(nn)*4;char error[256]={};
 auto* result=prepared::create_geometry(polys,size_t(np)*20,vertices,size_t(nv)*12,indices,size_t(ni)*4,neighbors,size_t(nn)*4,costs,size_t(nc)*4,np,nv,ni,nn,error,sizeof(error));
 if(!result)throw std::runtime_error(std::string("prepared geometry: ")+error);return std::unique_ptr<prepared::Geometry>(result);
}
void prepare_result(const Graph& graph,const Job& job,Result& result,const prepared::Geometry*geometry){
 if(result.status!="found")return;
 if(result.path.empty()||result.path.size()>201){result.prepared_status="path_capacity";return;}
 if(!geometry)throw std::runtime_error("prepared geometry not initialized");
 if(result.steps.size()+1!=result.path.size())throw std::runtime_error("prepared path/step shape");
 std::vector<uint32_t> ordinals;ordinals.reserve(result.steps.size());for(auto index:result.steps){
  if(index>=graph.portals.size())throw std::runtime_error("prepared portal bound");ordinals.push_back(graph.portals[index].ordinal);
 }
 result.prepared_words.resize(result.path.size()*11);char error[256]={};
 if(!prepared::build_nodes(geometry,result.path.data(),static_cast<uint32_t>(result.path.size()),ordinals.data(),job.xyz,job.flag34,job.slope_mode,PREPARED_BASE,result.prepared_words.data(),result.prepared_words.size(),error,sizeof(error),&job.material_overrides)){
  result.prepared_words.clear();result.prepared_status=std::string("rejected: ")+error;return;
 }
 result.prepared_status="ready";
}
class Pool {
 worker_execution::Observation execution;
 const prepared::Geometry*geometry=prepared_geometry;
 const Graph*graph;std::vector<std::thread> threads;std::mutex mutex;std::condition_variable work,finished;
 bool stopping=false;uint64_t epoch=0;unsigned completed=0;std::atomic<size_t> next{0};std::atomic<bool> failed{false};
 const std::vector<Job>*jobs=nullptr;std::vector<Result>*results=nullptr;
public:
 Pool(const Graph&g,unsigned count):execution(count),graph(&g){try{for(unsigned i=0;i<count;++i)threads.emplace_back([this,i]{uint64_t seen=0;for(;;){std::unique_lock<std::mutex> lock(mutex);work.wait(lock,[&]{return stopping||epoch!=seen;});if(stopping)return;seen=epoch;lock.unlock();bool sampled=false;try{for(;;){const size_t index=next.fetch_add(1);if(index>=jobs->size())break;execution.job(i,!sampled);sampled=true;(*results)[index]=solve(*graph,(*jobs)[index]);prepare_result(*graph,(*jobs)[index],(*results)[index],geometry);auto t=stamp();(*results)[index].finished_tsc=t.tsc;(*results)[index].finished_aux=t.aux;}}catch(...){failed=true;}lock.lock();++completed;if(completed==threads.size())finished.notify_one();}});}catch(...){ {std::lock_guard<std::mutex> lock(mutex);stopping=true;}work.notify_all();for(auto&t:threads)t.join();throw;}}
 void emit_execution_observation(std::ostream&out,uint64_t batches_completed,uint64_t identity=~uint64_t(0))const noexcept{execution.emit(out,"local",identity==~uint64_t(0)?graph->generation:identity,batches_completed);}
 ~Pool(){ {std::lock_guard<std::mutex> lock(mutex);stopping=true;}work.notify_all();for(auto&t:threads)t.join();}
 std::vector<Result> run(const std::vector<Job>&input,double&ms,const Graph*selected=nullptr,const prepared::Geometry*selected_geometry=nullptr){std::vector<Result> output(input.size());auto begin=std::chrono::steady_clock::now();std::unique_lock<std::mutex> lock(mutex);if(selected)graph=selected;if(selected_geometry)geometry=selected_geometry;jobs=&input;results=&output;next=0;failed=false;completed=0;++epoch;work.notify_all();finished.wait(lock,[&]{return completed==threads.size();});if(failed)throw std::runtime_error("worker calculation failed");ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();return output;}
};
void emit(const Graph&g,const std::vector<Job>&jobs,const std::vector<Result>&results,unsigned threads,double ms,uint64_t batch){
 const auto published=stamp();std::cout.precision(17);std::cout<<"{\"schema\":1,\"algorithm\":\"native-shape-polygon-fifo-double\",\"batch_id\":"<<batch<<",\"actual_threads\":"<<threads<<",\"host_wall_ms\":"<<ms<<",\"graph_generation\":"<<g.generation<<",\"published_tsc\":"<<published.tsc<<",\"published_aux\":"<<published.aux<<",\"results\":[";
 for(size_t i=0;i<jobs.size();++i){if(i)std::cout<<',';const auto&j=jobs[i];const auto&r=results[i];std::cout<<"{\"request_id\":"<<j.id<<",\"generation\":"<<j.generation<<",\"start\":"<<j.start<<",\"goal\":"<<j.goal<<",\"config2c\":"<<j.config2c<<",\"config30\":"<<j.config30<<",\"flag34\":"<<j.flag34<<",\"slope_mode\":"<<j.slope_mode<<",\"xyz_bits\":[";for(unsigned k=0;k<6;++k){if(k)std::cout<<',';std::cout<<j.xyz[k];}
  std::cout<<"],\"alternate_goals\":[";for(size_t k=0;k<j.alternate_goals.size();++k){if(k)std::cout<<',';std::cout<<j.alternate_goals[k];}std::cout<<"],\"allowed_regions\":[";for(size_t k=0;k<j.allowed_regions.size();++k){if(k)std::cout<<',';std::cout<<j.allowed_regions[k];}std::cout<<"],\"terminal_polygon\":"<<r.terminal_polygon<<",\"terminal_reason\":\""<<r.terminal_reason<<"\",\"status\":\""<<r.status<<"\",\"expansions\":"<<r.expansions<<",\"updates\":"<<r.updates<<",\"reopens\":"<<r.reopens<<",\"finished_tsc\":"<<r.finished_tsc<<",\"finished_aux\":"<<r.finished_aux<<",\"cost\":"<<r.cost<<",\"path_hash\":\""<<r.hash<<"\",\"polygon_path\":[";for(size_t k=0;k<r.path.size();++k){if(k)std::cout<<',';std::cout<<r.path[k];}
  std::cout<<"],\"portal_steps\":[";for(size_t k=0;k<r.steps.size();++k){if(k)std::cout<<',';const auto&p=g.portals[r.steps[k]];std::cout<<"{\"polygon\":"<<p.from<<",\"ordinal\":"<<p.ordinal<<",\"destination\":"<<p.to<<'}';}std::cout<<"]}";
 }std::cout<<"]}\n"<<std::flush;
}
int main(int argc,char**argv){try{require_clock();
 const bool serve=argc==4&&std::string(argv[1])=="--serve";if((!serve&&argc!=3)||(serve&&argc!=4))throw std::runtime_error("usage: worker.exe [--serve] input.bin threads(1..64)");
 const unsigned count=static_cast<unsigned>(std::stoul(argv[serve?3:2]));if(!count||count>64)throw std::runtime_error("thread range");
 std::ifstream in(argv[serve?2:1],std::ios::binary);Graph graph;auto initial=load(in,graph);Pool pool(graph,count);
 if(!serve){double ms=0;auto output=pool.run(initial,ms);emit(graph,initial,output,count,ms,0);return 0;}
 if(!initial.empty())throw std::runtime_error("serve graph must have zero initial jobs");
 if(_setmode(_fileno(stdin),_O_BINARY)==-1)throw std::runtime_error("stdin binary mode failed");
 std::cout<<"{\"ready\":true,\"schema\":1,\"actual_threads\":"<<count<<",\"graph_generation\":"<<graph.generation<<"}\n"<<std::flush;
 for(;;){uint32_t size=0;std::cin.read(reinterpret_cast<char*>(&size),4);if(std::cin.gcount()==0&&std::cin.eof())return 0;if(std::cin.gcount()!=4)throw std::runtime_error("truncated frame header");if(size<4||size>67108864)throw std::runtime_error("frame size");std::string bytes(size,'\0');if(!std::cin.read(&bytes[0],size))throw std::runtime_error("truncated frame");if(bytes=="QUIT")return 0;
  std::istringstream frame(bytes,std::ios::binary);char op[4];frame.read(op,4);const bool owned=std::memcmp(op,"JOB2",4)==0;if(!owned&&std::memcmp(op,"JOBS",4))throw std::runtime_error("unknown frame command");const auto batch=read<uint64_t>(frame),generation=read<uint64_t>(frame);const auto nj=read<uint32_t>(frame);if(nj>100000||(!owned&&size!=24ull+64ull*nj)||size<24ull+(owned?72ull:64ull)*nj)throw std::runtime_error("job frame size/count");std::vector<Job> jobs(nj);for(auto&j:jobs){j=readjob(frame);if(owned)readsets(frame,j);}if(frame.peek()!=EOF)throw std::runtime_error("trailing job frame bytes");
  if(generation!=graph.generation){std::cout<<"{\"batch_id\":"<<batch<<",\"error\":\"graph_generation_mismatch\",\"graph_generation\":"<<graph.generation<<",\"actual_threads\":"<<count<<",\"results\":[]}\n"<<std::flush;continue;}
  double ms=0;auto output=pool.run(jobs,ms);emit(graph,jobs,output,count,ms,batch);
 }
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
