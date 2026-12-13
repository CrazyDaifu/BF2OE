using System;
using System.Reflection;
using BF2Patcher;

internal static class MonitorObservationTests {
    static int passed;
    static void Check(bool ok,string name){
        if(!ok)throw new Exception("FAIL "+name);
        ++passed;
        Console.WriteLine("PASS "+name);
    }

    static Action DelayCompletion(MonitorObservation observation,string result,Action<string> publish) {
        long request;
        Check(observation.TryStart(out request),"start one reader");
        return ()=>{if(observation.Finish(request))publish(result);};
    }

    static void OwnershipTransitions(string label,int active,int disabled) {
        var observation=new MonitorObservation();
        string visible=null;
        Action<string> publish=result=>visible=result;
        observation.SetOwner("A.exe","image-A",active);
        Action finish=DelayCompletion(observation,"old A",publish);
        Check(!observation.SetOwner("a.EXE","image-A",active),label+" unchanged refresh keeps generation");
        Check(observation.SetOwner("B.exe","image-B",active),label+" A to B invalidates ownership");
        long busy;
        Check(!observation.TryStart(out busy),label+" new target cannot run a second concurrent reader");
        finish();
        Check(visible==null&&!observation.Busy,label+" discards delayed A and releases busy on B");
        DelayCompletion(observation,"new B",publish)();
        Check(visible=="new B"&&!observation.Busy,label+" next reader publishes B normally");

        observation.SetOwner("A.exe","image-A",active);
        finish=DelayCompletion(observation,"A before round trip",publish);
        observation.SetOwner("B.exe","image-B",active);
        observation.SetOwner("A.exe","image-A",active);
        visible=null;finish();
        Check(visible==null&&!observation.Busy,label+" A to B to A rejects the original A");
        DelayCompletion(observation,"current A",publish)();
        Check(visible=="current A",label+" return to A is readable");

        finish=DelayCompletion(observation,"pre-disable value",publish);
        Check(observation.SetOwner("A.exe","image-A",disabled),label+" disable changes observation configuration");
        visible=null;finish();
        Check(visible==null&&!observation.Busy,label+" discard pre-disable value and release reader");
        observation.SetOwner("A.exe","image-A",active);
        DelayCompletion(observation,"after re-enable",publish)();
        Check(visible=="after re-enable",label+" works after re-enable");

        finish=DelayCompletion(observation,"old image",publish);
        observation.SetOwner("A.exe","replacement image",active);
        visible=null;finish();
        Check(visible==null&&!observation.Busy,label+" same target with a different image discards previous results");

        var process=new GameProcessState();
        process.Matches.Add(new GameProcessEntry{Id=37,StartTicks=100});
        observation.SetProcess(MonitorObservation.ProcessIdentity(process));
        finish=DelayCompletion(observation,"old PID generation",publish);
        Check(!observation.SetProcess(MonitorObservation.ProcessIdentity(process)),label+" same process poll keeps generation");
        process.Matches[0].StartTicks=200;
        Check(observation.SetProcess(MonitorObservation.ProcessIdentity(process)),label+" detects restart even when PID is reused");
        visible=null;finish();
        Check(visible==null&&!observation.Busy,label+" old process result rejected at same path");
        DelayCompletion(observation,"restart result",publish)();
        Check(visible=="restart result",label+" restarted process can publish");
        finish=DelayCompletion(observation,"now unverified",publish);
        process.Unknown.Add(99);
        Check(observation.SetProcess(MonitorObservation.ProcessIdentity(process)),label+" unknown process ownership invalidates old results");
        visible=null;finish();
        Check(visible==null&&!observation.Busy,label+" unknown process discards pending result");
    }

    static void AiObservationResult() {
        var controller=new AiAsyncServiceController();
        string prior=controller.Observe("A.exe",true,false,1);
        Check(prior.Contains("selected but not applied"),"AI reader returns its own prior result");
        var flags=BindingFlags.Instance|BindingFlags.NonPublic;
        typeof(AiAsyncServiceController).GetField("lastSequence",flags).SetValue(controller,97UL);
        var current=controller.Observe("A.exe",false,false,2);
        Check(current.Contains("disabled")&&prior.Contains("not applied"),"stale AI observation cannot overwrite the next result");
        Check((ulong)typeof(AiAsyncServiceController).GetField("lastSequence",flags).GetValue(controller)==0UL,"new AI request generation drops previous sequence");
    }

    internal static void Run(){
        OwnershipTransitions("HUD",2,0);
        OwnershipTransitions("AI",7,1);
        AiObservationResult();
        Console.WriteLine("MONITOR_OBSERVATION_OWNERSHIP_TESTS="+passed);
    }
}
