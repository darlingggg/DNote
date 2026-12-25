# DNote

DNote 是桌面便签应用 DSticky 的跨平台复刻，支持 Linux X11（DDE/SNI）和 Windows 10/11。桌面宿主使用 C++17 + Qt 6（Widgets 窗口壳 + Qt WebEngine），界面使用 React + TypeScript + Vite + TipTap，便签数据全部保存在本机。

## 前端

前端源码在 `frontend/`，通过 QWebChannel 与 C++ 桥接。构建桌面应用前先生成前端产物（CMake 会把它内嵌进可执行文件）：

```bash
./scripts/build-frontend.sh   # npm ci + typecheck + vitest + vite build
```

只开发前端界面时可执行 `npm --prefix frontend run dev`，在浏览器中以 mock 桥接预览；需要联调真实 C++ 时设置 `DNOTE_WEB_DEV_URL=http://127.0.0.1:5173` 启动 DNote。

## 快速开始

### Linux

```bash
./scripts/build-frontend.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

依赖 Node.js/npm，Qt 6.5+（Widgets、Gui、Core、DBus、Network、Sql、Svg、WebEngineWidgets、WebChannel）、QSQLITE 驱动、CMake 3.21+、Ninja、X11 开发库。

### Windows

依赖 MSVC 2022 64-bit、Qt 6.5+（含 QSQLITE、WebEngine、WebChannel 组件）、Node.js/npm 和 CMake 3.21+。在 PowerShell 中执行：

```powershell
npm --prefix frontend ci
npm --prefix frontend run typecheck
npm --prefix frontend test
npm --prefix frontend run build
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH "<Qt>/msvc2022_64"
cmake --build build-win --config Debug
.\build-win\Debug\DNote.exe
```

功能说明、测试、Linux deb 打包、Windows 便携包、数据位置和平台差异见 [docs/README.md](docs/README.md)。
