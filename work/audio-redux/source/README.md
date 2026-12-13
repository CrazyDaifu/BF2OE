# AudioRedux 1.3.0 开发输入

BF2OE 使用 AudioRedux 1.3.0 的三件 DLL。AudioRedux 的游戏前端由本地原版 `BF2Audio.dll` 经 1.2.0、1.3.0 两次逐段重建，无需存放原版或修改后的前端 DLL。`audio_frontend_recipe.json` 保存阶段边界、精确哈希和变更字节，`prepare_audio_inputs.py` 会逐份核对输入、阶段结果和四个归档成员。开发构建使用 BF2OE 仓库的统一准备入口。

- OpenAL Soft 后端使用 1.25.2 源码、BF2 循环缓冲兼容修改及近处低频补偿。源码归档、LoopFix 应用器和近处低频补偿源码均在本目录内。
- BF2OpenAL 代理的 C++、共享状态逻辑、CMake 和导出表生成器位于 `research/official-1252-local-mono-proxy/`、`research/dimension-state-machine.hpp` 和 `proxy/`。
- 音频前端当前 1.3.0 注入块的 C++ 与相应脚本位于 `bf2audio/`，便于追查或更新诊断逻辑；这些历史工程脚本保留前置阶段与外部环境要求。BF2OE 的日常构建走独立的两阶段精确重建。
- OpenAL 相关许可与来源见 `licenses/`。原版 BF2 属于本地游戏输入。

## 单独开发 OpenAL 后端与代理

在 Windows x86 MSVC 工具环境执行 `py research/win7-near-bass-1252/build.py`。脚本按原始候选使用 Visual Studio 18 Community、MSVC 14.44 x86 及其 CMake/Ninja，必要时修改本机工具路径。它将从上游源码应用 LoopFix 和低频补偿，构建后端并生成、编译与之匹配的代理，输出在 `artifacts/bf2audio-win7-hrtf-near-bass-1.25.2-candidate/`。源码展开和补丁已验证。BF2OE 固定输入仍按发行组件字节核对。更换本地编译结果时核对两件输出的哈希和导出合同。

| 文件 | 精确 SHA-256 |
| --- | --- |
| BF2Audio.dll | d82917ae4b99ada2fa67889b4cb8a91900676012ef5d2bd119669f8224e567bc |
| BF2OpenAL.dll | 55c83c65e22a17a38591a1ea79ef9c64932c6c8e49f1ca939365cc1675524c15 |
| BF2OpenAL_EAXBase.dll | 1bb45d148caa589d9d2f8e49a89740a57cb8a774cfc296ef12e0592682173387 |

5.2.0 使用 Windows x64 Python 3.14.3、DEFLATE 6 重打 ZIP，三件 DLL 和帮助 HTML 与 1.3.0 逐字节一致。新 ZIP 长度 1,225,756 字节，SHA-256 `6b8a32e7ccba694d02fc77383cd0a0ce3872d7c4d967d405b971b48f04ba0956`。
