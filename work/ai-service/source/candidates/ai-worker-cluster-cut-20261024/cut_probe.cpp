// Bounded helper-only edge cases. This does not impersonate native consumption.
#define main owned_model_main
#include "cluster_model.cpp"
#undef main
#include <cassert>

int main(){
 Graph g;g.clusters.resize(3);g.clusters[0].firstportal=0;g.clusters[0].degree=1;
 g.clusters[1].firstportal=1;g.clusters[1].degree=1;g.clusters[2].firstportal=2;g.clusters[2].degree=0;
 g.portals.resize(2);g.portals[0].destination=1;g.portals[1].destination=2;
 Job j{};j.start=0;j.goal=2;j.enabled_overlay={1,0,1};Result a;
 assert(make_unreachable_cut(g,j,a)&&a.cut_node_count==3&&a.cut_member_count==1&&a.cut_edge_count==1&&a.cut_bitmap==std::vector<uint8_t>{1});
 j.enabled_overlay[1]=1;Result reachable;assert(!make_unreachable_cut(g,j,reachable));
 j.enabled_overlay[1]=0;j.start=2;Result same;assert(!make_unreachable_cut(g,j,same));j.start=0;
 j.goal=3;Result badid;assert(!make_unreachable_cut(g,j,badid));j.goal=2;
 j.enabled_overlay[2]=0;Result disabled;assert(!make_unreachable_cut(g,j,disabled));j.enabled_overlay[2]=1;
 j.enabled_overlay[0]=2;Result badbool;assert(!make_unreachable_cut(g,j,badbool));j.enabled_overlay[0]=1;
 g.portals[0].destination=3;Result baddst;assert(!make_unreachable_cut(g,j,baddst));g.portals[0].destination=1;
 g.clusters[0].firstportal=2;Result span;assert(!make_unreachable_cut(g,j,span));g.clusters[0].firstportal=0;
 Graph empty;Job ej{};Result er;assert(!make_unreachable_cut(empty,ej,er));
 Graph large;large.clusters.resize(8193);Job lj{};lj.start=0;lj.goal=1;lj.enabled_overlay.resize(8193,1);Result lr;assert(!make_unreachable_cut(large,lj,lr));
 large.clusters.resize(8192);lj.enabled_overlay.resize(8192);Result exactly;assert(make_unreachable_cut(large,lj,exactly)&&exactly.cut_bitmap.size()==1024&&exactly.cut_member_count==1&&exactly.cut_edge_count==0);
 Graph edges;edges.clusters.resize(3);edges.clusters[0].degree=65535;edges.clusters[1].firstportal=65535;edges.clusters[1].degree=2;edges.portals.resize(65537);
 for(auto&p:edges.portals)p.destination=65535;edges.portals[0].destination=1;
 Job edgejob{};edgejob.start=0;edgejob.goal=2;edgejob.enabled_overlay={1,1,1};Result over;
 assert(!make_unreachable_cut(edges,edgejob,over));edges.clusters[1].degree=1;Result exactedge;
 assert(make_unreachable_cut(edges,edgejob,exactedge)&&exactedge.cut_edge_count==65536&&exactedge.cut_member_count==2);
 std::cout<<"{\"passed\":true,\"groups\":5,\"max_nodes\":8192,\"max_edges\":65536}\n";
}
