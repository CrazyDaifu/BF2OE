// Host-provided presentation overrides are never consulted for admission.
struct CatalogEntry {U category,alias;char key[26],code[64];};
static CatalogEntry Catalog[128]={};
static U CatalogCount=0,AliasCount=0;
static void beginCatalog(){CatalogCount=AliasCount=0;}
static U catalogNibble(char value){
 if(value>='0'&&value<='9')return value-'0';
 value=unlockPolicyLower(value);return value>='a'&&value<='f'?10+value-'a':16;
}
static bool catalogCommand(const char* text){
 const char prefix[]="__ckxp_catalog_";
 if(!unlockPolicyPrefix(text,prefix))return false;
 if(!UnlockPolicyBuilding||CatalogCount>=128)return true;
 const char* next=text+sizeof(prefix)-1;
 CatalogEntry& e=Catalog[CatalogCount];
 if(!unlockPolicyNumber(next,8,'_',&e.category)||e.category>8||
    !unlockPolicyNumber(next,128,'_',&e.alias))return true;
 if(*next!='-'&&*next!='a')return true;
 ++next;U n=0;
 while(*next&&*next!='_'){
  if(n>=24||!next[1])return true;
  U hi=catalogNibble(next[0]),lo=catalogNibble(next[1]);
  if(hi>7||hi<2||lo>15)return true;
  e.key[n++]=(char)(hi*16+lo);next+=2;
 }
 e.key[n]=0;
 if(*next!='_'||!safeName(++next))return true;
 nameCopy(e.code,next);if(e.alias)++AliasCount;++CatalogCount;
 return true;
}
static const CatalogEntry* catalogEntry(const char* code){
 for(U i=0;i<CatalogCount;++i)if(equals(Catalog[i].code,code))return &Catalog[i];
 return 0;
}
