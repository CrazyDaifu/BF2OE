#pragma once
#include "WeaponProfileParser.h"

namespace WeaponProfile {
static constexpr unsigned TweakSourceMaxBytes=64*1024;
namespace TweakSyntax {
struct Slice { const char* begin; unsigned size; };

inline bool Space(char c){return c==' '||c=='\t';}
inline Slice Read(const char*& at,const char* end){
 while(at<end&&Space(*at))++at;
 if(at==end)return {at,0};
 if(*at=='"'){
  const char* start=++at;
  while(at<end&&*at!='"')++at;
  if(at==end)return {nullptr,0};
  Slice token={start,(unsigned)(at-start)};++at;
  if(at<end&&!Space(*at))return {nullptr,0};
  return token;
 }
 const char* start=at;
 while(at<end&&!Space(*at))++at;
 return {start,(unsigned)(at-start)};
}
inline bool Is(Slice token,const char* word){
 unsigned n=0;
 for(;n<token.size&&word[n];++n)if(Fold(token.begin[n])!=Fold(word[n]))return false;
 return n==token.size&&!word[n];
}
inline char PathChar(char c){return c=='\\'?'/':Fold(c);}
inline bool IsPath(Slice token,const char* path){
 unsigned n=0;
 for(;n<token.size&&path[n];++n)if(PathChar(token.begin[n])!=PathChar(path[n]))return false;
 return n==token.size&&!path[n];
}

// Only complete lines and executable declarations participate. The untouched
// text is read as bytes because stock and mod comments need not be UTF-8.
struct Lines {
 const char *next,*end;
 unsigned comments=0,conditions=0;
 bool valid=true;
 Lines(const char* bytes,unsigned size):next(bytes),end(bytes+size){
  if(size>=3&&(unsigned char)bytes[0]==0xef&&(unsigned char)bytes[1]==0xbb&&
     (unsigned char)bytes[2]==0xbf)next+=3;
 }
 bool Next(Slice& command,const char*& args,const char*& finish){
  while(valid&&next<end){
   args=next;
   while(next<end&&*next!='\r'&&*next!='\n'){
    if(!*next){valid=false;return false;}
    ++next;
   }
   finish=next;
   while(next<end&&(*next=='\r'||*next=='\n'))++next;
   command=Read(args,finish);
   if(!command.begin){valid=false;return false;}
   if(Is(command,"beginRem")){++comments;continue;}
   if(Is(command,"endRem")){if(!comments)valid=false;else --comments;continue;}
   if(comments||!command.size||Is(command,"rem"))continue;
   if(Is(command,"if")){++conditions;continue;}
   if(Is(command,"else")||Is(command,"elseif")){if(!conditions)valid=false;continue;}
   if(Is(command,"endIf")){if(!conditions)valid=false;else --conditions;continue;}
   return true;
  }
  return false;
 }
 bool Complete()const{return valid&&!comments&&!conditions;}
};
}

inline bool TweakTemplateName(const char* bytes,unsigned size,char (&out)[96]){
 using namespace TweakSyntax;
 out[0]=0;
 if(!bytes||!size)return false;
 Lines lines(bytes,size);
 char selected[96]={};
 Slice command;const char *at,*end;
 while(lines.Next(command,at,end)){
  if(!Is(command,"ObjectTemplate.activeSafe")&&!Is(command,"ObjectTemplate.create"))continue;
  const Slice type=Read(at,end);
  if(!type.begin||!type.size)return false;
  if(!Is(type,"GenericFireArm"))continue;
  const Slice name=Read(at,end),extra=Read(at,end);
  if(lines.conditions||!name.begin||!name.size||name.size>=sizeof(selected)||!extra.begin||extra.size)return false;
  for(unsigned i=0;i<name.size;++i)if((unsigned char)name.begin[i]<32)return false;
  if(selected[0]){if(!Is(name,selected))return false;}
  else for(unsigned i=0;i<name.size;++i)selected[i]=name.begin[i];
 }
 if(!lines.Complete()||!selected[0])return false;
 for(unsigned i=0;;++i){out[i]=selected[i];if(!out[i])break;}
 return true;
}

inline bool TweakWrapperIncludesSibling(const char* bytes,unsigned size,const char* tweakPath){
 using namespace TweakSyntax;
 if(!bytes||!size||!tweakPath||!*tweakPath)return false;
 const char* sibling=tweakPath;
 for(const char* p=tweakPath;*p;++p)if(PathChar(*p)=='/')sibling=p+1;
 Lines lines(bytes,size);
 bool found=false;
 Slice command;const char *at,*end;
 while(lines.Next(command,at,end)){
  if(!Is(command,"include"))continue;
  Slice name=Read(at,end);const Slice extra=Read(at,end);
  if(found||lines.conditions||!name.begin||!extra.begin||extra.size)return false;
  if(name.size>=2&&name.begin[0]=='.'&&PathChar(name.begin[1])=='/'){name.begin+=2;name.size-=2;}
  if(!IsPath(name,sibling)&&!IsPath(name,tweakPath))return false;
  found=true;
 }
 return found&&lines.Complete();
}
}
