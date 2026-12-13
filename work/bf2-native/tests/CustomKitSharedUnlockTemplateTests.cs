using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
namespace BF2Patcher {
    internal static class CustomKitSharedUnlockTemplateTests {
        static int passed;
        static void Check(bool value,string name){if(!value)throw new Exception(name);passed++;Console.WriteLine("PASS "+name);}
        static CustomKitPythonRule ReadRule(string script,string description){
            var rule=new Dictionary<string,object>{{"id","saved_rule"},{"name","Saved user title"},{"description",description},{"kind","unlock"},{"enabled",true},{"killsPerLevel",7},{"script",script}};
            var data=new Dictionary<string,object>{{"schema",4},{"rules",new object[0]},{"pyrules",new object[]{rule}}};
            return CustomKitUnlockDocument.Read(PatchEngine.Serializer().Serialize(data)).PythonRules.Single();
        }
        static int Main(){try{
            string current=CustomKitProgression.DefaultScript,previous=CustomKitProgression.PreviousDefaultScript;
            Check(CustomKitProgression.UpgradeBuiltinScript("unlock",previous)==current,"previous-exact-builtin-upgrades-to-shared-progress-rule");
            Check(CustomKitProgression.UpgradeBuiltinScript("unlock",previous.Replace("\n","\r\n"))==current,"previous-builtin-upgrade-accepts-Windows-newlines");
            Check(CustomKitProgression.UpgradeBuiltinScript("unlock",CustomKitProgression.LegacyDefaultScript)==current,"older-exact-builtin-also-upgrades");
            string custom=previous+"\n# authored user change\n";
            Check(CustomKitProgression.UpgradeBuiltinScript("unlock",custom)==custom,"customized-rule-source-is-preserved");
            Check(CustomKitProgression.UpgradeBuiltinScript("traveler",CustomKitProgression.TravelerScript)==CustomKitProgression.TravelerScript,"traveler-source-is-unchanged");
            string oldDescription="同一武器栏每累计 5 次敌方击杀，仅开放该栏下一个实际装备等级。按阵营、兵种、栏位分别计数，初始仅开放等级 0。";
            var migrated=ReadRule(previous,oldDescription);
            Check(migrated.Enabled&&migrated.KillsPerLevel==7&&migrated.Name=="Saved user title","migration-keeps-enable-state-threshold-and-user-title");
            Check(migrated.Script==current&&migrated.Description==CustomKitPythonRule.Builtin(false).Description,"known-builtin-source-and-description-upgrade-together");
            var preserved=ReadRule(custom,"Saved custom description");
            Check(preserved.Script==custom&&preserved.Description=="Saved custom description"&&preserved.KillsPerLevel==7&&preserved.Enabled,"saved-custom-source-and-metadata-are-not-overwritten");
            var builtin=CustomKitPythonRule.Builtin(false);
            Check(!builtin.Enabled&&builtin.KillsPerLevel==5,"new-builtin-stays-default-off-with-the-existing-threshold");
            Check(Encoding.UTF8.GetByteCount(current)<=8192&&current.Contains("progress['slot'] not in (2, 3)"),"new-template-respects-byte-limit-and-explicit-slot-definition");
            Console.WriteLine("RESULT_TEMPLATE_MIGRATION=PASS assertions="+passed+"; no game or user rules executed");return 0;
        }catch(Exception error){Console.Error.WriteLine(error);return 1;}}
    }
}
