// Offline numeric regression for search/prepared coordinate agreement.
#define main local_model_main_for_precision_test
#include "local_model.cpp"
#undef main
#include <cassert>

template<class T> void append(std::ostream& out, T value) {
 out.write(reinterpret_cast<const char*>(&value), sizeof(value));
}
void vec(std::ostream& out, float x, float y, float z) {
 append(out,x);append(out,y);append(out,z);
}
void check(float first, float second, bool slope, float expected_midpoint,
           bool expected_slope, unsigned axis) {
 // Two polygons and one portal. Both normals are flat, so a slope edge
 // contributes distance + 1. The goal is on the same axis at 1.25.
 std::ostringstream bytes(std::ios::binary);bytes.write("PASTAR01",8);
 for(uint32_t n:{2u,2u,4u,4u,1u,0u})append(bytes,n);append(bytes,uint64_t(7));
 for(uint32_t i=0;i<2;++i){append(bytes,uint8_t(2));append(bytes,uint8_t(0));append(bytes,uint16_t(0));append(bytes,i*2);vec(bytes,0,1,0);}
 std::array<float,3> a{},b{};a[axis]=first;b[axis]=second;
 vec(bytes,a[0],a[1],a[2]);vec(bytes,b[0],b[1],b[2]);
 for(uint32_t n:{0u,1u,0u,1u})append(bytes,n);
 for(uint32_t n:{1u,UINT32_MAX,UINT32_MAX,UINT32_MAX})append(bytes,n);
 append(bytes,1.f);
 std::istringstream input(bytes.str(),std::ios::binary);Graph graph;assert(load(input,graph).empty());
 const Vec portal=graph.portals[0].p;
 const double actual[3]={portal.x,portal.y,portal.z};
 assert(actual[axis]==expected_midpoint);
 for(unsigned i=0;i<3;++i)if(i!=axis)assert(actual[i]==0.);
 Job job{};job.id=1;job.generation=1;job.start=0;job.goal=1;job.slope_mode=1;job.flag34=slope?1:0;
 job.xyz[axis+3]=prepared::bits(1.25f);
 const auto result=solve(graph,job);assert(result.status=="found");
 assert(result.path==std::vector<uint32_t>({0,1}));assert(result.expansions==1);
 const double first_edge=double(expected_midpoint)+(slope&&expected_slope?1.:0.);
 const double final_edge=1.25-double(expected_midpoint)+(slope?1.:0.);
 assert(std::abs(result.cost-(first_edge+final_edge))<1e-12);
 // Check the actual prepared node independently of the search result's cost.
 const std::string raw=bytes.str();const auto* p=reinterpret_cast<const unsigned char*>(raw.data());
 char error[256]={};std::unique_ptr<prepared::Geometry> geometry(prepared::create_geometry(
  p+40,40,p+80,24,p+104,16,p+120,16,p+136,4,2,2,4,4,error,sizeof(error)));
 assert(geometry);std::array<uint32_t,22> nodes{};const uint32_t path[2]={0,1},ordinal[1]={0};
 assert(prepared::build_nodes(geometry.get(),path,2,ordinal,job.xyz,job.flag34,job.slope_mode,0x10000,nodes.data(),nodes.size(),error,sizeof(error)));
 assert(prepared::number(nodes[11+8+axis])==expected_midpoint);
 assert(std::abs(double(prepared::number(nodes[17]))-result.cost)<1e-6);
}
int main() {
 const float below=std::nextafter(.25f,0.f),above=std::nextafter(.25f,1.f);
 for(unsigned axis=0;axis<3;++axis){
  // Halfway below the gate rounds to .25; the old double portal skipped it.
  check(below,.25f,true,.25f,true,axis);
  check(below,below,true,below,false,axis);
  check(.25f,.25f,true,.25f,true,axis);
  check(.25f,above,true,.25f,true,axis);
  check(above,above,true,above,true,axis);
  check(below,.25f,false,.25f,true,axis);
 }
 std::cout<<"PASS 18 search/prepared portal boundary cases\n";
}
