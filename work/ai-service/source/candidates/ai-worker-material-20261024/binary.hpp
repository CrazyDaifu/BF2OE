#pragma once
#include <type_traits>

// Private little-endian worker transport. It never carries process pointers.
namespace wire {
constexpr uint32_t max_frame=67108864;
struct Buffer {
 std::string bytes;
 explicit Buffer(const char*tag){bytes.append(tag,4);}
 template<class T> void put(T x){static_assert(std::is_arithmetic<T>::value,"wire scalar");if(bytes.size()>max_frame-sizeof(x))throw std::runtime_error("wire response size");bytes.append(reinterpret_cast<const char*>(&x),sizeof(x));}
 void text(const std::string&x){if(x.size()>65535)throw std::runtime_error("wire string bound");put(static_cast<uint16_t>(x.size()));if(bytes.size()>max_frame-x.size())throw std::runtime_error("wire response size");bytes.append(x);}
 template<class T> void indices(const T&values){if(values.size()>10000000)throw std::runtime_error("wire vector bound");put(static_cast<uint32_t>(values.size()));for(auto x:values)put(static_cast<uint32_t>(x));}
 void send(){if(bytes.size()>max_frame)throw std::runtime_error("wire response size");const uint32_t size=static_cast<uint32_t>(bytes.size());std::cout.write(reinterpret_cast<const char*>(&size),4);std::cout.write(bytes.data(),size);std::cout.flush();if(!std::cout)throw std::runtime_error("wire output failed");}
};
inline void ready(uint32_t lane,unsigned threads,uint64_t generation){Buffer b("RDY1");b.put(lane);b.put(threads);b.put(generation);b.send();}
inline void bye(uint64_t completed){Buffer b("BYE1");b.put(completed);b.send();}
inline std::string receive(){uint32_t size=0;std::cin.read(reinterpret_cast<char*>(&size),4);if(std::cin.gcount()!=4)throw std::runtime_error("worker input closed without QUIT or partial header");if(size<4||size>max_frame)throw std::runtime_error("wire input size");std::string bytes(size,'\0');if(!std::cin.read(&bytes[0],size))throw std::runtime_error("truncated wire input");return bytes;}
inline void modes(){if(_setmode(_fileno(stdin),_O_BINARY)==-1||_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("wire binary mode failed");}
}
