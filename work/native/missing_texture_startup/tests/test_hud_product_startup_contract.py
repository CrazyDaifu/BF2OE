from pathlib import Path

root=Path(__file__).resolve().parents[1]
startup=(root/'missing_texture_startup.cpp').read_text(encoding='utf-8')
hud=(root/'hud_product_startup.hpp').read_text(encoding='utf-8')
codes=(root/'hud_product_exit_codes.hpp').read_text(encoding='utf-8')
assert 'utc=' in startup and 'pid=' in startup and 'stage=' in startup
assert 'GetSystemTimeAsFileTime' in startup and 'FileTimeToSystemTime' in startup
assert 'appendText(output,count,capacity," stage=")' in startup
assert 'child_exit_code' in startup and 'diagnosticChildExit(childPid,childExitCode,childLogUnavailable)' in hud
assert 'stage=wait-child' in hud and 'stage=create-process' in hud and 'stage=query-child-exit-code' in hud
assert 'stage=artifact-metadata' in hud and 'stage=loader-validation' in hud and 'stage=dll-validation' in hud
assert 'failure=context.platform.GetLastError();if(!failure)failure=ERROR_OPEN_FAILED' in hud
assert 'stage=diagnostic-log-unavailable; operation was not blocked' in hud
assert 'startHudProduct();' in startup
assert 'static void startHudProduct()' in hud
assert 'if(BF2OEHudProductMode()!=2||' in hud
assert 'bf2oe_hud_renderer::exact' not in startup and 'BF2OEHudWidescreenRendererAttach' not in startup
assert 'ValidateImage(process.h,renderer->base,rendererKind)' in (
    root.parents[1]/'hud-product/component/src/loader.cpp').read_text(encoding='utf-8')
assert 'LogUnavailable=0x40000000ul' in codes and 'OperationFailed=0x20000000ul' in codes
assert 'return ERROR_SUCCESS;' not in hud[hud.index('static DWORD WINAPI hudProductWorker'):hud.index('static void startHudProduct')]
print('PASS native startup log includes UTC/PID/stage and distinguishes child exit code and file-log availability.')
