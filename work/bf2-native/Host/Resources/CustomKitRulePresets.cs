using System;
using System.Collections.Generic;

namespace BF2Patcher {
    internal static class CustomKitRulePresets {
        internal const string Silent = "# bf2oe:notice=off\n";
        const string Round = "# bf2oe:scope=round\n";
        const string Header = "def accept_kill(event):\n    return event['is_enemy']\n\ndef unlock_level(progress):\n";
        internal const string Global = Round + Header +
            "    return {'all': progress['total_kills'] >= progress['kills_per_level']}\n";
        internal const string Streak = Round + Header +
            "    return {'all': progress['streak'] >= progress['kills_per_level'], 'reset_on_death': True}\n";
        internal const string Timed = Round + Header +
            "    if progress['total_kills'] % progress['kills_per_level'] == 0:\n        return {'slots': [2, 3], 'seconds': 30}\n    return 0\n";
        internal const string Mastery = Header +
            "    levels = progress['levels']\n    step = progress['weapon_kills'] // progress['kills_per_level']\n    return max(progress['current_level'], levels[min(step, len(levels) - 1)])\n";

        static CustomKitPythonRule Extended(string id, string name, int kills, string script, string description) {
            return new CustomKitPythonRule {Id="builtin_"+id,Name=name,Description=description,Script=script,KillsPerLevel=kills};
        }
        internal static IEnumerable<CustomKitPythonRule> All(bool en) {
            yield return CustomKitPythonRule.AccessPreset();
            yield return CustomKitPythonRule.Builtin(false,en);
            yield return CustomKitPythonRule.Builtin(true,en);
            yield return Extended("global",en?"Round unlock":"全局击杀解锁",50,Global,
                en?"Unlock all eligible equipment at the round kill target.":"本局累计击杀达标后，开放所有符合装备条件的装备。");
            yield return Extended("streak",en?"Kill streak":"连杀奖励",10,Streak,
                en?"Unlock eligible equipment for the rest of this life. Death resets the streak.":"单条生命内连续击杀达标后开放符合条件的装备，死亡重置。");
            yield return Extended("timed",en?"Timed weapons":"限时主副武器",5,Timed,
                en?"Every N enemy kills grants eligible primary and secondary weapons for 30 seconds.":"每累计指定数量的敌方击杀，开放符合条件的主副武器 30 秒。");
            yield return Extended("mastery",en?"Weapon mastery":"武器熟练度",5,Mastery,
                en?"Kills with the same weapon advance the level of its slot. Switching weapons keeps earned levels.":"按同一武器击杀数逐级开放所属栏位。切换武器不会降低已解锁的等级。");
        }

        internal static string Access(bool time,bool kills,bool both,bool notice) {
            if (!time && !kills) throw new ArgumentException("access");
            string body;
            if (time && kills) body=both?CustomKitProgression.AccessScript.Replace(" or\n"," and\n"):CustomKitProgression.AccessScript;
            else body="def allow_loadout(progress):\n    return "+(time?"progress['seconds'] >= progress['minutes'] * 60":"progress['kills'] >= progress['kills_per_level']")+"\n";
            return (notice?"":Silent)+body;
        }
        internal static bool ReadAccess(string script,out bool time,out bool kills,out bool both,out bool notice) {
            notice=!script.StartsWith(Silent,StringComparison.Ordinal);
            time=script.Contains("progress['seconds']");
            kills=script.Contains("progress['kills']");
            both=script.Contains(" and\n");
            return (time||kills) && script==Access(time,kills,both,notice);
        }
        internal static bool IsTemplate(string script) {
            bool t,k,b,n;
            return ReadAccess(script,out t,out k,out b,out n) ||
                   script==CustomKitProgression.DefaultScript || script==CustomKitProgression.TravelerScript ||
                   script==CustomKitProgression.MinimalUnlockScript || script==CustomKitProgression.MinimalTravelerScript ||
                   script==Global || script==Streak || script==Timed || script==Mastery;
        }
        internal static string Summary(CustomKitPythonRule r,bool en) {
            string count=r.KillsPerLevel+(en?" kills":" 杀");
            if (r.Kind=="access") {
                bool t,k,b,n;
                if(ReadAccess(r.Script,out t,out k,out b,out n)) {
                    string duration=r.Minutes+(en?" min":" 分钟");
                    string join=b?(en?" and ":" 且 "):(en?" or ":" 或 ");
                    return (t&&k?duration+join+count:t?duration:count)+(n?"":(en?" · silent":" · 静默"));
                }
                return (en?"Script · ":"脚本 · ")+r.Minutes+(en?" min, ":" 分钟，")+count;
            }
            if(!IsTemplate(r.Script))return (en?"Script · N=":"脚本 · N=")+r.KillsPerLevel;
            if(r.Script==Streak)return (en?"Streak ":"连杀 ")+r.KillsPerLevel;
            if(r.Script==Timed)return count+" / 30 s";
            if(r.Script==Global)return (en?"Round ":"全局 ")+count;
            if(r.Script==Mastery)return (en?"Per weapon ":"单武器 ")+count;
            return (r.Kind=="traveler"?(en?"Every ":"每 "):(en?"Per slot ":"每栏 "))+count;
        }
    }
}
