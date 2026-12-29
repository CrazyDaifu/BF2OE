// One UTF-8 snapshot per loaded map. Publish only a complete file; no
// player IDs, choices, unlock progress or engine addresses are persisted.
static void exportCatalog(){
 static U generation=0,lastCount=0,lastKits=0,attempt=0;
 U current=CustomKitP349ExternalTrace.generation,count=CustomKitP349DirectoryTrace.count;
 if(!current||!count||CustomKitP349DirectoryTrace.overflow||!directoryReadLive()||
    (generation==current&&lastCount==count&&lastKits==CustomKitP349ExternalTrace.kitEvents)||!TravelerLogResolve())return;
 U tick=TravelerLogReadTick();if(attempt&&tick-attempt<1500)return;attempt=tick;
 typedef int (__stdcall* Move)(const unsigned short*,const unsigned short*,U);
 typedef int (__stdcall* Delete)(const unsigned short*);
 U kernel=(*(TravelerLogModule*)0x87f148)("kernel32.dll");if(!kernel)return;
 TravelerLogProc proc=*(TravelerLogProc*)0x87f14c;
 Move move=(Move)proc(kernel,"MoveFileExW");Delete remove=(Delete)proc(kernel,"DeleteFileW");
 static OwnedResourcePath::Wide dir[OwnedResourcePath::WideCapacity],dest[OwnedResourcePath::WideCapacity],tmp[OwnedResourcePath::WideCapacity];
 if(!move||!remove||!OwnedResourcePath::gameFile(dir,"BF2OE\\logs")||
    !OwnedResourcePath::gameFile(dest,"BF2OE\\logs\\loadout-catalog.tsv")||
    !OwnedResourcePath::gameFile(tmp,"BF2OE\\logs\\loadout-catalog.tsv.tmp"))return;
 if(!TravelerLogCreateDirectory(dir,0)&&TravelerLogReadError()!=183)return;
 void* file=TravelerLogCreateFile(tmp,0x40000000u,0,0,2,0x80,0);if(file==(void*)0xffffffffu)return;
 static char buffer[16384];U used=0,written=0,rows=0;bool ok=true;
 const char header[]="code\tteam\tkit\tslot\tlevel\tcategory\thud\r\n";
 copyBytes(buffer,header,sizeof(header)-1);used=sizeof(header)-1;
 for(U i=0;i<count&&directoryReadLive();++i){
  const DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];
  if(!safeName(row.name)||row.slot<1||row.slot>8||row.type!=*(U*)0x91c250||row.level>64||(row.status!=0&&row.status!=2))continue;
  TextBuffer line;line.add(row.name);
  U columns[]={row.team,row.kit,row.slot,row.level,category(row.name)};
  for(U c=0;c<5;++c){line.add("\t");line.number(columns[c]);}
  line.add("\t");char hud[192]={};U target=lookupTemplate(row.name);
  if(target&&templateName(target,row.name)&&!CustomKitP349ReadEquipmentHudName(target,current,hud,sizeof(hud))){
   for(U j=0;hud[j]&&line.n<252;++j){
    unsigned char ch=(unsigned char)hud[j];if(ch>=128)break;
    line.b[line.n++]=ch<32?' ':hud[j];
   }
   line.b[line.n]=0;
  }
  line.add("\r\n");
  if(used+line.n>sizeof(buffer)){
   if(!TravelerLogWriteBytes(file,buffer,used,&written,0)||written!=used){ok=false;break;}used=0;
  }
  copyBytes(buffer+used,line.b,line.n);used+=line.n;++rows;
 }
 ok=ok&&rows&&directoryReadLive()&&TravelerLogWriteBytes(file,buffer,used,&written,0)&&written==used;
 if(!TravelerLogCloseFile(file)||!ok||!move(tmp,dest,1)){remove(tmp);return;}
 generation=current;lastCount=count;lastKits=CustomKitP349ExternalTrace.kitEvents;attempt=0;
}
