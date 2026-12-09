# hcnet-thermal-picture

海康威视红外热成像与普通 UVC 摄像头的抓图库，附带一个命令行程序。真实设备模式是默认模式；样例 Mock 必须通过显式 CMake 参数启用。

## 功能

- **海康红外**：登录设备、抓取 JPEG（质量由调用方传入）、注销。
- **UVC 摄像头**（可选，依赖 OpenCV）：打开设备、抓取 JPEG（质量 1..100）、关闭。
- **显式 Mock 模式**：同一套 C ABI 返回内嵌的热像和彩色样例 JPEG，不需要连接相机。
- 构建为跨平台静态库：Linux `libhcnet_thermal.a`、Windows `hcnet_thermal.lib`。
- 提供稳定的 C ABI，Rust 可静态链接并同时操作两类摄像头。
- 每个 handle 内部带互斥锁，同一 handle 上的抓图调用串行执行。
- 抓图直接返回 JPEG 字节，不生成温度矩阵。
- `hcnet_thermal_cli` 是库的薄封装，提供 `thermal` 和 `uvc` 两个子命令。

### 1. 准备海康 SDK

SDK 下载地址：

https://open.hikvision.com/download/5cda567cf47ae80dd41a54b3

真实设备模式需要准备对应平台的设备网络 SDK，将头文件放到 `include/`，库文件放到 `lib/`：

- Linux：`libhcnetsdk.so` 及 `HCNetSDKCom/` 组件库
- Windows：`HCNetSDK.lib`、`HCNetSDK.dll`

运行时确保动态库可被找到：Linux 设置 `LD_LIBRARY_PATH`，Windows 将 DLL 放在可执行文件同目录。

UVC 真实设备功能需要 OpenCV 4。Linux 用发行版包管理器安装，macOS 用 Homebrew，Windows 用 vcpkg 或 OpenCV 官方安装包。默认真实模式下缺少 SDK 或启用 UVC 却找不到 OpenCV 时，CMake 会直接报错，不会静默切换成 Mock。

### 2. 编译

项目只使用 CMake：

```bash
# 真实设备（默认）：必须准备好海康 SDK 和 OpenCV 4。
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel

# 仅在明确测试 Mock 时使用；Mock 不链接海康 SDK 或 OpenCV。
cmake -S . -B build-mock -DHCNET_THERMAL_MOCK=ON
cmake --build build-mock --config Release --parallel
```

SDK 不在默认的 `include/`、`lib/` 时，通过 `HCNET_SDK_INCLUDE_DIR`、`HCNET_SDK_LIB_DIR`、`HCNET_SDK_LIB_NAME` 指定。真实模式下 UVC 默认启用；可用 `-DHCNET_THERMAL_ENABLE_UVC=OFF` 关闭。Mock 模式不受该选项影响，两类接口都会返回内嵌样例图。

构建产物：

- 真实模式：`build/libhcnet_thermal.a`（Windows 多配置生成器为 `build/Release/hcnet_thermal.lib`）。
- Mock 模式：`build-mock/libhcnet_thermal.a`（Windows 为 `build-mock/Release/hcnet_thermal.lib`）。
- 各自 build 目录中的 `hcnet_thermal_build_mode.txt` 标记 `real` 或 `mock`，调用方会校验链接模式。

### 3. 运行

命令行程序提供两个子命令：

- `thermal`：连接海康红外设备并抓取一张 JPEG，可指定地址、端口、账号、密码、通道、质量和输出文件。
- `uvc`：从 UVC 摄像头抓取一张 JPEG，可指定设备索引或路径、分辨率、JPEG 质量和预热帧数。

库的公共头文件是 [hcnet_thermal.h](include/hcnet_thermal.h)，包含红外和 UVC 两组接口以及状态码。

Mock 模式会在每次抓图时从内嵌样例集合中随机选取一张 JPEG；不再依赖调用方应用里的 Mock 实现，也不需要把相机 SDK 或 OpenCV 安装到测试机器。测试应用时必须显式构建并链接 Mock 版静态库；未指定 Mock 而真实 SDK 不可用时，构建会失败。

[Rust 集成示例](examples/rust/)
