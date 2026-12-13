// HUD aliases are virtual texture names, not necessarily standalone files.
// Read only the mounted AtlasList and its enabled TAI tables. The original
// hudBuilder texture command still owns atlas selection, UVs and rendering.
struct AtlasIconRow {char name[224];U hash,valid;};
struct AtlasImageRow {char name[192];U valid;};
static AtlasIconRow* AtlasIcons=0;
static AtlasImageRow AtlasImages[256];
static U AtlasIconCount=0,AtlasIconCapacity=0,AtlasImageCount=0;
static U AtlasIconGeneration=0,AtlasIconFs=0;
static bool AtlasIconBusy=false,AtlasIconInvalidated=false,AtlasIconComplete=false,AtlasIconBuildFailed=false;
static void ResetAtlasIcons(){
 if(AtlasIconBusy){AtlasIconInvalidated=true;return;}
 kitFree(AtlasIcons);AtlasIcons=0;AtlasIconCount=AtlasIconCapacity=AtlasImageCount=0;
 AtlasIconGeneration=AtlasIconFs=0;AtlasIconComplete=AtlasIconInvalidated=AtlasIconBuildFailed=false;
}
static char atlasFold(char c){if(c=='\\')return '/';return c>='A'&&c<='Z'?c+('a'-'A'):c;}
static U atlasHash(const char* value){U hash=2166136261u;while(*value)hash=(hash^(B)atlasFold(*value++))*16777619u;return hash;}
static bool atlasSame(const char* a,const char* b){while(*a&&atlasFold(*a)==atlasFold(*b)){++a;++b;}return !*a&&!*b;}
static bool atlasPrefix(const char* text,const char* prefix){while(*prefix)if(atlasFold(*text++)!=*prefix++)return false;return true;}
static bool atlasCanonical(const char* source,char* target,U capacity){
 U n=0;for(;source[n];n++){char c=atlasFold(source[n]);if(n+1>=capacity||!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c=='/')||(c=='.'&&n&&target[n-1]=='.'))return false;target[n]=c;}
 target[n]=0;return n&&target[0]!='/';
}
static U atlasOpen(U fs,const char* name){
 Str s;(*(Ctor*)0x87f46c)(&s,name);typedef U (__thiscall* Open)(U,Str*,U,U,U);
 U file=((Open)field(field(fs,0),24))(fs,&s,2,0,0);(*(Dtor*)0x87f228)(&s);return file;
}
static U atlasRead(U file,void* target,U size){typedef U (__thiscall* Read)(U,void*,U);return ((Read)field(field(file,0),16))(file,target,size);}
static void atlasClose(U file){typedef void (__thiscall* Close)(U);((Close)field(field(file,0),8))(file);}
static bool atlasLive(){return !AtlasIconInvalidated&&CustomKitP349Enabled&&AtlasIconGeneration&&AtlasIconGeneration==CustomKitP349ExternalTrace.generation&&AtlasIconFs==*(U*)0x9ffca8;}
// Sequential bounded reads preserve native mount precedence. No engine pointer
// survives a build or enters the cache; rows contain copied canonical names.
struct AtlasLines {
 U file,index,count,total;bool failed,eof;B bytes[512];
 AtlasLines(U value):file(value),index(0),count(0),total(0),failed(false),eof(false){}
 ~AtlasLines(){if(file)atlasClose(file);}
 int next(char* line,U capacity){
  U n=0;for(;;){
   if(index==count){if(eof){if(n){line[n]=0;return 1;}return 0;}count=atlasRead(file,bytes,sizeof(bytes));index=0;if(count>sizeof(bytes)||total+count>4194304u){failed=true;return -1;}total+=count;if(!count){eof=true;continue;}}
   char c=(char)bytes[index++];if(c=='\n'){line[n]=0;return 1;}if(c=='\r')continue;
   if(!c||n+1>=capacity){failed=true;return -1;}line[n++]=c;
  }
 }
};
static bool atlasReserve(){
 if(AtlasIconCount<AtlasIconCapacity)return true;if(AtlasIconCount>=8192)return false;
 U capacity=AtlasIconCapacity?AtlasIconCapacity*2:256;
 void* memory=kitReallocate(AtlasIcons,capacity*sizeof(AtlasIconRow));if(!memory)return false;
 AtlasIcons=(AtlasIconRow*)memory;AtlasIconCapacity=capacity;return true;
}
static bool atlasRemember(const char* name,bool valid){
 U hash=atlasHash(name);for(U i=0;i<AtlasIconCount;i++)if(AtlasIcons[i].hash==hash&&atlasSame(AtlasIcons[i].name,name)){if(!valid)AtlasIcons[i].valid=0;return true;}
 if(!atlasReserve())return false;AtlasIconRow& row=AtlasIcons[AtlasIconCount++];U i=0;do{row.name[i]=name[i];}while(name[i++]);row.hash=hash;row.valid=valid;return true;
}
static bool atlasImage(U fs,const char* path){
 char name[192];if(!atlasCanonical(path,name,sizeof(name)))return false;
 for(U i=0;i<AtlasImageCount;i++)if(atlasSame(AtlasImages[i].name,name))return AtlasImages[i].valid!=0;
 if(AtlasImageCount>=256){AtlasIconBuildFailed=true;return false;}
 AtlasImageRow& row=AtlasImages[AtlasImageCount++];U n=0;do{row.name[n]=name[n];}while(name[n++]);row.valid=0;
 U file=atlasOpen(fs,path);if(!file)return false;B header[128];U got=atlasRead(file,header,sizeof(header));atlasClose(file);
 if(got>=18&&!header[1]&&(header[2]==2||header[2]==10)&&(header[16]==24||header[16]==32)){
  U w=header[12]+256U*header[13],h=header[14]+256U*header[15];row.valid=w&&h&&w<=8192&&h<=8192;return row.valid!=0;
 }
 if(got!=128||*(U*)header!=0x20534444||*(U*)(header+4)!=124||*(U*)(header+76)!=32)return false;
 U h=*(U*)(header+12),w=*(U*)(header+16),flags=*(U*)(header+80),four=*(U*)(header+84);
 bool compressed=(flags&4)&&(four==0x31545844||four==0x33545844||four==0x35545844);
 bool argb=(flags&0x41)==0x41&&*(U*)(header+88)==32&&*(U*)(header+92)==0xff0000&&*(U*)(header+96)==0xff00&&*(U*)(header+100)==0xff&&*(U*)(header+104)==0xff000000;
 row.valid=w&&h&&w<=8192&&h<=8192&&(compressed||argb);return row.valid!=0;
}
static char* atlasSpace(char* text){while(*text==' '||*text=='\t')++text;return text;}
static char* atlasTrim(char* text){text=atlasSpace(text);U n=0;while(text[n])++n;while(n&&(text[n-1]==' '||text[n-1]=='\t'))text[--n]=0;return text;}
static bool atlasNumber(char* text,double* result){
 text=atlasTrim(text);bool negative=false;if(*text=='+'||*text=='-')negative=*text++=='-';
 U digits=0;double value=0,scale=1;while(*text>='0'&&*text<='9'){if(++digits>12)return false;value=value*10+(*text++-'0');}
 if(*text=='.'){++text;while(*text>='0'&&*text<='9'){if(++digits>18)return false;scale*=.1;value+=(*text++-'0')*scale;}}
 if(!digits)return false;if(*text=='e'||*text=='E'){++text;bool minus=false;if(*text=='+'||*text=='-')minus=*text++=='-';U exponent=0,count=0;while(*text>='0'&&*text<='9'){if(++count>3)return false;exponent=exponent*10+(*text++-'0');}if(!count||exponent>12)return false;while(exponent--)value*=minus?.1:10;}
 if(*atlasSpace(text))return false;*result=negative?-value:value;return true;
}
static bool atlasRecord(U fs,char* line){
 char* source=atlasSpace(line);if(!*source||*source=='#'||*source==';'||(*source=='/'&&source[1]=='/'))return true;
 char* stop=source;while(*stop&&*stop!=' '&&*stop!='\t')++stop;if(!*stop)return true;*stop++=0;
 char name[224];if(!atlasCanonical(source,name,sizeof(name))||!atlasPrefix(name,"menu/hud/texture/"))return true;
 char* parts[6];parts[0]=atlasSpace(stop);U count=1;for(char* p=parts[0];*p;p++)if(*p==','){*p=0;if(count>=6)return atlasRemember(name,false);parts[count++]=p+1;}
 if(count!=6)return atlasRemember(name,false);
 // Index is an atlas builder field; the physical DDS filename already names
 // the exact image. Still reject malformed or negative indices.
 char* index=atlasTrim(parts[1]);U digits=0;while(*index>='0'&&*index<='9'){++digits;++index;}bool valid=digits&&digits<=5&&!*index;
 double u,v,w,h;if(!atlasNumber(parts[2],&u)||!atlasNumber(parts[3],&v)||!atlasNumber(parts[4],&w)||!atlasNumber(parts[5],&h))valid=false;
 else if(u<0||v<0||w<=0||h<=0||u+w>1.000002||v+h>1.000002)valid=false;
 if(valid)valid=atlasImage(fs,atlasTrim(parts[0]));return atlasRemember(name,valid);
}
static bool atlasTable(U fs,const char* path){
 U file=atlasOpen(fs,path);if(!file)return true;AtlasLines input(file);char line[640];int result;
 while((result=input.next(line,sizeof(line)))>0){if(!atlasLive()||!atlasRecord(fs,line))return false;}return result==0&&!input.failed;
}
static bool atlasBuild(U fs){
 U file=atlasOpen(fs,"Menu/Atlas/AtlasList.con");if(!file)return true;AtlasLines input(file);char line[640];U tables=0,comment=0;int result;
 while((result=input.next(line,sizeof(line)))>0){
  if(!atlasLive())return false;char* command=atlasSpace(line);if(!*command||*command=='#'||(*command=='/'&&command[1]=='/'))continue;
  char* arg=command;while(*arg&&*arg!=' '&&*arg!='\t')++arg;if(*arg)*arg++=0;arg=atlasTrim(arg);
  if(comment){if((comment==2&&atlasSame(command,"endrem")&&!*arg)||(comment==1&&atlasSame(command,"rem")&&atlasSame(arg,"end")))comment=0;continue;}
  if(atlasSame(command,"beginrem")){if(*arg)return false;comment=2;continue;}if(atlasSame(command,"endrem"))return false;
  if(atlasSame(command,"rem")){if(atlasSame(arg,"begin"))comment=1;continue;}
  // These statements can change which tables actually load. Do not guess
  // their meaning or admit aliases from an unexecuted conditional/include.
  if(atlasSame(command,"if")||atlasSame(command,"else")||atlasSame(command,"elseif")||atlasSame(command,"endif")||atlasSame(command,"run")||atlasSame(command,"include"))return false;
  if(!atlasSame(command,"hudManager.addTextureAtlas"))continue;
  arg=atlasSpace(arg);if(*arg!='"')return false;++arg;char* end=arg;while(*end&&*end!='"')++end;if(!*end)return false;*end++=0;if(*atlasSpace(end))return false;
  char relative[192];if(!atlasCanonical(arg,relative,sizeof(relative))||atlasPrefix(relative,"menu/")||++tables>64)return false;
  U n=0;while(relative[n])++n;if(n<4||!atlasSame(relative+n-4,".tai"))return false;
  TextBuffer path;path.add("Menu/Atlas/");path.add(arg);if(!path.ok||!atlasTable(fs,path.b))return false;
 }return result==0&&!input.failed&&!comment;
}
static bool AtlasIconAvailable(const char* relative){
 if(AtlasIconBusy||!CustomKitP349Enabled||!CustomKitP349ExternalTrace.generation)return false;
 U fs=*(U*)0x9ffca8;if(!fs||field(fs,0)!=0x910950)return false;
 if(AtlasIconGeneration!=CustomKitP349ExternalTrace.generation||AtlasIconFs!=fs){
  ResetAtlasIcons();AtlasIconGeneration=CustomKitP349ExternalTrace.generation;AtlasIconFs=fs;AtlasIconBusy=true;
  bool complete=atlasBuild(fs)&&!AtlasIconBuildFailed;bool live=atlasLive();AtlasIconBusy=false;
  if(!live){ResetAtlasIcons();return false;}AtlasIconComplete=complete;
 }
 if(!AtlasIconComplete)return false;TextBuffer full;full.add("Menu/HUD/Texture/");full.add(relative);if(!full.ok)return false;
 U hash=atlasHash(full.b);for(U i=0;i<AtlasIconCount;i++)if(AtlasIcons[i].hash==hash&&atlasSame(full.b,AtlasIcons[i].name))return AtlasIcons[i].valid!=0;return false;
}
