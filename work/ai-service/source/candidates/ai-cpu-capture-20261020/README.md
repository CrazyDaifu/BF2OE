# Native AI CPU capture entry

Canonical source copy of the earlier bounded WPR capture scripts. Outputs remain under temp/runs; executable source no longer depends on that disposable directory.

`capture_etw.ps1 -TargetProcessId <pid> -Seconds 30 -OutputRoot <absolute-directory>` uses its own unique WPR instance and stops only that instance. It collects sampled CPU stacks system-wide; target PID and creation time identify the intended BF2 process. ETL must be filtered to that process in analysis. Preflight hashes describe disk images; they do not prove complete loaded memory identity or native ABI.

2026-10-20: installed WPR accepted BF2AI.wprp through `wpr -profiles`; this validates the profile definition, not recording permissions or actual ETL delivery. No game process was available for collection. The one-click P1 controller runs capture only after its shadow host has closed and rechecks target identity before this phase.
