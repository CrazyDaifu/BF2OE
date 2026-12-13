"""Run the managed history fixture in isolated DLLs without a product build."""
import base64
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest import mock


ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / "work/bf2-native"
STORAGE = HOST / "Host/Storage"
sys.path.insert(0, str(HOST))


def add_counter(source, boundary, statement):
    content = source.read_text(encoding="utf-8-sig")
    if content.count(boundary) != 1:
        raise ValueError(f"Could not locate a unique counter boundary in {source}")
    return content.replace(boundary, f"{boundary}\n            {statement}", 1)


def compile_fixture(work, extra_sources=(), source_overrides=None):
    import build_current

    commands = []
    with mock.patch.object(build_current, "prepare"), mock.patch.object(
        build_current.subprocess, "run", side_effect=lambda args, **kw: commands.append(args)
    ):
        build_current.build()
    args = [command for command in commands if command[0].endswith("csc.exe")][0]
    instrumentation = (
        ("TransactionCoordinator.cs", "internal static IEnumerable<string> JournalDirectories(InstallationBinding binding){",
         "InstallationHistoryReuseTests.Passes++;"),
        ("TransactionJournal.cs", "static Dictionary<string,object> ReadJson(string path,int limit){",
         'if(Path.GetFileName(path)=="descriptor.json") InstallationHistoryReuseTests.Descriptors++; else InstallationHistoryReuseTests.Events++;'),
    )
    source_mirrors = {}
    for file, boundary, counter in instrumentation:
        source = STORAGE / file
        instrumented = work / file
        instrumented.write_text(add_counter(source, boundary, counter), encoding="utf-8")
        source_mirrors[str(source)] = str(instrumented)
    if source_overrides:
        source_mirrors.update({str(path): str(substitute) for path, substitute in source_overrides.items()})
    dll = work / "history-fixture.dll"
    args = [
        source_mirrors.get(arg, arg)
        for arg in args
        if not arg.startswith(("/out:", "/target:", "/win32manifest:", "/win32icon:"))
    ]
    switches = ["/target:library", "/define:BF2OE_TEST", f"/out:{dll}"]
    sources = args[1:] + [str(Path(__file__).with_name("InstallationHistoryReuseTests.cs"))]
    sources += [str(source) for source in extra_sources]
    response = work / "history.rsp"
    response.write_text("\n".join(f'"{arg}"' for arg in switches + sources), encoding="utf-8-sig")
    subprocess.run([args[0], f"@{response}"], cwd=work, check=True)
    return dll


def execute(dll, statements):
    encoded = base64.b64encode(f"""
        $ErrorActionPreference = 'Stop'
        [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
        $null = [Reflection.Assembly]::LoadFrom('{dll}')
        {statements}
    """.encode("utf-16-le")).decode("ascii")
    subprocess.run(
        ["C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe", "-NoLogo",
         "-NoProfile", "-NonInteractive", "-EncodedCommand", encoded],
        check=True,
    )


def main():
    with tempfile.TemporaryDirectory(prefix="hist-", dir=ROOT / "temp") as temp:
        work = Path(temp)
        dll = compile_fixture(work)
        execute(dll, f"[BF2Patcher.InstallationHistoryReuseTests]::CheckFaults('{work / 'faults'}')")
        for name, members in (("short", 2), ("large", 1000)):
            root = work / name
            print(f"{name}: {2 * members + 4} events in seeded terminal history", flush=True)
            execute(dll, f"""
                [BF2Patcher.InstallationHistoryReuseTests]::Seed('{root}',{members})
                1..3 | ForEach-Object {{ [BF2Patcher.InstallationHistoryReuseTests]::Measure('{root}','apply') }}
                [BF2Patcher.InstallationHistoryReuseTests]::Measure('{root}','restore')
            """)
        maintained = work / "maintained"
        execute(dll, f"""
            [BF2Patcher.InstallationHistoryReuseTests]::Seed('{maintained}',2)
            [BF2Patcher.InstallationHistoryReuseTests]::Measure('{maintained}','maintain')
        """)


if __name__ == "__main__":
    main()
