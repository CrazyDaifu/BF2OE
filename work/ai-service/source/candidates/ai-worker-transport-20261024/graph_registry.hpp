#pragma once
#include <map>
#include <memory>
#include <filesystem>

// Startup-only owned graph catalogue. No game pointers or mutable graph updates.
namespace graph_registry {
struct Entry { uint64_t generation; std::filesystem::path path; };
struct Catalogue { bool shared=false; std::vector<Entry> entries; };
inline Catalogue read(const std::string& path,uint32_t maximum){
 std::ifstream file(path,std::ios::binary);char magic[8]={};file.read(magic,8);
 if(file.gcount()!=8)throw std::runtime_error("graph catalogue header");
 if(std::memcmp(magic,"AGRAPH01",8))return {false,{{0,path}}};
 Catalogue out;out.shared=true;const auto count=::read<uint32_t>(file);
 if(!count||count>maximum)throw std::runtime_error("graph catalogue count");
 std::map<uint64_t,bool> seen;
 for(uint32_t i=0;i<count;++i){const auto generation=::read<uint64_t>(file);const auto length=::read<uint32_t>(file);
  if(!generation||seen.count(generation)||!length||length>32768)throw std::runtime_error("graph catalogue identity/path");
  std::string name(length,'\0');if(!file.read(&name[0],length)||name.find('\0')!=std::string::npos)throw std::runtime_error("graph catalogue path bytes");
  seen[generation]=true;out.entries.push_back({generation,std::filesystem::u8path(name)});
 }
 if(file.peek()!=EOF)throw std::runtime_error("graph catalogue trailing bytes");return out;
}
inline void ready(uint32_t lane,unsigned threads,const std::vector<uint64_t>& generations){
 wire::Buffer b("RDY2");b.put(lane);b.put(threads);b.put(static_cast<uint32_t>(generations.size()));for(auto value:generations)b.put(value);b.send();
}
}
