# OmniCore-SDR-SDRPlusPlus 1.3.2

**本项目是从 [AlexandreRouma/SDRPlusPlus](https://github.com/AlexandreRouma/SDRPlusPlus) fork 的独立项目，已原生接入 OmniCore SDR（AD9361）。** 新增的 **OmniCore SDR** 源模块通过 [OmniCore Host](https://github.com/Liren66/OmniCore-SDR-Host)（OCH）直接驱动设备，无需 SoapySDR 或 libiio；SDR++ 原有的解调、录音、频率管理和其他设备支持全部保留。

This is an independent fork of SDR++ with a native OmniCore SDR (AD9361) source through OmniCore Host. Everything else is upstream SDR++.

- [下载 Windows / Linux / macOS / Android 1.3.2](https://github.com/Liren66/OmniCore-SDR-SDRPlusPlus/releases/tag/v1.3.2-och1.1.3)
- [OmniCore Host 驱动库](https://github.com/Liren66/OmniCore-SDR-Host)
- [上游 SDR++ 完整说明（英文）](readme.upstream.md)

版本号与上游 SDR++ 保持一致，当前为 **1.3.2**。发行标签另标内置 OCH 版本，本次为 `v1.3.2-och1.1.3`。

> **固件要求**：内置 OmniCore Host **1.1.3**（`<= 61.44 MSPS` 自动启用 4 档线性相位 Kaiser 抽取/插值 FIR 消除低增益频谱中心凹坑，对桌面端与 Android 全局生效，`> 61.44 MSPS` 自动旁路）。`47 MHz – 6.2 GHz` 扩展内部本振、`122.88 MSPS` 单通道超频与全模式 `8-bit` USB IQ 推荐使用固件 **[v2026.12.29](https://github.com/Liren66/OmniCore-SDR-Firmware/releases/tag/v2026.12.29)**（或 **[v2026.12.26](https://github.com/Liren66/OmniCore-SDR-Firmware/releases/tag/v2026.12.26)**）；向后兼容 [v2026.12.25.1](https://github.com/Liren66/OmniCore-SDR-Firmware/releases/tag/v2026.12.25.1)（`70 MHz – 6 GHz`、`122.88 MSPS`、`8-bit`）以及 [v2026.11.08](https://github.com/Liren66/OmniCore-SDR-Firmware/releases/tag/v2026.11.08) 及 v2026.11.07 起的成帧固件（`<= 61.44 MSPS`、`12-bit`、`70 MHz – 6 GHz`）。v2026.11.07 之前的旧固件需要先升级，旧版程序（内置 OCH 0.5.0）则无法打开新固件。

| 发布包 | 平台 | 说明 |
| --- | --- | --- |
| `OmniCore-SDR-SDRPlusPlus-1.3.2-windows-x64-setup.exe` | Windows 10/11 x64 | 安装版，可同时安装 USB 驱动，含 OmniCore Host 1.1.3 |
| `OmniCore-SDR-SDRPlusPlus-1.3.2-windows-x64.zip` | Windows 10/11 x64 | 免安装版，解压即用 |
| `OmniCore-SDR-SDRPlusPlus-1.3.2-ubuntu-noble-amd64.deb` | Ubuntu 24.04 x86-64 | 含 `libomnicore` 与 udev 规则 |
| `OmniCore-SDR-SDRPlusPlus-1.3.2-macos-arm64.dmg` | macOS 15+，Apple Silicon | 将 SDR++.app 拖到 Applications，内含 OmniCore Host |
| `OmniCore-SDR-SDRPlusPlus-1.3.2-android-arm64-v8a.apk` | Android 9+ ARM64，需 USB Host/OTG | USB 直连，无需 root |

## OmniCore SDR 源

在左侧 **Source** 下拉框中选择 **OmniCore SDR**（新配置默认选中），点击顶部 ▶ 开始接收。

| 设置 | 说明 |
| --- | --- |
| 设备 | 按序列号列出已连接的 OmniCore SDR；**Refresh** 重新扫描 |
| 采样率 | 2.5 – 122.88 MSPS（含 `30.72 / 61.44` 及单通道超频档 `70 / 80 / 90 / 100 / 110 / 120 / 122.88 MSPS`）。停止时修改 |
| Input | RX1 / RX2。停止时修改 |
| USB IQ | `12-bit` / `8-bit`。停止时修改；全模式 `8-bit` 需 `iq8_all_modes=1` 固件，`122.88 MSPS` 下可将 USB 吞吐由 ~368 MB/s 降至 ~245 MB/s |
| Bandwidth | AD9361 模拟滤波器 0.2 – 56 MHz（Auto = 采样率的 95 %）；超频模式（`> 61.44 MSPS`）自动切换为 `Wideband (OC)` 宽带模拟 BBF（不再受 56 MHz 选项限制） |
| Gain Mode | Manual / Fast Attack / Slow Attack / Hybrid（AD9361 自带 AGC） |
| Gain | 手动增益 0 – 73 dB（1.3 GHz 以上上限 71 dB，4 GHz 以上 62 dB） |
| DC / IQ Correction | AD9361 的 RX 直流与正交跟踪，默认开启 |
| Show RSSI | 接收时每 0.5 s 读取 AD9361 RSSI（相对 dB，不是校准功率） |

内部本振频率范围 47 MHz – 6.2 GHz（< 70 MHz 或 > 6 GHz 需配合 v2026.12.26 固件；外部本振保持 70 MHz – 4 GHz）。接收时可直接调频、改增益、增益模式和带宽（OCH 0.4.7 起调频和改增益不会中断数据流）。面板下方显示 USB 速度、主机/设备溢出计数；USB 2.0 下超过约 14 MSPS 会提示丢样。

SDR++ 只做接收，本分支不提供 TX。发射端在每次配置时均设为最大衰减。

## Windows 使用

**安装版**：运行 `…-windows-x64-setup.exe`（需管理员权限），默认安装到 `C:\Program Files\OmniCore-SDR-SDRPlusPlus`。保留 “Install/check the libusbK driver” 选项时，安装程序会用 OmniCore Host 的驱动助手为 OmniCore SDR（VID 1A86 / PID 5537）安装 libusbK 驱动，不改动其他 USB 设备。安装时未连接设备也可以完成安装，之后连接设备并在开始菜单运行 “Install OmniCore SDR driver”。安装版的设置保存在 `%APPDATA%\OmniCore-SDR-SDRPlusPlus`，卸载时保留设置和驱动。

**免安装版**：解压 ZIP，运行 `sdrpp.exe`，设置保存在程序目录。驱动需另行安装：使用安装版的驱动选项，或 [OmniCore Host](https://github.com/Liren66/OmniCore-SDR-Host) 的 `och-driver install`。已经能用 `och find` 找到设备的电脑无需重复安装。

两种版本都包含 `omnicore.dll`、`libusbK.dll` 和全部运行库。同一时刻只能有一个程序打开设备；使用前请关闭 `och`、OnAir 等其他占用设备的程序。

Windows 版用 MSYS2 UCRT64 (GCC) 编译。包内带 RTL-SDR、HackRF、PlutoSDR（含 `AD9361`/`AD9363`/`AD9364`/`SDR` 扩展 IIO 白名单，识别 OmniCore SDR Linux `v1.6.0+` 时支持 `IQ Mode` `12-bit`/`8-bit` 切换，界面按 AD9361 12 位精度显示 `12-bit`，底层对应内核 `iq_mode=16bit`，自动读取 `47 MHz – 6.2 GHz` 本振范围与 `56 MHz` 模拟带宽上限，内置 `libiio 0.26` 与 `libad9361`）及网络类源（rtl_tcp、SpyServer、SDR++ Server 等）；Airspy、SoapySDR 等模块未打包。

## Linux 使用（Ubuntu 24.04）

```bash
sudo apt install ./OmniCore-SDR-SDRPlusPlus-1.3.2-ubuntu-noble-amd64.deb
```

软件包名为 `omnicore-sdr-sdrplusplus`，与上游 `sdrpp` 互斥（会替换它）。安装 `/usr/lib/libomnicore.so.1` 和 udev 规则 `60-omnicore.rules`，并自动重载规则；桌面登录用户可直接访问设备，SSH 用户需加入 `plugdev` 组。插拔一次设备后，从应用菜单或终端运行 `sdrpp`。

已有的 SDR++ 配置（`~/.config/sdrpp`）会自动补上 OmniCore SDR 源。

## Android 使用

1. 安装 APK（包名 `io.github.liren66.omnicore.sdrpp`，可与上游 SDR++ 共存）。
2. 用 OTG 线连接 OmniCore SDR。系统询问时选择用 **OmniCore SDR++** 打开，并允许 USB 访问。应用运行时插入设备也会弹出授权。
3. 在 Source 中选择 OmniCore SDR 并开始接收。建议从 4 MSPS 开始；持续吞吐取决于手机 USB 接口和供电，需要时使用带电源的 USB 集线器。

Android 版与桌面版共用同一套 OmniCore Host 1.1.3 源模块，支持全部新特性（自动 4 档 FIR 消除低增益频谱中心凹坑、`47 MHz – 6.2 GHz` 内部本振、`122.88 MSPS` 超频、`USB IQ 12-bit/8-bit`、`Wideband (OC)` 宽带 BBF，实测持续吞吐仍受手机 USB 接口与供电限制）。此外还包含 PlutoSDR（扩展 AD9361/IIO 白名单，内置 `libiio 0.26` 与 `libad9361`；因 Android 版 `libiio` 不含 mDNS/DNS-SD 自动发现，可在设备下拉框选择 **`Manual IP / URI`** 手动输入局域网 IP 或 `ip:<地址>` 连接并自动保存；连接 OmniCore SDR Linux `v1.6.0+` 时同步支持 `IQ Mode` `12-bit`/`8-bit` 精度切换、自动识别 `47 MHz – 6.2 GHz` 本振范围与 `56 MHz` 模拟带宽上限）源和网络类源（rtl_tcp、SpyServer、SDR++ Server、RFspace、Hermes），不含其他 USB 设备模块。OmniCore Host 在构建时打补丁，以接收 Android 授予的 USB 文件描述符，补丁见 `source_modules/omnicore_source/android/`。

## 从源码构建

OmniCore Host 以 git 子模块形式引入（`source_modules/omnicore_source/omnicore-host`，固定在 1.1.3），编译时一起构建：

```bash
git clone --recursive https://github.com/Liren66/OmniCore-SDR-SDRPlusPlus.git
```

### Windows（MSYS2 UCRT64）

```bash
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,fftw,glfw,volk,zstd,rtaudio,libusb,libiio,libad9361-iio,rtl-sdr,hackrf,codec2,ntldd} zip
cmake -S . -B build/win -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DOPT_BUILD_AIRSPY_SOURCE=OFF -DOPT_BUILD_AIRSPYHF_SOURCE=OFF -DOPT_BUILD_PLUTOSDR_SOURCE=ON \
  -DOPT_BUILD_DISCORD_PRESENCE=OFF -DOPT_BUILD_M17_DECODER=ON \
  -DOMNICORE_LIBUSBK_DLL=<libusbK-3.1.0.0 amd64 libusbK.dll>
cmake --build build/win
bash packaging/windows/package.sh build/win release
# 安装版（Inno Setup 6.2.2 与驱动助手取自已构建的 OmniCore Host 目录）
powershell -NoProfile -File packaging/windows/build_installer.ps1 -HostDir ../OmniCore-SDR-Host
```

`libusbK.dll` 来自 [libusbK V3.1.0.0](https://github.com/mcuee/libusbk/releases/tag/V3.1.0.0)，不在 git 中。必须在 UCRT64 环境（`MSYSTEM=UCRT64`）中配置，否则 pkg-config 可能混入 mingw64 的头文件。打包脚本会检查所有 DLL 导入能否解析。

### Linux（Debian / Ubuntu）

```bash
sudo apt install build-essential cmake pkg-config libfftw3-dev libglfw3-dev libvolk-dev libzstd-dev \
  librtaudio-dev libusb-1.0-0-dev libairspy-dev libairspyhf-dev libhackrf-dev librtlsdr-dev \
  libiio-dev libad9361-dev libcodec2-dev
bash packaging/linux/build_deb.sh release
```

### Android（arm64-v8a）

需要 JDK 17+、Android SDK（platform 35）、NDK 27.2.12479018、SDK CMake 3.31.5、patchelf，以及 python3-mako。

```bash
# 依赖：zstd 1.5.6、fftw 3.3.10、volk 3.1.2、libxml2 2.13.5、libiio 0.26、libad9361-iio 0.3 发布包放入 archives/，LIBUSB_SRC 指向 libusb 1.0.27 源码
ANDROID_NDK=... CMAKE=.../cmake/3.31.5/bin/cmake LIBUSB_SRC=... android/tools/build_deps.sh archives kit
cd android && ./gradlew -PsdrKitRoot=$PWD/../kit assembleRelease
```

发布签名：`-PkeystoreProperties=/path/keystore.properties`（`storeFile`、`storePassword`、`keyAlias`、`keyPassword`）；不提供时使用仓库内的 debug 密钥。

## 本分支相对上游的改动

- `source_modules/omnicore_source`：OmniCore SDR 源模块与 OmniCore Host 子模块。
- `source_modules/plutosdr_source`（拉取/合并上游代码时需保留）：
  - `src/main.cpp`：
    - `deviceWhiteList` 在上游 `{"PLUTO", "ANTSDR", "LIBRESDR"}` 基础上新增 `"SDR"`、`"sdr"`、`"AD9361"`、`"AD9363"`、`"AD9364"`，以识别通用 AD9361/AD9363/AD9364 及网络 IIO 设备（说明：当 IIO 设备描述不含原厂 `),` 型号分隔和 `serial=...` 字段时，下拉框会显示为 `(ip) Unknown [unknown]`，但连接与收发功能正常）。
    - 识别 OmniCore SDR（或手动 IP/URI 连接暴露 `iq_mode` 属性的 OmniCore Linux `v1.6.0+`）时界面显示 **`IQ Mode`**（`12-bit` / `8-bit`）精度切换（界面按 AD9361 12 位 ADC 精度显示 `12-bit`，底层对应内核 `iq_mode=16bit`）；8-bit 模式下仅启用 `voltage0`（禁用 `voltage1`）以匹配 FPGA 双门控，并使用 `volk_8i_s32f_convert_32f` 解包 `{I8, Q8}`，千兆网口单路连续速率可达 `50 MSPS`；非 OmniCore 设备自动回退 `12-bit`。
    - 自动读取驱动 `frequency_available` 属性以支持 Linux `v1.6.0+` 的 **`47 MHz – 6.2 GHz`** 扩展内部本振（带越界夹紧提示、状态栏显示实测本振范围及 `> 4 GHz` 频段 `62 dB` 增益上限夹紧），并将模拟带宽上限从 `52 MHz` 扩展至 `56 MHz`（含 `0.2 / 0.5 MHz` 低端档位）。
  - `src/main.cpp`（手动 IP / URI 连接）：新增跨平台 **`Manual IP / URI`** 设备选项与持久化 **`IP / URI`** 输入框（默认 `192.168.2.1`，支持直接输入如 `192.168.1.100` 或完整 `ip:192.168.1.100`，并保存至 `plutosdr_source_config.json` 的 `manualUri`），替换原 Android 下写死的 `Default (192.168.2.1)`；同时修复 `refresh()` 在扫描上下文创建/枚举失败时提前返回与句柄泄漏的问题，解决 Android 端 `libiio`（`HAVE_DNS_SD=OFF`）无法自动发现局域网设备的问题。
  - `src/main.cpp`（高采样率吞吐与音频抗抖动优化）：将原固定 `samplerate / 200` 单线程同步接收改为**按采样率自动分档的 IIO 缓冲区与内核缓冲队列**（`Buffer Size` 默认 `Auto`：`<5 MSPS` `32K×4`、`5–10 MSPS` `131072×6`、`10–20 MSPS` `262144×8`、`20–26 MSPS` `524288×8`、`>=26 MSPS` `1048576×8`，手动 `2M` 为 `2097152×4`，支持界面覆盖 `32K`–`2M` 并带 CMA 分配自动回退）；在建 IIO 缓冲区前先预分配 8 槽环形队列，通过 `ioWorker` / `dspWorker` 双线程解耦，大缓冲模式下启动阶段先积攒约 `120–155 ms` 预缓冲余量防止饿死音频回调，界面实时显示实测接收速率（低于目标速率 99% 时高亮提示），停止时调用 `iio_buffer_cancel` 安全退出。
  - `CMakeLists.txt`：macOS（`Darwin`）分支优先通过 `pkg-config` 查找 `libiio` / `libad9361`（未找到时回退到 `/Library/Frameworks/{iio,ad9361}.framework`）；全平台发布构建均开启 `OPT_BUILD_PLUTOSDR_SOURCE=ON`（Windows / macOS / Android 内置 `libiio 0.26` + `libad9361 0.3`，Ubuntu 使用系统 `libiio 0.25` + `libad9361 0.3`）。
- `core`：默认加入 OmniCore SDR 源，并把它设为默认信号源；旧配置自动补上；Android 识别 VID `1a86` / PID `5537`。
- Windows：支持 MinGW / MSYS2 编译（链接 ws2_32/iphlpapi，导出 core 符号，替换已移除的 `std::wstring_convert`）；启动时切换到程序目录，程序目录不可写（安装版）时设置改存 `%APPDATA%\OmniCore-SDR-SDRPlusPlus`。
- Android：工程升级到 AGP 8.7 / NDK 27，依赖目录可配置（`SDR_KIT_ROOT`），16 KB 页对齐，USB 授权优先 OmniCore 设备。
- 打包脚本：`packaging/windows`（ZIP 与 Inno Setup 安装版）、`packaging/linux`、`android/tools`。

## 历史版本测试情况

- **Windows 11**，OmniCore SDR（固件 `SDK_CMD_1.0_20261026_VCXO`，USB 3 SuperSpeed）：FM 广播段实收，瀑布图正常；4 / 56 / 61.44 MSPS 各连续接收 20 – 30 s，主机与设备溢出均为 0；运行中调频、改增益正常；4 次启停后正常退出。安装版静默安装后从其他工作目录启动：设置写入 `%APPDATA%`，打开设备连续接收 22 s 后正常退出。
- **Ubuntu 24.04**：`.deb` 安装、依赖解析、图形界面启动及 OmniCore 模块加载正常。该机未连接设备，未做射频实测。
- **Android**：APK 已编译、签名，并检查了 16 KB 对齐与模块打包；尚未在手机上连接设备实测。

## 许可证与来源

代码按 [GPL-3.0](license) 发布，与上游 SDR++ 相同；上游作者为 Alexandre Rouma（Ryzerth）及 SDR++ 贡献者。OmniCore Host 按 GPL-3.0-or-later 发布。本项目是独立分支，不代表上游背书，源码中保留上游版权与 Git 历史。
