using System;
using System.Globalization;

namespace BF2Patcher {
    // UI-thread state for one background reader. An owner can change while
    // the previous reader is busy, even if it returns to the same target.
    internal sealed class MonitorObservation {
        string path, image, process;
        int configuration;
        long generation;

        internal bool Busy {get;private set;}

        internal bool SetOwner(string targetPath, string imageIdentity, int effectiveConfiguration) {
            if(String.Equals(path,targetPath,StringComparison.OrdinalIgnoreCase) &&
               String.Equals(image,imageIdentity,StringComparison.OrdinalIgnoreCase) &&
               configuration==effectiveConfiguration) return false;
            path=targetPath;
            image=imageIdentity;
            configuration=effectiveConfiguration;
            generation++;
            return true;
        }
        internal static string ProcessIdentity(GameProcessState state) {
            if(state==null||state.Unknown.Count!=0)return "unknown";
            if(state.Matches.Count==0)return "stopped";
            if(state.Matches.Count!=1)return "multiple";
            var match=state.Matches[0];
            return match.Id.ToString(CultureInfo.InvariantCulture)+":"+match.StartTicks.ToString(CultureInfo.InvariantCulture);
        }

        internal bool SetProcess(string identity) {
            if(String.Equals(process,identity,StringComparison.Ordinal))return false;
            process=identity;
            generation++;
            return true;
        }

        internal bool TryStart(out long request) {
            request=generation;
            if(Busy) return false;
            Busy=true;
            return true;
        }

        internal bool Finish(long request) {
            Busy=false;
            return request==generation;
        }
    }
}
