#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <intrin.h>
#include <mutex>
#include <limits>
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <io.h>

#include "../ai-worker-transport-20261024/worker_execution_observation.hpp"
// Owned cluster model, not the native two-tier frontier or x87 equivalent.
struct Vec{double x,y,z;};
struct Cluster{uint32_t firstpoly,npoly;uint16_t firstportal,degree,firstcost;uint8_t enabled,pad;};
struct Portal{Vec point;uint16_t destination,pad;uint32_t polygon;};
struct Graph{uint64_t generation;std::vector<Cluster>clusters;std::vector<Portal>portals;std::vector<float>costs;};
struct Job{uint64_t id,generation;uint32_t start,goal,xyz[6],selector,max_iterations,max_depth,input_revision=0;std::vector<uint8_t>enabled_overlay;};
struct Node{uint32_t parent=UINT32_MAX,depth=0,version=0;uint16_t incoming=65535;double g=0,f=0;bool seen=false,closed=false;};
struct Trace{std::set<uint32_t>clusters,portals,weights,enabled;};
thread_local Trace* active_trace=nullptr;
struct TraceScope{explicit TraceScope(Trace&t){active_trace=&t;}~TraceScope(){active_trace=nullptr;}};
const Cluster&cluster(const Graph&g,uint32_t index){if(active_trace)active_trace->clusters.insert(index);return g.clusters.at(index);}
struct Result{Trace reads;std::string status;std::vector<uint32_t>path;std::vector<Node>nodes;uint64_t expansions=0,updates=0,reopens=0,finished_tsc=0;uint32_t finished_aux=0,counter=0;uint32_t cut_node_count=0,cut_member_count=0,cut_edge_count=0;std::vector<uint8_t>cut_bitmap;};
template<class T>T read(std::istream&in){T x{};if(!in.read(reinterpret_cast<char*>(&x),sizeof(x)))throw std::runtime_error("truncated input");return x;}
double squared(Vec a,Vec b){double x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return x*x+y*y+z*z;}
const Portal& portal(const Graph&g,uint32_t c,uint32_t selector,uint32_t ordinal){
 const auto&r=cluster(g,c);if(ordinal>=r.degree)throw std::runtime_error("portal ordinal");
 uint64_t index=uint64_t(r.firstportal)+uint64_t(r.degree)*selector+ordinal;if(index>=g.portals.size())throw std::runtime_error("selector portal span");if(active_trace)active_trace->portals.insert(static_cast<uint32_t>(index));return g.portals[static_cast<size_t>(index)];
}
uint16_t reverse_portal(const Graph&g,const Portal&p,uint32_t selector){
 if(p.destination==65535||p.destination>=g.clusters.size())return 65535;
 for(uint32_t k=0;k<cluster(g,p.destination).degree;++k){const auto&q=portal(g,p.destination,selector,k);if(q.polygon==p.polygon&&squared(q.point,p.point)<static_cast<double>(0.009999999776482582f))return static_cast<uint16_t>(k);}return 65535;
}
double paircost(const Graph&g,uint32_t c,uint32_t selector,uint16_t a,uint16_t b){
 const auto&r=cluster(g,c);uint32_t n=r.degree,lo=std::min(a,b),hi=std::max(a,b),t=n*(n-1)/2,m=static_cast<uint16_t>(n-lo);
 uint32_t relative=static_cast<uint16_t>(t-m*(m-1)/2-lo+hi);
 int64_t index=int64_t(r.firstcost)+uint64_t(static_cast<uint16_t>(t))*selector+relative-1;
 if(index<0||uint64_t(index)>=g.costs.size())throw std::runtime_error("selector pair-cost span");if(active_trace)active_trace->weights.insert(static_cast<uint32_t>(index));return g.costs[static_cast<size_t>(index)];
}
double candidate_g(const Graph&g,const Job&j,uint32_t current,const Node&node,uint32_t outgoing,Vec start){
 double edge=node.incoming==65535?std::sqrt(squared(start,portal(g,current,j.selector&65535,outgoing).point)):paircost(g,current,j.selector&65535,node.incoming,static_cast<uint16_t>(outgoing));
 return edge<0?-1:node.g+edge;
}
bool enabled(const Job&j,uint32_t index){if(active_trace)active_trace->enabled.insert(index);return j.enabled_overlay.at(index)!=0;}
// Independent over-approximation of all native destination edges. No cost,
// reverse-portal, parent or frontier ordering is used, and the A* read set is
// deliberately not extended. The owner must re-prove this cut using current
// graph descriptors and enabled truth values before adopting a failure.
bool make_unreachable_cut(const Graph&g,const Job&j,Result&r){
 const size_t count=g.clusters.size();
 if(!count||count>8192||j.start>=count||j.goal>=count||j.start==j.goal||j.enabled_overlay.size()!=count||!j.enabled_overlay[j.goal])return false;
 if(std::any_of(j.enabled_overlay.begin(),j.enabled_overlay.end(),[](uint8_t x){return x>1;}))return false;
 std::vector<uint8_t>bits((count+7)/8,0);std::vector<uint32_t>queue;queue.reserve(count);
 auto mark=[&](uint32_t id){bits[id/8]|=static_cast<uint8_t>(1u<<(id%8));queue.push_back(id);};mark(j.start);
 uint32_t edges=0;const uint32_t selector=j.selector&65535;
 for(size_t head=0;head<queue.size();++head){
  const auto&row=g.clusters[queue[head]];const uint64_t first=uint64_t(row.firstportal)+uint64_t(row.degree)*selector;
  if(first>g.portals.size()||row.degree>g.portals.size()-first)return false;
  for(uint32_t k=0;k<row.degree;++k){
   if(edges==65536)return false;++edges;const auto dst=g.portals[static_cast<size_t>(first+k)].destination;
   if(dst==65535)continue;if(dst>=count)return false;
   if(j.enabled_overlay[dst]&&!(bits[dst/8]&(1u<<(dst%8))))mark(dst);
  }
 }
 if(bits[j.goal/8]&(1u<<(j.goal%8)))return false;
 r.cut_node_count=static_cast<uint32_t>(count);r.cut_member_count=static_cast<uint32_t>(queue.size());r.cut_edge_count=edges;r.cut_bitmap=std::move(bits);return true;
}
Result solve(const Graph&g,const Job&j){if(!j.input_revision||j.enabled_overlay.size()!=g.clusters.size())throw std::runtime_error("job enabled overlay identity/count");const uint32_t selector=j.selector&65535;Result r;TraceScope scope(r.reads);
 if(j.start>=g.clusters.size()||j.goal>=g.clusters.size()){r.status="invalid_id";return r;}
 float xyz[6];for(unsigned k=0;k<6;++k){std::memcpy(&xyz[k],&j.xyz[k],4);if(!std::isfinite(xyz[k])){r.status="invalid_xyz";return r;}}
 Vec start{xyz[0],xyz[1],xyz[2]},goal{xyz[3],xyz[4],xyz[5]};
 // A distinct destination must be entered through an enabled destination edge.
 // This certificate does not infer failure from this model's frontier ordering.
 if(j.start!=j.goal&&!enabled(j,j.goal)){r.status="disabled_goal";return r;}
 std::vector<Node> nodes(g.clusters.size());nodes[j.start].seen=true;
 uint32_t terminal=UINT32_MAX;
 if(j.start==j.goal){r.status="found";terminal=j.start;}
 struct Item{double f;uint64_t serial;uint32_t id,version;};struct Greater{bool operator()(Item a,Item b)const{return a.f!=b.f?a.f>b.f:a.serial>b.serial;}};
 std::priority_queue<Item,std::vector<Item>,Greater>queue;uint64_t serial=0;queue.push({0,serial++,j.start,0});
 while(terminal==UINT32_MAX&&!queue.empty()){
  auto item=queue.top();queue.pop();Node&current=nodes[item.id];if(current.closed||item.version!=current.version)continue;++r.expansions;
  struct Candidate{uint32_t id,ordinal;uint16_t incoming;double g;};std::vector<Candidate> candidates;
  // Strict improvements keep the first ordinal on ties. Resolve every
  // improvement so the trace includes the same reverse portal reads.
  const auto degree=cluster(g,item.id).degree;
  for(uint32_t k=0;k<degree;++k){
   const auto&p=portal(g,item.id,selector,k);
   const uint32_t dst=p.destination;
   if(dst==65535||dst>=g.clusters.size()||!enabled(j,dst)||dst==current.parent)continue;
   const double cost=candidate_g(g,j,item.id,current,k,start);
   if(cost<0||!(cost<1.0e9))continue;
   auto it=std::find_if(candidates.begin(),candidates.end(),[&](const Candidate&c){return c.id==dst;});
   if(it!=candidates.end()&&!(cost<it->g))continue;
   const Candidate best{dst,k,reverse_portal(g,p,selector),cost};
   if(it==candidates.end())candidates.push_back(best);
   else *it=best;
  }
  // An unusable winner rejects its destination, without falling back to a runner-up.
  candidates.erase(std::remove_if(candidates.begin(),candidates.end(),[&](const Candidate&c){
   return c.ordinal==current.incoming||c.incoming==65535;
  }),candidates.end());
  std::sort(candidates.begin(),candidates.end(),[](const Candidate&a,const Candidate&b){return a.ordinal<b.ordinal;});
  for(const auto&c:candidates){Node&next=nodes[c.id];const uint32_t depth=current.depth+1;
   if(next.seen&&(next.parent==UINT32_MAX||depth==j.max_depth))continue;
   const double f=c.g+std::sqrt(squared(goal,portal(g,c.id,selector,c.incoming).point));
   if(!std::isfinite(f)){r.status="nonfinite_model_cost";return r;}
   if(next.seen&&!(f<next.f))continue;
   const bool fresh=!next.seen;
   if(!fresh){++r.updates;if(next.closed)++r.reopens;}
   next.parent=item.id;next.incoming=c.incoming;next.depth=depth;next.seen=true;next.closed=false;++next.version;
   if(fresh&&c.id==j.goal){next.g=0;next.f=0;terminal=c.id;break;}
   next.g=c.g;next.f=f;queue.push({f,serial++,c.id,next.version});
  }
  current.closed=true;
  if(terminal!=UINT32_MAX)break;
  ++r.counter;if(r.counter==j.max_iterations){r.status="iteration_limit";break;}
  if(current.depth==j.max_depth){r.status="depth_limit";break;}
 }
 if(terminal==UINT32_MAX){if(r.status.empty()){r.status="disconnected";if(make_unreachable_cut(g,j,r))r.status="unreachable_cut";}return r;}
 r.status="found";std::vector<bool>seen(nodes.size());
 for(uint32_t p=terminal;;p=nodes[p].parent){if(p>=nodes.size()||seen[p]){r.status="model_parent_cycle";r.path.clear();r.nodes.clear();return r;}seen[p]=true;r.path.push_back(p);r.nodes.push_back(nodes[p]);if(p==j.start)break;}
 std::reverse(r.path.begin(),r.path.end());std::reverse(r.nodes.begin(),r.nodes.end());return r;
}
Job readjob(std::istream&in){Job j;j.id=read<uint64_t>(in);j.generation=read<uint64_t>(in);j.start=read<uint32_t>(in);j.goal=read<uint32_t>(in);for(auto&x:j.xyz)x=read<uint32_t>(in);j.selector=read<uint32_t>(in);j.max_iterations=read<uint32_t>(in);j.max_depth=read<uint32_t>(in);return j;}
std::vector<Job>load(std::istream&in,Graph&g){
 char magic[8];if(!in.read(magic,8)||memcmp(magic,"CASTAR01",8))throw std::runtime_error("graph magic");
 uint32_t nc=read<uint32_t>(in),np=read<uint32_t>(in),nw=read<uint32_t>(in),nj=read<uint32_t>(in);g.generation=read<uint64_t>(in);
 if(!nc||nc>65535||np>10000000||nw>20000000||nj>100000)throw std::runtime_error("graph bounds");
 g.clusters.resize(nc);for(auto&c:g.clusters){c.firstpoly=read<uint32_t>(in);c.npoly=read<uint32_t>(in);c.firstportal=read<uint16_t>(in);c.degree=read<uint16_t>(in);c.firstcost=read<uint16_t>(in);c.enabled=read<uint8_t>(in);c.pad=read<uint8_t>(in);}
 g.portals.resize(np);for(auto&p:g.portals){float x=read<float>(in),y=read<float>(in),z=read<float>(in);if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))throw std::runtime_error("nonfinite portal");p.point={x,y,z};p.destination=read<uint16_t>(in);p.pad=read<uint16_t>(in);p.polygon=read<uint32_t>(in);}
 g.costs.resize(nw);for(auto&c:g.costs){c=read<float>(in);if(!std::isfinite(c))throw std::runtime_error("nonfinite pair cost");}
 std::vector<Job>jobs(nj);for(auto&j:jobs)j=readjob(in);if(in.peek()!=EOF)throw std::runtime_error("trailing graph bytes");return jobs;
}
struct Stamp {uint64_t tsc;uint32_t aux;};
Stamp stamp(){unsigned aux=0;const uint64_t t=__rdtscp(&aux);_mm_lfence();return {t,aux};}
void require_clock(){int regs[4];__cpuid(regs,static_cast<int>(0x80000000u));if(static_cast<unsigned>(regs[0])<0x80000001u)throw std::runtime_error("RDTSCP unavailable");__cpuid(regs,static_cast<int>(0x80000001u));if(!(regs[3]&(1<<27)))throw std::runtime_error("RDTSCP unavailable");}
class Pool {
 worker_execution::Observation execution;
 const Graph*graph;std::vector<std::thread> threads;std::mutex mutex;std::condition_variable work,finished;
 bool stopping=false;uint64_t epoch=0;unsigned completed=0;std::atomic<size_t> next{0};std::atomic<bool> failed{false};
 const std::vector<Job>*jobs=nullptr;std::vector<Result>*results=nullptr;
public:
 Pool(const Graph&g,unsigned count):execution(count),graph(&g){try{for(unsigned i=0;i<count;++i)threads.emplace_back([this,i]{uint64_t seen=0;for(;;){std::unique_lock<std::mutex> lock(mutex);work.wait(lock,[&]{return stopping||epoch!=seen;});if(stopping)return;seen=epoch;lock.unlock();bool sampled=false;try{for(;;){const size_t index=next.fetch_add(1);if(index>=jobs->size())break;execution.job(i,!sampled);sampled=true;(*results)[index]=solve(*graph,(*jobs)[index]);auto t=stamp();(*results)[index].finished_tsc=t.tsc;(*results)[index].finished_aux=t.aux;}}catch(...){failed=true;}lock.lock();++completed;if(completed==threads.size())finished.notify_one();}});}catch(...){ {std::lock_guard<std::mutex> lock(mutex);stopping=true;}work.notify_all();for(auto&t:threads)t.join();throw;}}
 void emit_execution_observation(std::ostream&out,uint64_t batches_completed,uint64_t identity=~uint64_t(0))const noexcept{execution.emit(out,"cluster",identity==~uint64_t(0)?graph->generation:identity,batches_completed);}
 ~Pool(){ {std::lock_guard<std::mutex> lock(mutex);stopping=true;}work.notify_all();for(auto&t:threads)t.join();}
 std::vector<Result> run(const std::vector<Job>&input,double&ms,const Graph*selected=nullptr){std::vector<Result> output(input.size());auto begin=std::chrono::steady_clock::now();std::unique_lock<std::mutex> lock(mutex);if(selected)graph=selected;jobs=&input;results=&output;next=0;failed=false;completed=0;++epoch;work.notify_all();finished.wait(lock,[&]{return completed==threads.size();});if(failed)throw std::runtime_error("worker calculation failed");ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();return output;}
};

