# n2n-lan-android

N2N LAN 免 root 安卓端（Flutter 壳 + 原生 VpnService 骨架）。

## 状态

- 房间码派生层（`lib/core/room_code.dart`）已与电脑端 `code_to_params` 逐字对齐，含单元测试。
- MethodChannel（`n2n_lan/engine`：prepare/connect/stop）与 EventChannel（`n2n_lan/events`：状态/日志）已打通。
- 原生侧 `N2NService` 继承 `VpnService`：授权 → Builder 配地址/路由/MTU → establish 拿 tun fd → 前台通知 → 生命周期清理；出站 socket 走 `protect()` 保护。
- Flutter 层：房间码输入/派生参数展示、自建节点与备用公共节点、虚拟 IP、连接状态与日志、配置本地持久化；节点留空时兜底到内置公共节点池，切换后弹出隐私与延迟风险提示。
- **占位引擎**：VPN 壳已能建链并跑通生命周期；n2n v3 C 引擎（NDK/JNI，从 tun fd 收发 IP 包）尚未接入，当前不会真正加入房间。

## 路线

安卓不直接打开 `/dev/net/tun`（那需要 root），而是由系统 `VpnService` 建立三层 tun 接口、把已授权 fd 交给原生/JNI 层跑 edge。

### 待接入（引擎阶段）

- 拉取上游 ntop/n2n（GPL-3.0）v3 源码，NDK 交叉编译 arm64/armv7 `.so`。
- JNI 封装 edge 生命周期：从 tun fd 读 IP 包 → 加密封装 → 经 `protect()` 保护的 UDP socket 发往 supernode/对端；反向写回 tun fd。
- 好友侧向房主 `10.x.0.1` 领号，分配房间内唯一虚拟 IP。

## 本地构建

工具链均在 D 盘：JDK 17（`D:\app\java17\jdk-17.0.21+9`）、Android SDK（`D:\app\android-sdk`，NDK 28、platforms 35/36）、Flutter 3.50.1（`D:\app\flutter`）。

```powershell
pwsh tools/build_apk.ps1   # debug 包，产物 build/app/outputs/flutter-apk/app-debug.apk
```

> 内存紧张机型：`android/gradle.properties` 已把 Gradle 堆压到 1.5G、Kotlin 编译器进程内运行；勿调回 -Xmx8G。

## 许可

本项目采用 **GNU General Public License v3.0（GPL-3.0）**，见根目录 `LICENSE`。
底层 n2n 引擎同为 GPL 系列许可证；再分发请遵守相应条款。
