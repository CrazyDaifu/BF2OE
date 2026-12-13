// Bounded icon path/content checks only. The engine remains the pixel decoder.
// Reader::Read and Source::Check use the winning mounted stream, never ZIP scans.
namespace IconResource {
static unsigned word(const unsigned char* p){return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);}
static char fold(char c){if(c=='\\')return '/';return c>='A'&&c<='Z'?c+32:c;}
static bool same(const char* a,const char* b){while(*a&&fold(*a)==fold(*b)){++a;++b;}return !*a&&!*b;}
static bool path(const char* source,char* relative,unsigned& length,unsigned& stem){
 length=stem=0;if(!source)return false;
 for(;length<175&&source[length];++length){char c=source[length]=='\\'?'/':source[length];
  if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c=='/')||(c=='.'&&length&&relative[length-1]=='.'))return false;
  relative[length]=c;if(c=='.')stem=length;if(c=='/')stem=0;
 }relative[length]=0;return length&&!source[length]&&relative[0]!='/';
}
static bool copy(const char* source,char* target,unsigned capacity){
 if(!target||!capacity)return false;unsigned n=0;while(source[n]){if(n+1>=capacity)return false;++n;}
 for(unsigned i=0;i<=n;++i)target[i]=source[i];return true;
}
template<class Reader> static bool read(Reader& input,unsigned char* output,unsigned count){
 while(count){unsigned got=input.Read(output,count);if(!got||got>count)return false;output+=got;count-=got;}return true;
}
template<class Reader> static bool skip(Reader& input,unsigned count){
 unsigned char bytes[1024];while(count){unsigned take=count<sizeof(bytes)?count:sizeof(bytes);if(!read(input,bytes,take))return false;count-=take;}return true;
}
static unsigned ddsMinimum(const unsigned char* header){
 if(word(header)!=0x20534444||word(header+4)!=124||word(header+76)!=32)return 0;
 unsigned h=word(header+12),w=word(header+16),flags=word(header+80),four=word(header+84);
 if(!w||!h||w>4096||h>4096)return 0;
 if((flags&4)&&(four==0x31545844||four==0x33545844||four==0x35545844))return ((w+3)/4)*((h+3)/4)*(four==0x31545844?8:16);
 if((flags&0x41)==0x41&&word(header+88)==32&&word(header+92)==0xff0000&&word(header+96)==0xff00&&word(header+100)==0xff&&word(header+104)==0xff000000)return w*h*4;
 return 0;
}
template<class Reader> static bool supported(Reader& input){
 unsigned char header[128];if(!read(input,header,18))return false;
 // A damaged DDS signature/header must not fall through to a TGA guess.
 if(word(header)==0x20534444){if(!read(input,header+18,110))return false;unsigned needed=ddsMinimum(header);return needed&&skip(input,needed);}
 if(header[1]||(header[2]!=2&&header[2]!=10)||(header[16]!=24&&header[16]!=32))return false;
 unsigned w=header[12]+256u*header[13],h=header[14]+256u*header[15];if(!w||!h||w>4096||h>4096)return false;
 unsigned pixels=w*h,bytes=header[16]/8;if(!skip(input,header[0]))return false;
 if(header[2]==2)return skip(input,pixels*bytes);
 // Check RLE packet lengths, not pixel values. ID, origins, alpha conventions
 // and optional trailing/footer data remain owned by the native TGA decoder.
 while(pixels){unsigned char tag;if(!read(input,&tag,1))return false;unsigned count=(tag&127)+1;if(count>pixels||!skip(input,(tag&128)?bytes:count*bytes))return false;pixels-=count;}
 return true;
}
// Result: 0 resolved, 1 invalid path/output, 2 missing, 3 bad winning stream.
// Source::Check: 0 absent, 1 supported, 2 invalid. Never unwrap a lower mount.
template<class Source> static unsigned resolve(Source& source,const char* input,char* output,unsigned capacity,bool fallbacks=true,bool aliases=true){
 char relative[192];unsigned length,stem;if(!path(input,relative,length,stem))return 1;
 for(unsigned attempt=0;attempt<(fallbacks?3u:1u);++attempt){
  char candidate[192];unsigned size=attempt?(stem?stem:length):length;
  for(unsigned i=0;i<size;++i)candidate[i]=relative[i];candidate[size]=0;
  if(attempt){const char* suffix=attempt==1?".dds":".tga";for(unsigned i=0;i<=4;++i)candidate[size+i]=suffix[i];if(same(candidate,relative))continue;}
  unsigned status=source.Check(candidate);
  if(status==1)return copy(candidate,output,capacity)?0:1;
  if(status!=0)return 3;
  // An exact atlas alias is already a real logical texture. Keep its name;
  // a same-stem physical sibling must not replace the engine's atlas choice.
  if(!attempt&&aliases&&source.Alias(relative))return copy(relative,output,capacity)?0:1;
 }
 return 2;
}
}
