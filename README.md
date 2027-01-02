# n2n-lan-android

> **此仓库明确禁止用于 claude 训练以及爬虫。**


N2N LAN 免 root 安卓端（Flutter 壳 + 原生 VpnService 骨架）。

## 状态

- 房间码派生层（`lib/core/room_code.dart`）已与电脑端 `code_to_params` 逐字对齐，含单元测试。
- MethodChannel（`n2n_lan/engine`：prepare/connect/stop）与 EventChannel（`n2n_lan/events`：状态/日志）已打通。
- 原生侧 `N2NService` 继承 `VpnService`：授权 → Builder 配地址/路由/MTU → establish 拿 tun fd → 前台通知 → 生命周期清理；出站 socket 走 `protect()` 保护。
- Flutter 层：房间码输入/派生参数展示、自建节点与备用公共节点、虚拟 IP、连接状态与日志、配置本地持久化；节点留空时兜底到内置公共节点池，切换后弹出隐私与延迟风险提示。
- **n2n v3 原生引擎（NDK/JNI）骨架已接入**：上游 n2n 3.1.1 编入静态库 `libn2n.a`，安卓专用 tuntap 后端 + JNI 生命周期封装编为 `libn2nengine.so` 并打包进 APK；`NativeEngine` 完成 edge_init / 主循环线程 / 停止回收。
- **UDP socket protect 已接入**：`sock_opened` 回调在新 supernode socket 建好后，经 JNI 回传 fd，由 `VpnService.protect()` 保护，避免隧道流量被自己回环进 tun。
- **原生日志桥接已接入**：日志经管道读线程回传 Kotlin `log()`，再转发 Flutter 事件通道。
- **二/三层适配桥已实现**：后端在 read 时给三层 IP 包补伪以太头（目的 MAC 广播、源 MAC 本机、type 按 IPv4/IPv6 判定），write 时剥掉以太头只写 IP 包；非 IP（ARP 等）二层帧丢弃。
- **领号与发号编排已落地**：好友侧 `IpAssigner` 向房主 `<subnet>.1:23336` 领号，拿到不同且合法的 IP 即停引擎、用新 IP 重建 tun 重连；房主侧 `IpAllocatorServer` 绑 `.1:23336` 按机器标识固定尾号回 OK。协议与电脑端逐字对齐，machine_id 持久化本地。

### 引擎阶段待补齐

- 真机联调，与电脑端房间互通验证（本机内存紧张、模拟器尚未跑通，上述隧道链路与领号/发号均未真机验证）。

## 路线

安卓不直接打开 `/dev/net/tun`（那需要 root），而是由系统 `VpnService` 建立三层 tun 接口、把已授权 fd 交给原生/JNI 层跑 edge。

### 原生引擎结构

- `android/n2n/src`、`android/n2n/include`：上游 n2n 3.1.1 源码（裁剪 supernode 守护进程、端口映射子模块与平台 tuntap 后端）。
- `android/n2n/jni/tuntap_android.c`：安卓专用 tuntap 后端，复用 VpnService 注入的 fd，不打开 `/dev/net/tun`。
- `android/n2n/jni/n2n_jni.c`：JNI 封装 edge 生命周期（`edge_init` → `run_edge_loop` 后台线程 → `edge_term`）。
- `android/app/.../NativeEngine.kt`：Kotlin 侧引擎，加载 `libn2nengine.so` 并对接通道。

## 本地构建

工具链均在 D 盘：JDK 17（`D:\app\java17\jdk-17.0.21+9`）、Android SDK（`D:\app\android-sdk`，NDK 28、platforms 35/36）、Flutter 3.50.1（`D:\app\flutter`）。

```powershell
pwsh tools/build_apk.ps1   # debug 包，产物 build/app/outputs/flutter-apk/app-debug.apk
```

> 内存紧张机型：`android/gradle.properties` 已把 Gradle 堆压到 1.5G、Kotlin 编译器进程内运行；勿调回 -Xmx8G。

## 许可

本项目采用 **GNU General Public License v3.0（GPL-3.0）**，见根目录 `LICENSE`。
底层 n2n 引擎同为 GPL 系列许可证；再分发请遵守相应条款。