void emit(const Graph&g,const std::vector<Job>&jobs,const std::vector<Result>&results,unsigned threads,double ms,uint64_t batch){
 auto published=stamp();std::cout.precision(17);std::cout<<"{\"schema\":1,\"algorithm\":\"cluster-owned-globalmin-fifo-double\",\"batch_id\":"<<batch<<",\"actual_threads\":"<<threads<<",\"host_wall_ms\":"<<ms<<",\"graph_generation\":"<<g.generation<<",\"published_tsc\":"<<published.tsc<<",\"published_aux\":"<<published.aux<<",\"results\":[";
 for(size_t i=0;i<jobs.size();++i){if(i)std::cout<<',';const auto&j=jobs[i];const auto&r=results[i];std::cout<<"{\"request_id\":"<<j.id<<",\"generation\":"<<j.generation<<",\"start\":"<<j.start<<",\"goal\":"<<j.goal<<",\"selector\":"<<j.selector<<",\"max_iterations\":"<<j.max_iterations<<",\"max_depth\":"<<j.max_depth<<",\"xyz_bits\":[";for(unsigned k=0;k<6;++k){if(k)std::cout<<',';std::cout<<j.xyz[k];}
 std::cout<<"],\"status\":\""<<r.status<<"\",\"expansions\":"<<r.expansions<<",\"counter\":"<<r.counter<<",\"updates\":"<<r.updates<<",\"reopens\":"<<r.reopens<<",\"finished_tsc\":"<<r.finished_tsc<<",\"finished_aux\":"<<r.finished_aux<<",\"cluster_path\":[";for(size_t k=0;k<r.path.size();++k){if(k)std::cout<<',';std::cout<<r.path[k];}
 std::cout<<"],\"incoming_portals\":[";for(size_t k=0;k<r.nodes.size();++k){if(k)std::cout<<',';std::cout<<r.nodes[k].incoming;}
 std::cout<<"],\"node_words\":[";for(size_t k=0;k<r.nodes.size();++k){if(k)std::cout<<',';std::cout<<(r.path[k]|uint32_t(r.nodes[k].incoming)<<16);}
 std::cout<<"],\"read_indices\":{\"clusters\":[";bool comma=false;for(auto index:r.reads.clusters){if(comma)std::cout<<',';comma=true;std::cout<<index;}std::cout<<"],\"portals\":[";comma=false;for(auto index:r.reads.portals){if(comma)std::cout<<',';comma=true;std::cout<<index;}std::cout<<"],\"weights\":[";comma=false;for(auto index:r.reads.weights){if(comma)std::cout<<',';comma=true;std::cout<<index;}std::cout<<"]},\"nodes\":[";for(size_t k=0;k<r.nodes.size();++k){if(k)std::cout<<',';const auto&n=r.nodes[k];std::cout<<"{\"cluster\":"<<r.path[k]<<",\"incoming\":"<<n.incoming<<",\"g\":"<<n.g<<",\"f\":"<<n.f<<",\"depth\":"<<n.depth<<'}';}std::cout<<"]}";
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
 for(;;){uint32_t size=0;std::cin.read(reinterpret_cast<char*>(&size),4);if(std::cin.gcount()==0&&std::cin.eof())return 0;if(std::cin.gcount()!=4)throw std::runtime_error("truncated frame header");if(size<4||size>6000024)throw std::runtime_error("frame size");std::string bytes(size,'\0');if(!std::cin.read(&bytes[0],size))throw std::runtime_error("truncated frame");if(bytes=="QUIT")return 0;
  std::istringstream frame(bytes,std::ios::binary);char op[4];frame.read(op,4);if(std::memcmp(op,"CLJB",4))throw std::runtime_error("unknown frame command");const auto batch=read<uint64_t>(frame),generation=read<uint64_t>(frame);const auto nj=read<uint32_t>(frame);if(nj>100000||size!=24ull+60ull*nj)throw std::runtime_error("job frame size/count");std::vector<Job> jobs(nj);for(auto&j:jobs)j=readjob(frame);
  if(generation!=graph.generation){std::cout<<"{\"batch_id\":"<<batch<<",\"error\":\"graph_generation_mismatch\",\"graph_generation\":"<<graph.generation<<",\"actual_threads\":"<<count<<",\"results\":[]}\n"<<std::flush;continue;}
  double ms=0;auto output=pool.run(jobs,ms);emit(graph,jobs,output,count,ms,batch);
 }
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
