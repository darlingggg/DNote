# DNote

DNote 是桌面便签应用 DSticky 的 Linux（X11/DDE）版本，使用 Qt 6 Widgets + C++17 编写，便签数据保存在本机。

- Windows 10 / 11：[win 分支](https://github.com/darlingggg/DNote/tree/win)
- Linux：[linux 分支](https://github.com/darlingggg/DNote/tree/linux)

## 快速开始

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/DNote
```

功能说明、测试、deb 打包和数据位置见 [docs/README.md](docs/README.md)。
