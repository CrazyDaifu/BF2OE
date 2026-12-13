#pragma once

namespace bf2oe_renderer_image {
typedef unsigned char Byte;
typedef unsigned short Word;
typedef unsigned int U32;
typedef bool (*ReadRange)(void* module,const void* address,U32 bytes);
struct View { const Byte* base; U32 size; };
enum Reject { Accepted=0, MissingModule=1, BadDosHeader=2, BadNtHeader=3, WrongMachine=4, WrongOptionalHeader=5, BadImageLayout=6, MissingRva=7, UnreadableMemory=8 };
static Word read16(const Byte* p) { return Word(p[0])|(Word(p[1])<<8); }
static U32 read32(const Byte* p) { return U32(p[0])|(U32(p[1])<<8)|(U32(p[2])<<16)|(U32(p[3])<<24); }
static bool address(const Byte* base,U32 offset,const Byte*& result) {
 const U32 start=reinterpret_cast<U32>(base);if(offset>0xffffffffu-start)return false;
 result=reinterpret_cast<const Byte*>(start+offset);return true;
}
static bool contains(const View& image,U32 rva,U32 bytes) { return image.base&&rva<=image.size&&bytes<=image.size-rva; }
static bool rangeReadable(const View& image,void* module,ReadRange reader,U32 rva,U32 bytes) {
 const Byte* at=nullptr;return contains(image,rva,bytes)&&reader&&address(image.base,rva,at)&&reader(module,at,bytes);
}
static U32 inspect(void* module,View& image,ReadRange reader) {
 image.base=nullptr;image.size=0;const Byte* base=reinterpret_cast<const Byte*>(module);if(!base)return MissingModule;
 if(!reader||!reader(module,base,64))return UnreadableMemory;
 if(read16(base)!=0x5a4d)return BadDosHeader;const U32 peOffset=read32(base+0x3c);
 if(peOffset<64||peOffset>4096)return BadDosHeader;
 const Byte* nt=nullptr;if(!address(base,peOffset,nt))return BadImageLayout;
 if(!reader(module,nt,24))return UnreadableMemory;
 if(read32(nt)!=0x00004550u)return BadNtHeader;
 if(read16(nt+4)!=0x014cu)return WrongMachine;
 const U32 sectionCount=read16(nt+6),optionalBytes=read16(nt+20),characteristics=read16(nt+22);
 const Byte* optional=nullptr;if(!address(nt,24,optional))return BadImageLayout;
 if(optionalBytes<224)return WrongOptionalHeader;
 if(!reader(module,optional,64))return UnreadableMemory;
 if(read16(optional)!=0x010bu)return WrongOptionalHeader;
 const U32 imageBytes=read32(optional+56),headerBytes=read32(optional+60);
 if(!(characteristics&0x2000u)||!sectionCount||sectionCount>96||!imageBytes||
    headerBytes<peOffset+24u+224u||headerBytes>imageBytes)return BadImageLayout;
 image.base=base;image.size=imageBytes;return Accepted;
}
static U32 safeInspect(void* module,View& image,ReadRange reader) { return inspect(module,image,reader); }
static U32 crosshair(void* module,View* output,ReadRange reader) {
 View image={nullptr,0};U32 reason=safeInspect(module,image,reader);if(reason!=Accepted)return reason;
 // These are the renderer RVAs read or called by DynamicCrosshair::world().
 if(!rangeReadable(image,module,reader,0x23d098,4)||!rangeReadable(image,module,reader,0xc9c0,1)||
    !rangeReadable(image,module,reader,0x21c968,0x60))return UnreadableMemory;
 if(output)*output=image;return Accepted;
}
}
