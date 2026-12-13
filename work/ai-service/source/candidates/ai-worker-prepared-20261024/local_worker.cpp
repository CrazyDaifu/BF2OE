// Accepted success algorithm plus a narrow owned negative-goal certificate.
#define main legacy_main
#define emit legacy_emit
#include "local_model.cpp"
#undef main
#undef emit
#include "binary.hpp"

void binary_emit(const Graph&g,const std::vector<Job>&jobs,const std::vector<Result>&results,unsigned threads,double ms,uint64_t batch){
 auto published=stamp();wire::Buffer b("RES3");b.put(uint32_t(1));b.put(batch);b.put(g.generation);b.put(threads);b.put(ms);b.put(published.tsc);b.put(published.aux);b.put(static_cast<uint32_t>(jobs.size()));
 for(size_t i=0;i<jobs.size();++i){const auto&j=jobs[i];const auto&r=results[i];b.put(j.id);b.put(j.generation);b.text(r.status);b.text(r.terminal_reason);b.put(r.terminal_polygon);b.put(r.cost);b.put(r.expansions);b.put(r.updates);b.put(r.reopens);b.put(r.hash);b.put(r.finished_tsc);b.put(r.finished_aux);b.indices(r.path);
  b.put(static_cast<uint32_t>(r.steps.size()));for(auto k:r.steps){const auto&p=g.portals[k];b.put(p.from);b.put(p.ordinal);b.put(p.to);}b.text(r.prepared_status);
  // Only g/f/XYZ are additional information. Zero words, polygon/depth and
  // canonical parent links are determined by the already transmitted path.
  b.put(static_cast<uint32_t>(r.prepared_words.size()/11*5));
  for(size_t n=0;n<r.prepared_words.size()/11;++n)for(unsigned k:{5u,6u,8u,9u,10u})b.put(r.prepared_words[n*11+k]);
 }b.send();
}
int main(int argc,char**argv){try{
 require_clock();if(argc!=4||std::string(argv[1])!="--serve-binary")throw std::runtime_error("usage: local_worker.exe --serve-binary graph.bin threads");
 const unsigned count=static_cast<unsigned>(std::stoul(argv[3]));if(!count||count>64)throw std::runtime_error("thread range");
 std::ifstream in(argv[2],std::ios::binary);Graph graph;auto initial=load(in,graph);if(!initial.empty())throw std::runtime_error("serve graph must have zero jobs");auto geometry=load_prepared_geometry(argv[2]);prepared_geometry=geometry.get();Pool pool(graph,count);wire::modes();wire::ready(1,count,graph.generation);uint64_t completed=0;
 for(;;){const auto bytes=wire::receive();if(bytes=="QUIT"){wire::bye(completed);return 0;}std::istringstream frame(bytes,std::ios::binary);char op[4];frame.read(op,4);if(std::memcmp(op,"JOB2",4))throw std::runtime_error("local wire command");const auto batch=read<uint64_t>(frame),generation=read<uint64_t>(frame);const auto nj=read<uint32_t>(frame);if(!batch||generation!=graph.generation||nj>100000||bytes.size()<24ull+72ull*nj)throw std::runtime_error("local wire identity/count");std::vector<Job> jobs(nj);for(auto&j:jobs){j=readjob(frame);readsets(frame,j);}if(frame.peek()!=EOF)throw std::runtime_error("trailing local frame");double ms=0;auto output=pool.run(jobs,ms);binary_emit(graph,jobs,output,count,ms,batch);++completed;}
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
