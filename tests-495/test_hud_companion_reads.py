"""Run the actual current companion-path fixtures without a product build."""
from pathlib import Path
import shutil
import subprocess
import tempfile
from unittest import mock

from test_installation_history_reuse import HOST, ROOT, execute


def compile_fixture(work, source_overrides=None):
    import build_current
    import generate_settings

    generated = work / "generated"
    for name in ("settings-registry.json", "feature-contracts.json"):
        shutil.copy2(HOST / name, work / name)
    with mock.patch.object(generate_settings, "SRC", work):
        generate_settings.generate(generated, host_only=True)

    commands = []
    with mock.patch.object(build_current, "prepare"), mock.patch.object(
        build_current.subprocess, "run", side_effect=lambda args, **kw: commands.append(args)
    ):
        build_current.build()
    args = next(command for command in commands if command[0].endswith("csc.exe"))
    overrides = dict(source_overrides or {})
    overrides.update({str(build_current.O / source.name): str(source) for source in generated.glob("*.g.cs")})
    sources = [
        overrides.get(arg,arg)
        for arg in args[1:]
        if not arg.startswith(("/out:", "/target:", "/win32manifest:", "/win32icon:"))
    ]
    sources.extend(str(Path(__file__).with_name(name)) for name in (
        "VerifyHudShaderResources.cs", "VerifyHudBackendApply.cs"
    ))
    dll = work / "resource-fixture.dll"
    response = work / "compile.rsp"
    response.write_text(
        "\n".join(f'"{arg}"' for arg in ["/target:library", f"/out:{dll}", *sources]),
        encoding="utf-8-sig",
    )
    subprocess.run([args[0], f"@{response}"], cwd=work, check=True)
    return dll


def main():
    with tempfile.TemporaryDirectory(prefix="current-companions-", dir=ROOT / "temp") as temp:
        work = Path(temp)
        dll = compile_fixture(work)
        execute(dll, f"""
            $env:TEMP='{work}'
            $env:TMP='{work}'
            $asm = [BF2Patcher.FeatureEngine].Assembly
            $flags = [Reflection.BindingFlags] 'Static,Public,NonPublic'
            foreach ($name in @('VerifyHudShaderResources','VerifyHudBackendApply')) {{
                $method = $asm.GetType($name).GetMethod('Main', $flags)
                if ($method.Invoke($null, [object[]] (,[string[]] @('{dll}'))) -ne 0) {{ exit 1 }}
            }}
        """)


if __name__ == "__main__":
    main()
