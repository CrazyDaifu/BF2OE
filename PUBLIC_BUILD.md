# 公开开发包 / Public development kit

玩家 EXE 同时支持中文和英文。首次启动默认中文，后续沿用上次选择。[维护两种语言](docs/github-development/localization.md)。

One EXE supports Chinese and English. It starts in Chinese and remembers your selection.

每次 Release 只上传一个玩家 EXE 和一个可独立构建的完整工程 ZIP。两项 SHA-256 放入正文。所有项目输入、游戏构建基底、Python 及依赖随包交付。禁止依赖维护者电脑上的缓存、另一份源码、外部游戏安装或另行下载的补充包。工具链要求见[构建指南](docs/BUILD.md)。

Upload exactly two assets per release, the player EXE and the complete project ZIP. Put both SHA-256 hashes in the release notes. Each developer kit must build from one archive with the documented Windows compiler toolchain. Verify from a clean extraction without borrowing any game files or project caches.
