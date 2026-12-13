using System;
using System.Diagnostics;

namespace BF2Patcher {
    internal sealed class PythonRuntimeInspectionContext {
        readonly Func<bool> cancelled;
        readonly Action<string> stageChanged;
        readonly Stopwatch elapsed = Stopwatch.StartNew();
        readonly long timeoutMilliseconds;
        string stage = "starting";

        internal PythonRuntimeInspectionContext(Func<bool> isCancellationRequested, Action<string> onStageChanged, long timeoutMs = 20000) {
            cancelled = isCancellationRequested ?? (() => false);
            stageChanged = onStageChanged;
            timeoutMilliseconds = Math.Max(1000, timeoutMs);
        }
        internal string Stage { get { return stage; } }
        internal long ElapsedMilliseconds { get { return elapsed.ElapsedMilliseconds; } }
        internal bool IsCancellationRequested { get { return cancelled(); } }

        internal void Check(string nextStage) {
            if (!String.IsNullOrWhiteSpace(nextStage) && !String.Equals(stage, nextStage, StringComparison.Ordinal)) {
                stage = nextStage;
                if (stageChanged != null) stageChanged(stage);
            }
            if (cancelled()) throw new OperationCanceledException("Python runtime status inspection was cancelled during " + stage + ".");
            if (elapsed.ElapsedMilliseconds >= timeoutMilliseconds) throw new TimeoutException("Python runtime status inspection exceeded " + timeoutMilliseconds + " ms during " + stage + ". The last file operation may have returned late; no deployment was started.");
        }
    }
}
