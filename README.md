# DNote

DNote 是桌面便签应用 DSticky 的跨平台复刻，支持 Linux X11（DDE/SNI）和 Windows 10/11，使用 Qt 6 Widgets + C++17 编写，便签数据全部保存在本机。

## 快速开始

### Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

### Windows

依赖 MSVC 2022 64-bit、Qt 6.5+（含 QSQLITE 驱动）和 CMake 3.21+。在 PowerShell 中执行：

```powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH "<Qt>/msvc2022_64"
cmake --build build-win --config Debug
.\build-win\Debug\DNote.exe
```

功能说明、测试、Linux deb 打包、Windows 便携包、数据位置和平台差异见 [docs/README.md](docs/README.md)。
