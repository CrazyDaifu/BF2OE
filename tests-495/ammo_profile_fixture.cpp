#include <cassert>
#include <cstring>
#include <string>
#include <cstdio>
#include "AmmoProfilePolicy.h"
#include "LensProfilePolicy.h"
#include "RoundAmmoAccounting.h"
using namespace WeaponProfile;
int main(){
 Parser parser;Profile p;const std::string h="rem fixture\n";
 // The fixture supplies the identity that the runtime reads from .tweak.
 auto read=[&](const std::string& s,const char* weapon="five_round_sniper"){
  if(!parser.Read(s.data(),s.size(),p))return false;
  assert(!p.weapon[0]);AmmoProfile::Copy(p.weapon,weapon);return true;
 };
 assert(read(h)&&p.chamber==ChamberDefault&&!p.actionDeclarations);
 assert(read(h+"Ammo.chamber on\n")&&p.chamber==ChamberOn);
 assert(read(h+"aMmO.ChAmBeR OFF\n")&&p.chamber==ChamberOff);
 for(const char* v:{"true","false","1","0","auto","\"on\"","ON extra"})assert(!read(h+"Ammo.chamber "+v+"\n"));
 assert(!read(h+"Ammo.chamber on\nAmmo.CHAMBER off\n")&&parser.error==Duplicate);
 assert(!read("{\"weapon\":\"five_round_sniper\"}")&&parser.error==LegacyFormat);
 assert(read(h+"Ammo.chamber on\nCandidate.deploy.1 off\n")&&p.actionDeclarations);
 assert(!read(h+"Reload.fast.speed 1.3\n")&&parser.error==UnknownField);
 assert(!read(h+"WeaponProfile.weapon fake\n")&&parser.error==UnknownField);
 assert(read(h+"Sound.reload.normal.1 off\n")&&p.actionDeclarations);
 for(unsigned cap:{1u,5u,6u,7u,30u,75u,76u,80u,81u,10000u}){
  assert(AmmoProfile::Eligible(true,ChamberOn,cap,1000,1));
  assert(!AmmoProfile::Eligible(false,ChamberOn,cap,0,10000));
  assert(!AmmoProfile::Eligible(true,ChamberOff,cap,0,10000));
  const bool inDefaultRange=cap>=7&&cap<=75;
  assert(AmmoProfile::Eligible(true,ChamberDefault,cap,6,75)==inDefaultRange);
  assert(AmmoProfile::Eligible(true,ChamberDefault,cap,1001,75)==inDefaultRange);
  assert(AmmoProfile::Eligible(true,ChamberDefault,cap,6,0)==inDefaultRange);
  assert(AmmoProfile::Eligible(true,ChamberDefault,cap,6,10001)==inDefaultRange);
  assert(AmmoProfile::Eligible(true,ChamberDefault,cap,6,80)==(cap>=7&&cap<=80));
  assert(!AmmoProfile::Eligible(true,ChamberDefault,cap,75,75));
  assert(!AmmoProfile::Eligible(true,ChamberDefault,cap,80,75));
 }
 assert(!AmmoProfile::Eligible(true,ChamberOn,0,0,75));
 assert(!AmmoProfile::Eligible(true,ChamberOn,10001,0,10000));
 assert(AmmoProfile::Eligible(true,ChamberDefault,1,0,1));
 assert(AmmoProfile::Eligible(true,ChamberDefault,6,5,75));
 assert(!AmmoProfile::Eligible(true,ChamberDefault,7,7,75));
 assert(AmmoProfile::Eligible(true,ChamberDefault,76,6,76));
 assert(AmmoProfile::Eligible(true,ChamberDefault,10000,6,10000));
 assert(!AmmoProfile::Eligible(true,ChamberDefault,10001,6,10000));
 char path[AmmoProfile::PathBytes];
 const char* sniper="Objects/Weapons/Handheld/folder_other/BF2OE/sniper.ini";
 const char* revolver="Objects/Weapons/Handheld/folder_other/BF2OE/revolver.ini";
 const char* duplicate="Objects/Weapons/Handheld/duplicate_folder/BF2OE/sniper.ini";
 assert(AmmoProfile::LookupSideZoomFovMilli("five_round_sniper",17)==SideZoomFovUnconfigured);
 assert(read(h+"Aim.side.zoomFov\n")&&AmmoProfile::StoreProfile(sniper,p));
 assert(AmmoProfile::LookupSideZoomFovMilli("five_round_sniper",17)==SideZoomFovInherit);
 assert(read(h+"Aim.side.zoomFov 0\n")&&AmmoProfile::StoreProfile(sniper,p));
 assert(AmmoProfile::LookupSideZoomFovMilli("FIVE_ROUND_SNIPER",17)==0);
 assert(read(h+"Aim.side.zoomFov 0.8\n")&&AmmoProfile::StoreProfile(duplicate,p));
 assert(AmmoProfile::LookupSideZoomFovMilli("five_round_sniper",17)==SideZoomFovUnconfigured);
 AmmoProfile::Remove(sniper);
 assert(AmmoProfile::LookupSideZoomFovMilli("five_round_sniper",17)==800);
 AmmoProfile::Reject(duplicate);
 assert(AmmoProfile::LookupSideZoomFovMilli("five_round_sniper",17)==SideZoomFovUnconfigured);
 AmmoProfile::Remove(duplicate);
 assert(read(h+"Crawl.mode\n")&&p.crawlMode==CrawlInherit);
 assert(read(h+"Crawl.mode 0\n")&&p.crawlMode==CrawlOff&&!p.actionDeclarations);
 assert(AmmoProfile::StoreProfile(sniper,p)&&AmmoProfile::crawlOverrides==1);
 assert(AmmoProfile::LookupCrawl("FIVE_ROUND_SNIPER",17)==CrawlOff);
 assert(read(h+"Crawl.mode 1\nCrawl.mode\n")&&p.crawlMode==CrawlGrounded);
 assert(AmmoProfile::StoreProfile(sniper,p)&&AmmoProfile::crawlOverrides==1);
 assert(AmmoProfile::LookupCrawl("five_round_sniper",17)==CrawlGrounded);
 assert(read(h+"Crawl.mode 2\n")&&p.crawlMode==CrawlReplacement);
 assert(AmmoProfile::StoreProfile(duplicate,p)&&AmmoProfile::crawlOverrides==2);
 assert(AmmoProfile::LookupCrawl("five_round_sniper",17)==CrawlInherit);
 AmmoProfile::Remove(sniper);
 assert(AmmoProfile::crawlOverrides==1&&AmmoProfile::LookupCrawl("five_round_sniper",17)==CrawlReplacement);
 AmmoProfile::Reject(duplicate);
 assert(!AmmoProfile::crawlOverrides&&AmmoProfile::LookupCrawl("five_round_sniper",17)==CrawlInherit);
 AmmoProfile::Remove(duplicate);
 for(const char* s:{"3","off","-1","1.0","\"2\"","22"})
  assert(!read(h+"Crawl.mode "+s+"\n")&&parser.error==UnsupportedValue);
 assert(!read(h+"Crawl.mode 0\nCrawl.mode 2\n")&&parser.error==Duplicate);
 assert(read(h+"Reload.ads\n")&&p.adsReload==ToggleDefault&&!p.actionDeclarations);
 assert(read(h+"rElOaD.AdS ON\n")&&p.adsReload==ToggleOn&&!p.actionDeclarations);
 assert(AmmoProfile::StoreProfile(sniper,p)&&AmmoProfile::adsReloadDisabled==0);
 assert(AmmoProfile::AdsReloadAllowed("five_round_sniper",17));
 assert(read(h+"Ammo.chamber on\nReload.ads off\nCrawl.mode 2\nHud.crosshair.side 4\n")&&p.adsReload==ToggleOff&&!p.actionDeclarations);
 assert(AmmoProfile::StoreProfile(sniper,p)&&AmmoProfile::adsReloadDisabled==1);
 assert(!AmmoProfile::AdsReloadAllowed("FIVE_ROUND_SNIPER",17));
 assert(AmmoProfile::AdsReloadAllowed("unconfigured",12));
 assert(AmmoProfile::StoreProfile(duplicate,p)&&AmmoProfile::adsReloadDisabled==2);
 assert(AmmoProfile::AdsReloadAllowed("five_round_sniper",17)); // ambiguous source follows global
 AmmoProfile::Remove(sniper);
 assert(AmmoProfile::adsReloadDisabled==1&&!AmmoProfile::AdsReloadAllowed("five_round_sniper",17));
 AmmoProfile::Reject(duplicate);
 assert(!AmmoProfile::adsReloadDisabled&&AmmoProfile::AdsReloadAllowed("five_round_sniper",17));
 assert(read(h+"Reload.ads off\n","RIF_MCX_MULTI")&&AmmoProfile::StoreProfile(duplicate,p));
 assert(AmmoProfile::adsReloadDisabled==1&&!AmmoProfile::AdsReloadAllowed("rif_mcx_multi",13));
 assert(read(h+"Reload.ads on\n","RIF_MCX_MULTI")&&AmmoProfile::StoreProfile(duplicate,p));
 assert(!AmmoProfile::adsReloadDisabled&&AmmoProfile::AdsReloadAllowed("rif_mcx_multi",13));
 AmmoProfile::Remove(duplicate);
 for(const char* s:{"0","1","true","false","auto","\"off\""})
  assert(!read(h+"Reload.ads "+s+"\n")&&parser.error==UnsupportedValue);
 assert(!read(h+"Reload.ads off extra\n")&&parser.error==Syntax);
 assert(!read(h+"Reload.ads off\nReload.ADS on\n")&&parser.error==Duplicate);
 assert(AmmoProfile::Path("Objects/Weapons/Handheld/folder_other/sniper.tweak",path)&&!std::strcmp(path,sniper));
 assert(AmmoProfile::Path("weapons/handheld/folder_other/sniper.con",path)&&!std::strcmp(path,sniper));
 assert(AmmoProfile::Path("/OBJECTS\\WEAPONS\\HANDHELD\\folder_other\\revolver.TWEAK",path)&&!std::strcmp(path,revolver));
 for(const char* s:{"","O","Weapons/Handheld/","Objects/Weapons/Handheld/../a.con","Objects/Weapons/Handheld/a/../b.con","Objects/Weapons/Handheld/a/BF2OE/weapon.con","Objects/Weapons/Handheld/a/BF2OE/a.ini","Objects/Weapons/Handheld/a/a.inc","Objects/Weapons/Handheld/a/noextension","Objects/Weapons/Handheld/a/a.weak","C:/Objects/Weapons/Handheld/a/a.con","Other/Weapons/Handheld/a/a.con","Objects/Weapons/Handheld/a//a.con"})assert(!AmmoProfile::Path(s,path));
 assert(!AmmoProfile::Path(("Objects/Weapons/Handheld/"+std::string(96,'a')+"/a.con").c_str(),path));
 assert(!AmmoProfile::Path(("Weapons/Handheld/"+std::string(95,'a')+"/"+std::string(70,'b')+".con").c_str(),path));
 // Missing sidecars do not consume slots.
 for(unsigned i=0;i<AmmoProfile::Limit+100;i++){char missing[32];std::snprintf(missing,sizeof(missing),"missing_%u.ini",i);AmmoProfile::Remove(missing);}
 assert(!AmmoProfile::debug.overflow);
 assert(read(h+"Ammo.chamber on\nLens.PostProcess 1\n")&&AmmoProfile::StoreProfile(sniper,p));
 assert(AmmoProfile::Lookup("FIVE_ROUND_SNIPER",17)==ChamberOn);
 assert(LensProfile::Lookup("five_round_sniper",17)==(bf2oe_lens_effect::Magnification|bf2oe_lens_effect::Thermal));
 assert(read(h+"Lens.Magnification 0\nLens.PostProcess 2\n","enemy_highlight")&&AmmoProfile::StoreProfile("enemy_highlight.ini",p));
 assert(LensProfile::Lookup("enemy_highlight",15)==bf2oe_lens_effect::EnemyHighlight);
 assert(read(h+"Lens.PostProcess 2\n","enemy_highlight")&&AmmoProfile::StoreProfile("enemy_highlight.ini",p));
 assert(LensProfile::Lookup("enemy_highlight",15)==(bf2oe_lens_effect::EnemyHighlight|bf2oe_lens_effect::Magnification));
 AmmoProfile::Remove("enemy_highlight.ini");
 assert(read(h+"Ammo.chamber off\nLens.Magnification 0\n","six_round_revolver")&&AmmoProfile::StoreProfile(revolver,p));
 assert(AmmoProfile::Lookup("six_round_revolver",18)==ChamberOff);
 assert(LensProfile::Lookup("six_round_revolver",18)==0);
 assert(AmmoProfile::Lookup("unconfigured",12)==ChamberDefault);
 assert(read(h+"Ammo.chamber off\n")&&AmmoProfile::StoreProfile(sniper,p));
 assert(AmmoProfile::Lookup("five_round_sniper",17)==ChamberOff);
 assert(read(h+"Ammo.chamber on\nLens.PostProcess 1\n")&&AmmoProfile::StoreProfile(sniper,p));
 assert(AmmoProfile::StoreProfile(duplicate,p));
 assert(AmmoProfile::Lookup("five_round_sniper",17)==ChamberOff&&AmmoProfile::debug.conflicts);
 assert(LensProfile::Lookup("five_round_sniper",17)==bf2oe_lens_effect::Magnification);
 AmmoProfile::Remove(duplicate);
 assert(AmmoProfile::Lookup("five_round_sniper",17)==ChamberOn);
 assert(AmmoProfile::Lookup("six_round_revolver",18)==ChamberOff); // swap-remove preserves other entry
 AmmoProfile::Reject(sniper);assert(AmmoProfile::Lookup("five_round_sniper",17)==ChamberOff);
 assert(LensProfile::Lookup("five_round_sniper",17)==bf2oe_lens_effect::Magnification);
 assert(read(h+"Ammo.chamber on\nLens.PostProcess 1\n")&&AmmoProfile::StoreProfile(sniper,p));
 assert(read(h+"Ammo.chamber off\nLens.Magnification 0\n","six_round_revolver")&&AmmoProfile::StoreProfile(revolver,p));
 assert(read(h,"ordinary_default")&&AmmoProfile::StoreProfile("ordinary.ini",p));
 for(unsigned i=AmmoProfile::count;i<AmmoProfile::Limit;i++){
  char name[48];std::snprintf(name,sizeof(name),"entry_%u",i);
  assert(read(h,name));
  assert(AmmoProfile::StoreProfile(name,p));
 }
 assert(read("Ammo.chamber on\nLens.PostProcess 1\n","overflow_weapon"));
 assert(!AmmoProfile::StoreProfile("overflow.ini",p)&&AmmoProfile::debug.overflow==1);
 assert(AmmoProfile::Lookup("five_round_sniper",17)==ChamberOn);
 assert(AmmoProfile::Lookup("six_round_revolver",18)==ChamberOff);
 assert(AmmoProfile::Lookup("ordinary_default",16)==ChamberDefault);
 assert(AmmoProfile::Lookup("overflow_weapon",15)==ChamberDefault);
 assert(AmmoProfile::Lookup("unconfigured",12)==ChamberDefault);
 assert(LensProfile::Lookup("five_round_sniper",17)==(bf2oe_lens_effect::Magnification|bf2oe_lens_effect::Thermal));
 assert(LensProfile::Lookup("overflow_weapon",15)==bf2oe_lens_effect::Magnification);
 AmmoProfile::Remove("entry_3");
 assert(AmmoProfile::StoreProfile("overflow.ini",p));
 assert(AmmoProfile::Lookup("overflow_weapon",15)==ChamberOn);
 assert(AmmoProfile::Lookup("five_round_sniper",17)==ChamberOn);
 // Production arithmetic after scope resolved eligibility: exact 5+1, normal
 // conserves ammunition, empty stays 5, OFF stays 6, fast discards magazine only.
 unsigned a[]={2,5,5},n=3;assert(RoundAmmoCommit(1,a,n,5,true,0));assert(a[0]==6&&a[1]==5&&a[2]==1);
 unsigned b[]={0,5,5};n=3;assert(RoundAmmoCommit(1,b,n,5,true,0)&&b[0]==5);
 unsigned c[]={2,6,6};n=3;assert(RoundAmmoCommit(1,c,n,6,false,0)&&c[0]==6);
 unsigned d[]={2,5,5};n=3;assert(RoundAmmoCommit(1,d,n,5,true,0,true)&&d[0]==6&&d[1]==5&&n==2);
 unsigned bad[]={2,10001};n=2;assert(!RoundAmmoCommit(1,bad,n,10001,true,0)&&bad[0]==2);
 puts("PASS ammo parser, per-equipment policy, generic paths/identity/conflicts, 5+1/6-off accounting");
 return 0;
}
