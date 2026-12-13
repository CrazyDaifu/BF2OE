// Algorithm and graph contract are unchanged from the accepted model worker.
#define main legacy_main
#define emit legacy_emit
#include "../ai-cluster-pending-20261023/worker.cpp"
#undef main
#undef emit
#include "binary.hpp"

void binary_emit(const Graph&g,const std::vector<Job>&jobs,const std::vector<Result>&results,unsigned threads,double ms,uint64_t batch){
 auto published=stamp();wire::Buffer b("RES1");b.put(uint32_t(2));b.put(batch);b.put(g.generation);b.put(threads);b.put(ms);b.put(published.tsc);b.put(published.aux);b.put(static_cast<uint32_t>(jobs.size()));
 for(size_t i=0;i<jobs.size();++i){const auto&j=jobs[i];const auto&r=results[i];b.put(j.id);b.put(j.generation);b.text(r.status);b.put(r.expansions);b.put(r.updates);b.put(r.reopens);b.put(r.finished_tsc);b.put(r.finished_aux);b.put(r.counter);b.indices(r.path);b.put(static_cast<uint32_t>(r.nodes.size()));for(const auto&n:r.nodes)b.put(static_cast<uint32_t>(n.incoming));b.indices(r.reads.clusters);b.indices(r.reads.portals);b.indices(r.reads.weights);b.put(static_cast<uint32_t>(r.nodes.size()));for(const auto&n:r.nodes){b.put(n.g);b.put(n.f);b.put(n.depth);}
 }b.send();
}
int main(int argc,char**argv){try{
 require_clock();if(argc!=4||std::string(argv[1])!="--serve-binary")throw std::runtime_error("usage: cluster_worker.exe --serve-binary graph.bin threads");
 const unsigned count=static_cast<unsigned>(std::stoul(argv[3]));if(!count||count>64)throw std::runtime_error("thread range");
 std::ifstream in(argv[2],std::ios::binary);Graph graph;auto initial=load(in,graph);if(!initial.empty())throw std::runtime_error("serve graph must have zero jobs");Pool pool(graph,count);wire::modes();wire::ready(2,count,graph.generation);uint64_t completed=0;
 for(;;){const auto bytes=wire::receive();if(bytes=="QUIT"){wire::bye(completed);return 0;}std::istringstream frame(bytes,std::ios::binary);char op[4];frame.read(op,4);if(std::memcmp(op,"CLJB",4))throw std::runtime_error("cluster wire command");const auto batch=read<uint64_t>(frame),generation=read<uint64_t>(frame);const auto nj=read<uint32_t>(frame);if(!batch||generation!=graph.generation||nj>100000||bytes.size()!=24ull+60ull*nj)throw std::runtime_error("cluster wire identity/count");std::vector<Job> jobs(nj);for(auto&j:jobs)j=readjob(frame);double ms=0;auto output=pool.run(jobs,ms);binary_emit(graph,jobs,output,count,ms,batch);++completed;}
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
