package com.zgs7157.n2n_lan_android

import java.io.FileDescriptor

/**
 * 占位引擎：阶段 2 仅跑通 VPN 建链与生命周期，不收发数据包。
 *
 * 阶段 4 接入 n2n v3 原生引擎（NDK/JNI）后，由真正的引擎实现替换本类：
 * 从 tun fd 读 IP 包 → 加密封装 → 经 protect() 保护的 UDP socket 发往 supernode/对端；
 * 反向把收到的数据包写回 tun fd。
 */
class PlaceholderEngine(private val service: N2NService) : N2NService.TunnelEngine {

    @Volatile
    private var running = false

    override fun attach(fd: FileDescriptor, cfg: TunnelConfig, onLog: (String) -> Unit) {
        running = true
        onLog("占位引擎已挂载（社区 ${cfg.community}，虚拟 IP ${cfg.localIp}）；n2n 引擎待接入。")
    }

    override fun stop() {
        running = false
    }
}
