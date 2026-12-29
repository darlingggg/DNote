# DNote

DNote 是桌面便签应用 DSticky 的跨平台复刻，支持 Linux X11（DDE/SNI）和 Windows 10/11，使用 C++17、Qt 6 Widgets、Qt WebEngine 和 React 编写，便签数据全部保存在本机。

## 快速开始

两端共用 React + TypeScript 界面。请安装 Node.js 22.12+、npm 和 Qt WebEngine、WebChannel。首次构建会按 `web/package-lock.json` 安装依赖。发布包内嵌页面，运行时无需 Node.js 或开发服务器。详见 [用户文档](docs/README.md)。

### Linux

使用 X11、Qt 6.4.2+ 和 Qt Image Formats。Ubuntu 24.04 的依赖安装命令见[构建说明](docs/README.md#linux)。在同一份源码上构建两端时，各自使用独立的构建目录。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

### Windows

依赖 MSVC 2022 64-bit、Qt 6.5+（含 WebEngineWidgets、WebChannel、Qt Image Formats 和 QSQLITE 驱动）和 CMake 3.21+。在 PowerShell 中执行：

```powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH "<Qt>/msvc2022_64"
cmake --build build-win --config Debug
.\build-win\Debug\DNote.exe
```

功能说明、测试、Linux deb 打包、Windows 便携包与 NSIS 离线安装包、数据位置和平台差异见 [docs/README.md](docs/README.md)。
