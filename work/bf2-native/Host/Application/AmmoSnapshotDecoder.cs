using System;
using System.IO;
using System.Text;
namespace BF2Patcher {
    // Independent fixed snapshot ABI. Existing InputFocus row/header ABI is unchanged.
    internal static class AmmoSnapshotDecoder {
        internal const int Bytes=284;
        internal const uint Magic=0x31444d41,Version=1;
        static uint W(byte[] b,int i){return BitConverter.ToUInt32(b,i*4);}
        internal static void Header(byte[] b){if(b==null||b.Length!=Bytes||W(b,0)!=Magic||W(b,1)!=Version||W(b,2)!=Bytes)throw new InvalidDataException("AmmoSnapshot ABI mismatch.");}
        internal static object Decode(byte[] b){
            Header(b);uint revision=W(b,3);if((revision&1)!=0)throw new InvalidDataException("AmmoSnapshot writer is active.");
            uint samples=W(b,4),tick=W(b,5),representation=W(b,15),valid=W(b,27),hudTick=W(b,29);
            string[] reasons={"Accepted","CountingModeDisabled","LegacySessionRestriction","AmmoComponentMismatch","OwnerMismatchOrLinkedPool","NotSoldierParent","FirearmInterfaceMismatch","SiblingSharedPoolOrInvalidInventory","FireComponentMismatch","MissingAmmoTemplate","LinkedAmmoTemplate","NonzeroReloadAmount","InvalidTemplateCount","InvalidSlotVector","InvalidRoundPool","LiveSharedAmmoSource","ReverseSharedAmmoTarget","InfiniteMagazineCount","SingleSlotNativeModel","InvalidMagazineCapacity","SlotCountExceedsTemplate","InvalidLoadedRounds","InvalidSpareRounds","FirearmConsumerOwnerMismatch"};
            uint reason=W(b,14);string category=samples==0?"Unobserved":representation==2?"AlreadyRoundToken":representation==1?"OrdinaryPoolEligible":"NativeFallback";
            bool freshHud=W(b,28)>0&&W(b,30)==W(b,8)&&unchecked(tick-hudTick)<=1000;
            if(representation==1&&freshHud&&W(b,33)==1)category="ConvertedRoundPool";
            int length=0;while(length<96&&b[188+length]!=0)length++;
            return new {
                Status=category,Reason=reason<reasons.Length?reasons[reason]:"Unknown",ReasonCode=reason,
                Samples=samples,NativeTickMs=tick,Stage=W(b,6)==2?"HudConsumer":W(b,6)==1?"InputBoundary":"None",
                WeaponTemplateName=(valid&8)!=0?Encoding.ASCII.GetString(b,188,length):null,
                Identity=new{Actor=W(b,7),Weapon=W(b,8),Ammo=W(b,9),AmmoTemplate=W(b,10),WeaponTemplate=W(b,11),AmmoVtable=W(b,16),FireVtable=W(b,17)},
                // Word 13 is reserved. The report carries no gameplay mode observation.
                Configuration=new{CountingMode=W(b,12),Capacity=W(b,18),TemplateSlotCount=W(b,19),ReloadAmount=W(b,22),LinkedNameLength=W(b,23),ReloadWithoutPlayer=W(b,24)},
                Inventory=new{ValidMask=valid,SlotCount=W(b,20),LoadedRounds=W(b,21),StoredSpareValueSum=(valid&2)!=0&&W(b,20)<=256?(uint?)W(b,25):null,ActualReserveRounds=(valid&4)!=0?(uint?)W(b,26):null},
                Hud=new{CallsForCurrentOwner=W(b,28),NativeTickMs=hudTick,FreshWithinOneSecond=freshHud,Weapon=W(b,30),CountInput=W(b,31),CountOutput=W(b,32),Converted=W(b,33)!=0,DisplayedReserve=W(b,32)>0&&W(b,32)<=0x7fffffffu?(uint?)(W(b,32)-1):null},
                LastAnyHudConsumer=new{Calls=W(b,34),NativeTickMs=W(b,35),Firearm=W(b,36),DerivedWeapon=W(b,37),CountOutput=W(b,38),Converted=W(b,39)!=0,MatchesSelectedWeapon=W(b,34)>0&&W(b,8)!=0&&W(b,37)==W(b,8)},
                WeaponHudConfiguration=new{Valid=(valid&16)!=0,Component=W(b,40),Template=W(b,41),HasMag=W(b,42),ShowAmmo=W(b,43),ShowClips=W(b,44),GuiIndex=unchecked((int)W(b,45)),AltGuiIndex=unchecked((int)W(b,46)),GuiIndicesValid=(valid&32)!=0},
                Notes="Gameplay mode is not sampled. One latest opt-in snapshot, not history. FreshWithinOneSecond compares HUD tick with the native snapshot tick, not export wall time; stopped/no-input sessions can retain an older snapshot. Revision protects diagnostic publication only; underlying weapon/inventory fields are sequential observations, not an atomic engine snapshot. HUD count has a +1 sentinel; the original consumer subtracts it. On a converted path CountInput is validated native slot count without calling the native getter again. StoredSpareValueSum is NOT rounds for AlreadyRoundToken. InputBoundary eligibility alone is not proof that the active HUD consumer was hooked. HUD counters are current-owner lifetime observations, not per-export deltas."
            };
        }
    }
}
