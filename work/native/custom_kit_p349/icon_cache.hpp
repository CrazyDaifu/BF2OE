// Private image cache only. A cache key is computed from the winning native
// stream bytes; it cannot admit equipment or override another mod's stale image.
static void appendHex(TextBuffer* text,U value){const char* digits="0123456789abcdef";for(U i=0;i<8;i++){char c[2]={digits[(value>>(28-i*4))&15],0};text->add(c);}}
static bool NormalizedIcon(char* path,U capacity){
 U fs=*(U*)0x9ffca8;if(!fs||field(fs,0)!=0x910950)return false;
 // The caller already resolved a physical filename or an atlas alias. Open
 // that exact name only; TGA/atlas art does not need this legacy DDS cache.
 TextBuffer name;name.add("Menu/HUD/Texture/");name.add(path);if(!name.ok)return false;
 U file=atlasOpen(fs,name.b);if(!file)return false;
 IconResourceReader input(file);B bytes[1024];if(!IconResource::read(input,bytes,128)||!IconResource::ddsMinimum(bytes)){atlasClose(file);return false;}
 U h=IconResource::word(bytes+12),w=IconResource::word(bytes+16);if(!(w&(w-1))&&!(h&(h-1))){atlasClose(file);return false;}
 U a=2166136261u,b=3335557771u,total=0,got=128;bool valid=true;
 do{if(got>sizeof(bytes)||total+got>2097152){valid=false;break;}for(U i=0;i<got;i++){a=(a^bytes[i])*16777619u;b=(b^bytes[i])*16777619u;}total+=got;got=input.Read(bytes,sizeof(bytes));}while(got);
 atlasClose(file);if(!valid)return false;
 TextBuffer key;key.add("Ingame/BF2OECKXP/normalized/");appendHex(&key,a);appendHex(&key,b);appendHex(&key,total);key.add(".dds");
 char verified[192];if(!key.ok||key.n>=capacity||ResolveIconResource(key.b,verified,sizeof(verified),false,false))return false;
 for(U i=0;i<=key.n;i++)path[i]=key.b[i];return true;
}

// A small per-mount/round result cache avoids rereading every visible image on
// each scroll/drag redraw. Cache the final path, including normalization, by
// the full declaration, never by basename. No engine stream pointer survives.
struct IconResultRow {char requested[192],resolved[192];U status,stamp;};
static IconResultRow IconResults[64];
static U IconResultCount=0,IconResultClock=0,IconResultFs=0,IconResultGeneration=0,IconResultRevision=0;
static bool IconResultBusy=false;
static void ResetIconResourceCache(){
 IconResultCount=IconResultClock=IconResultFs=IconResultGeneration=0;++IconResultRevision;
}
static U ResolveAvailableIcon(char* path,U capacity){
 char relative[192];U length,stem;if(!path||!capacity||!IconResource::path(path,relative,length,stem))return 1;
 U fs=*(U*)0x9ffca8,generation=CustomKitP349ExternalTrace.generation;
 if(!CustomKitP349Enabled||!generation||!fs||field(fs,0)!=0x910950){ResetIconResourceCache();return 2;}
 if(fs!=IconResultFs||generation!=IconResultGeneration){ResetIconResourceCache();IconResultFs=fs;IconResultGeneration=generation;}
 U now=++IconResultClock;
 for(U i=0;i<IconResultCount;++i)if(IconResource::same(relative,IconResults[i].requested)){
  IconResultRow& row=IconResults[i];row.stamp=now;return row.status?row.status:IconResource::copy(row.resolved,path,capacity)?0:1;
 }
 if(IconResultBusy)return 2;IconResultBusy=true;U revision=IconResultRevision;
 char resolved[192];U status=ResolveIconResource(relative,resolved,sizeof(resolved),true,true);if(!status)NormalizedIcon(resolved,sizeof(resolved));
 IconResultBusy=false;
 // A native read may re-enter round/HUD setup. Never publish an old result
 // after that invalidation or a filesystem replacement.
 if(revision!=IconResultRevision||!CustomKitP349Enabled||generation!=CustomKitP349ExternalTrace.generation||fs!=*(U*)0x9ffca8)return 2;
 if(status!=1){
  U at=IconResultCount;if(at<64)++IconResultCount;else{at=0;for(U i=1;i<64;++i)if(now-IconResults[i].stamp>now-IconResults[at].stamp)at=i;}
  IconResultRow& row=IconResults[at];IconResource::copy(relative,row.requested,sizeof(row.requested));row.resolved[0]=0;if(!status)IconResource::copy(resolved,row.resolved,sizeof(row.resolved));row.status=status;row.stamp=now;
 }
 return status?status:IconResource::copy(resolved,path,capacity)?0:1;
}
