#pragma once
// Chamber and optical declarations do not depend on specialized graph admission.
static void AmmoProfileConsume(const char* path,const WeaponProfileInput& input,
        const WeaponProfile::Profile& profile){
 if(input.status==ProfileNoVfs)return;
 ++AmmoProfile::debug.reads;
 if(input.status==ProfileMissing){++AmmoProfile::debug.missing;AmmoProfile::Remove(path);return;}
 if(input.status==ProfileMalformed){++AmmoProfile::debug.rejected;AmmoProfile::debug.lastError=input.error;AmmoProfile::Reject(path);return;}
 if(AmmoProfile::StoreProfile(path,profile))++AmmoProfile::debug.accepted;
}
static U AmmoProfileReadSource(void* fs,const char* path,char* bytes,U capacity){
 void* file=WeaponProfileOpen(fs,path);
 if(!file)return 0;
 const U total=WeaponProfileReadBounded(file,bytes,capacity);
 WeaponProfileClose(file);
 return total<capacity?total:0;
}
static bool AmmoProfileInferWeapon(void* fs,char* nativePath,char (&weapon)[96]){
 static char bytes[WeaponProfile::TweakSourceMaxBytes+1];
 char* extension=nativePath;
 for(char* at=nativePath;*at;++at)if(*at=='.')extension=at;
 if(WeaponProfile::EqualCommand(extension,".con")){
  const U wrapperLength=AmmoProfileReadSource(fs,nativePath,bytes,sizeof(bytes));
  const char tweak[]=".tweak";
  for(U i=0;i<sizeof(tweak);++i)extension[i]=tweak[i];
  if(!WeaponProfile::TweakWrapperIncludesSibling(bytes,wrapperLength,nativePath))return false;
 }
 const U tweakLength=AmmoProfileReadSource(fs,nativePath,bytes,sizeof(bytes));
 return WeaponProfile::TweakTemplateName(bytes,tweakLength,weapon);
}
static void AmmoProfileObserve(const char* source){
 char iniPath[AmmoProfile::PathBytes],nativePath[AmmoProfile::PathBytes];
 if(!AmmoProfile::Path(source,iniPath,nativePath))return;
 void* fs=WeaponProfileVfs();
 if(!fs)return;
 static WeaponProfile::Profile profile;
 WeaponProfileInput input=WeaponProfileReadInput(fs,iniPath,profile);
 if(input.status==ProfileParsed&&!AmmoProfileInferWeapon(fs,nativePath,profile.weapon))
  input={ProfileMalformed,WeaponProfile::MissingField,0,0,0};
 AmmoProfileConsume(iniPath,input,profile);
}
