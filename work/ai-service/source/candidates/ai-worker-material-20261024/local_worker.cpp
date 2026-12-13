// Request-local endpoint material overlays; shared Graph/Geometry stay immutable.
#define main legacy_main
#define emit legacy_emit
#include "local_model.cpp"
#undef main
#undef emit
#include "binary.hpp"
#include "../ai-worker-transport-20261024/graph_registry.hpp"

void binary_emit(const Graph&g,const std::vector<Job>&jobs,const std::vector<Result>&results,unsigned threads,double ms,uint64_t batch){
 auto published=stamp();wire::Buffer b("RES4");b.put(uint32_t(1));b.put(batch);b.put(g.generation);b.put(threads);b.put(ms);b.put(published.tsc);b.put(published.aux);b.put(static_cast<uint32_t>(jobs.size()));
 for(size_t i=0;i<jobs.size();++i){const auto&j=jobs[i];const auto&r=results[i];b.put(j.id);b.put(j.generation);b.put(static_cast<uint32_t>(j.material_overrides.size()));for(const auto&p:j.material_overrides){b.put(p.polygon);b.put(p.before);b.put(p.after);}b.text(r.status);b.text(r.terminal_reason);b.put(r.terminal_polygon);b.put(r.cost);b.put(r.expansions);b.put(r.updates);b.put(r.reopens);b.put(r.hash);b.put(r.finished_tsc);b.put(r.finished_aux);b.indices(r.path);
  b.put(static_cast<uint32_t>(r.steps.size()));for(auto k:r.steps){const auto&p=g.portals[k];b.put(p.from);b.put(p.ordinal);b.put(p.to);}b.text(r.prepared_status);
  // Only g/f/XYZ are additional information. Zero words, polygon/depth and
  // canonical parent links are determined by the already transmitted path.
  b.put(static_cast<uint32_t>(r.prepared_words.size()/11*5));
  for(size_t n=0;n<r.prepared_words.size()/11;++n)for(unsigned k:{5u,6u,8u,9u,10u})b.put(r.prepared_words[n*11+k]);
 }b.send();
}
int main(int argc,char**argv){try{
 require_clock();if(argc!=4||std::string(argv[1])!="--serve-binary")throw std::runtime_error("usage: local_worker.exe --serve-binary graph.bin threads");
 const unsigned count=static_cast<unsigned>(std::stoul(argv[3]));if(!count||count>4)throw std::runtime_error("thread range 1..4");
 const auto catalogue=graph_registry::read(argv[2],4);std::map<uint64_t,std::unique_ptr<Graph>> graphs;std::map<uint64_t,std::unique_ptr<prepared::Geometry>> geometries;std::vector<uint64_t> generations;
 for(const auto&entry:catalogue.entries){auto graph=std::make_unique<Graph>();std::ifstream in(entry.path,std::ios::binary);auto initial=load(in,*graph);if(!initial.empty()||(entry.generation&&entry.generation!=graph->generation)||graphs.count(graph->generation))throw std::runtime_error("serve graph identity/jobs");auto generation=graph->generation;geometries[generation]=load_prepared_geometry(entry.path);graphs[generation]=std::move(graph);generations.push_back(generation);}
 prepared_geometry=geometries.at(generations.front()).get();Pool pool(*graphs.at(generations.front()),count);wire::modes();if(catalogue.shared)graph_registry::ready(1,count,generations);else wire::ready(1,count,generations.front());uint64_t completed=0;
 for(;;){const auto bytes=wire::receive();if(bytes=="QUIT"){pool.emit_execution_observation(std::cerr,completed,catalogue.shared?0:generations.front());wire::bye(completed);return 0;}std::istringstream frame(bytes,std::ios::binary);char op[4];frame.read(op,4);if(std::memcmp(op,"JOB3",4))throw std::runtime_error("local material wire command");const auto batch=read<uint64_t>(frame),generation=read<uint64_t>(frame);const auto nj=read<uint32_t>(frame);if(!batch||!graphs.count(generation)||nj>100000||bytes.size()<24ull+76ull*nj)throw std::runtime_error("local material wire identity/count");const auto&graph=*graphs.at(generation);std::vector<Job> jobs(nj);for(auto&j:jobs){j=readjob(frame);readsets(frame,j);read_material_overrides(frame,j,graph);}if(frame.peek()!=EOF)throw std::runtime_error("trailing local material frame");double ms=0;auto output=pool.run(jobs,ms,&graph,geometries.at(generation).get());binary_emit(graph,jobs,output,count,ms,batch);++completed;}
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
