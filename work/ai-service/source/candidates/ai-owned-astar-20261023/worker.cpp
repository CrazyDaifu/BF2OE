// Owned-input shadow A*: h=0 (Dijkstra), never reads game memory.
// Float32 input -> binary64 arithmetic, no fast-math; edge cost is
// weight * selected_cost[destination.material]; negative material cost blocks
// that polygon (including start/goal). This is a prototype policy,
// not a claim about the native BF2 heuristic or material formula.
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
struct Node { float xyz[3]; uint32_t material; };
struct Edge { uint32_t to; float weight; };
struct Job { uint64_t id, generation; uint32_t start, goal, xyz_bits[6]; };
struct Result { std::string status; uint64_t expansions=0, hash=14695981039346656037ull; double cost=0; std::vector<uint32_t> path; };
struct Graph { uint64_t generation; std::vector<Node> nodes; std::vector<uint32_t> offsets; std::vector<Edge> edges; std::vector<float> costs; };
template<class T> T read(std::ifstream& in) { T x{}; if (!in.read(reinterpret_cast<char*>(&x), sizeof(x))) throw std::runtime_error("truncated input"); return x; }
void finite_nonnegative(float x) { if (!std::isfinite(x)||x<0) throw std::runtime_error("nonfinite or negative weight/cost"); }
void hash_word(Result& r, uint32_t x) { for(unsigned k=0;k<4;++k) {r.hash^=(x>>(k*8))&255; r.hash*=1099511628211ull;} }
Result solve(const Graph& g,const Job& j) {
 Result r;
 if(j.start>=g.nodes.size()||j.goal>=g.nodes.size()) {r.status="invalid_id";return r;}
 if(g.costs[g.nodes[j.start].material]<0||g.costs[g.nodes[j.goal].material]<0) {r.status="blocked";return r;}
 const double inf=std::numeric_limits<double>::infinity();
 std::vector<double> d(g.nodes.size(),inf); std::vector<uint32_t> parent(g.nodes.size(),UINT32_MAX);
 struct Item {double d;uint32_t n;}; struct Greater {bool operator()(Item a,Item b) const {return a.d!=b.d?a.d>b.d:a.n>b.n;}};
 std::priority_queue<Item,std::vector<Item>,Greater> q;d[j.start]=0;q.push({0,j.start});
 while(!q.empty()) {
  auto x=q.top();q.pop();if(x.d!=d[x.n])continue;++r.expansions;
  if(x.n==j.goal) {r.status="found";r.cost=x.d; for(uint32_t n=j.goal;;n=parent[n]) {r.path.push_back(n);if(n==j.start)break;} std::reverse(r.path.begin(),r.path.end());for(auto n:r.path)hash_word(r,n);return r;}
  for(uint32_t k=g.offsets[x.n];k<g.offsets[x.n+1];++k) {auto e=g.edges[k];const float material_cost=g.costs[g.nodes[e.to].material];if(material_cost<0)continue;const double next=x.d+double(e.weight)*double(material_cost);if(!std::isfinite(next))throw std::runtime_error("path cost overflow");if(next<d[e.to]) {d[e.to]=next;parent[e.to]=x.n;q.push({next,e.to});}}
 }
 r.status="disconnected";return r;
}
int main(int argc,char**argv) {try {
 if(argc!=3)throw std::runtime_error("usage: worker.exe input.bin threads(1..64)");
 const unsigned threads=static_cast<unsigned>(std::stoul(argv[2]));if(threads<1||threads>64)throw std::runtime_error("threads outside 1..64");
 std::ifstream in(argv[1],std::ios::binary);char magic[8];if(!in.read(magic,8)||std::memcmp(magic,"OAStar01",8))throw std::runtime_error("bad magic");
 const auto n=read<uint32_t>(in),m=read<uint32_t>(in),count=read<uint32_t>(in),c=read<uint32_t>(in);Graph g;g.generation=read<uint64_t>(in);
 if(n==0||n>2000000||m>20000000||count>100000||c==0||c>256)throw std::runtime_error("size bounds");
 g.nodes.resize(n);for(auto&v:g.nodes) {for(auto&x:v.xyz){x=read<float>(in);if(!std::isfinite(x))throw std::runtime_error("nonfinite center");}v.material=read<uint32_t>(in);if(v.material>=c)throw std::runtime_error("material index");}
 g.offsets.resize(size_t(n)+1);for(auto&x:g.offsets)x=read<uint32_t>(in);if(g.offsets.front()!=0||g.offsets.back()!=m||!std::is_sorted(g.offsets.begin(),g.offsets.end()))throw std::runtime_error("CSR offsets");
 g.edges.resize(m);for(auto&e:g.edges) {e.to=read<uint32_t>(in);e.weight=read<float>(in);finite_nonnegative(e.weight);if(e.to>=n)throw std::runtime_error("edge index");}
 g.costs.resize(c);for(auto&x:g.costs){x=read<float>(in);if(!std::isfinite(x))throw std::runtime_error("nonfinite material cost");}
 std::vector<Job> jobs(count);for(auto&j:jobs){j.id=read<uint64_t>(in);j.generation=read<uint64_t>(in);j.start=read<uint32_t>(in);j.goal=read<uint32_t>(in);for(auto&x:j.xyz_bits)x=read<uint32_t>(in);}if(in.peek()!=EOF)throw std::runtime_error("trailing bytes");
 std::vector<Result> results(count);std::atomic<size_t> next{0};std::atomic<bool> failed{false};std::vector<std::thread> pool;const auto begin=std::chrono::steady_clock::now();
 for(unsigned t=0;t<threads;++t)pool.emplace_back([&]{try{for(;;){auto i=next.fetch_add(1);if(i>=jobs.size())break;results[i]=solve(g,jobs[i]);}}catch(...){failed=true;}});
 for(auto&t:pool)t.join();if(failed)throw std::runtime_error("worker calculation failed");
 const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
 std::cout.precision(17);std::cout<<"{\"schema\":1,\"algorithm\":\"owned-shadow-dijkstra-h0\",\"actual_threads\":"<<threads<<",\"host_wall_ms\":"<<ms<<",\"graph_generation\":"<<g.generation<<",\"results\":[";
 for(size_t i=0;i<jobs.size();++i){if(i)std::cout<<',';const auto&j=jobs[i];const auto&r=results[i];std::cout<<"{\"request_id\":"<<j.id<<",\"generation\":"<<j.generation<<",\"status\":\""<<r.status<<"\",\"expansions\":"<<r.expansions<<",\"cost\":"<<r.cost<<",\"path_hash\":\""<<r.hash<<"\",\"xyz_bits\":[";for(unsigned k=0;k<6;++k){if(k)std::cout<<',';std::cout<<j.xyz_bits[k];}std::cout<<"],\"path\":[";for(size_t k=0;k<r.path.size();++k){if(k)std::cout<<',';std::cout<<r.path[k];}std::cout<<"]}";}
 std::cout<<"]}\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
