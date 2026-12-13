// Existing search is unchanged; only exhausted searches can add a bounded cut.
#define main legacy_main
#define emit legacy_emit
#include "cluster_model.cpp"
#undef main
#undef emit
#include "binary.hpp"
#include "../ai-worker-transport-20261024/graph_registry.hpp"

void binary_emit(const Graph&g,const std::vector<Job>&jobs,const std::vector<Result>&results,unsigned threads,double ms,uint64_t batch){
 auto published=stamp();wire::Buffer b("RES5");b.put(uint32_t(2));b.put(batch);b.put(g.generation);b.put(threads);b.put(ms);b.put(published.tsc);b.put(published.aux);b.put(static_cast<uint32_t>(jobs.size()));
 for(size_t i=0;i<jobs.size();++i){const auto&j=jobs[i];const auto&r=results[i];b.put(j.id);b.put(j.generation);b.put(j.input_revision);
  b.put(j.start);b.put(j.goal);for(auto x:j.xyz)b.put(x);b.put(j.selector);b.put(j.max_iterations);b.put(j.max_depth);b.put(static_cast<uint32_t>(j.enabled_overlay.size()));for(auto x:j.enabled_overlay)b.put(x);
  b.text(r.status);b.put(r.expansions);b.put(r.updates);b.put(r.reopens);b.put(r.finished_tsc);b.put(r.finished_aux);b.put(r.counter);b.indices(r.path);b.put(static_cast<uint32_t>(r.nodes.size()));for(const auto&n:r.nodes)b.put(static_cast<uint32_t>(n.incoming));b.indices(r.reads.clusters);b.indices(r.reads.portals);b.indices(r.reads.weights);b.indices(r.reads.enabled);b.put(static_cast<uint32_t>(r.nodes.size()));for(const auto&n:r.nodes){b.put(n.g);b.put(n.f);b.put(n.depth);}
  b.put(r.cut_node_count);b.put(r.cut_member_count);b.put(r.cut_edge_count);b.put(static_cast<uint32_t>(r.cut_bitmap.size()));for(auto x:r.cut_bitmap)b.put(x);
 }b.send();
}
int main(int argc,char**argv){try{
 require_clock();if(argc!=4||std::string(argv[1])!="--serve-binary")throw std::runtime_error("usage: cluster_worker.exe --serve-binary graph.bin threads");
 const unsigned count=static_cast<unsigned>(std::stoul(argv[3]));if(!count||count>4)throw std::runtime_error("thread range 1..4");
 const auto catalogue=graph_registry::read(argv[2],8);std::map<uint64_t,std::unique_ptr<Graph>> graphs;std::vector<uint64_t> generations;
 for(const auto&entry:catalogue.entries){auto graph=std::make_unique<Graph>();std::ifstream in(entry.path,std::ios::binary);auto initial=load(in,*graph);if(!initial.empty()||(entry.generation&&entry.generation!=graph->generation)||graphs.count(graph->generation))throw std::runtime_error("serve graph identity/jobs");auto generation=graph->generation;graphs[generation]=std::move(graph);generations.push_back(generation);}
 Pool pool(*graphs.at(generations.front()),count);wire::modes();if(catalogue.shared)graph_registry::ready(2,count,generations);else wire::ready(2,count,generations.front());uint64_t completed=0;
 for(;;){
  const auto bytes=wire::receive();if(bytes=="QUIT"){pool.emit_execution_observation(std::cerr,completed,catalogue.shared?0:generations.front());wire::bye(completed);return 0;}
  std::istringstream frame(bytes,std::ios::binary);char op[4];if(!frame.read(op,4)||std::memcmp(op,"CLJ2",4))throw std::runtime_error("cluster overlay wire command");
  const auto batch=read<uint64_t>(frame),generation=read<uint64_t>(frame);const auto nj=read<uint32_t>(frame);
  if(!graphs.count(generation))throw std::runtime_error("unknown graph generation");const auto&graph=*graphs.at(generation);
  const uint64_t perJob=68ull+graph.clusters.size();
  if(!batch||generation!=graph.generation||nj>100000||bytes.size()!=24ull+perJob*nj)throw std::runtime_error("cluster overlay wire identity/count/bytes");
  std::vector<Job> jobs;jobs.reserve(nj);
  for(uint32_t index=0;index<nj;++index){
   Job j=readjob(frame);j.input_revision=read<uint32_t>(frame);const auto countEnabled=read<uint32_t>(frame);
   if(!j.id||!j.generation||!j.input_revision||countEnabled!=graph.clusters.size())throw std::runtime_error("cluster overlay revision/count");
   j.enabled_overlay.resize(countEnabled);if(!frame.read(reinterpret_cast<char*>(j.enabled_overlay.data()),countEnabled))throw std::runtime_error("cluster overlay truncated enabled bytes");
   if(std::any_of(j.enabled_overlay.begin(),j.enabled_overlay.end(),[](uint8_t value){return value>1;}))throw std::runtime_error("cluster overlay byte must be 0 or 1");jobs.push_back(std::move(j));
  }
  if(frame.peek()!=EOF)throw std::runtime_error("cluster overlay trailing bytes");
  double ms=0;auto output=pool.run(jobs,ms,&graph);binary_emit(graph,jobs,output,count,ms,batch);++completed;
 }
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
