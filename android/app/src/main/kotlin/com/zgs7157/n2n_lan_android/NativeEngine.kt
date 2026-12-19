package com.zgs7157.n2n_lan_android

import java.io.FileDescriptor

/**
 * n2n v3 原生引擎（NDK/JNI），替换阶段一的占位引擎。
 *
 * 生命周期：
 *   attach：先把 VpnService 注入的 tun fd 交给原生后端，再 nativeStart
 *            完成 edge_init、挂设备句柄并起后台主循环线程；
 *   stop  ：停止主循环、回收原生引擎。
 *
 * 阶段一已打通：静态库编译、tun fd 注入、主循环线程、停止回收。
 * 待后续阶段补齐：UDP socket protect、日志桥接、二层/三层适配与领号协议。
 */
class NativeEngine(private val service: N2NService) : N2NService.TunnelEngine {

    private var handle: Long = 0L

    companion object {
        init {
            System.loadLibrary("n2nengine")
        }
    }

    private external fun nativeStart(
        community: String,
        key: String,
        ip: String,
        mask: String,
        mtu: Int,
        supernode: String,
    ): Long

    private external fun nativeSetFd(handle: Long, fd: Int)

    private external fun nativeStop(handle: Long)

    override fun attach(fd: FileDescriptor, cfg: TunnelConfig, onLog: (String) -> Unit) {
        val fdInt = fd.toIntFd()
        if (fdInt < 0) {
            onLog("引擎挂载失败：无效的 tun fd")
            return
        }

        // 先注入 fd，nativeStart 内的后端从该句柄取设备
        nativeSetFd(0L, fdInt)

        handle = nativeStart(
            community = cfg.community,
            key = cfg.key,
            ip = cfg.localIp,
            mask = "255.255.255.0",
            mtu = cfg.mtu,
            supernode = cfg.supernode,
        )

        if (handle == 0L) {
            onLog("n2n 引擎启动失败：edge_init 未返回实例")
            return
        }
        onLog("n2n 引擎已挂载（社区 ${cfg.community}，虚拟 IP ${cfg.localIp}）")
    }

    override fun stop() {
        if (handle != 0L) {
            nativeStop(handle)
            handle = 0L
        }
    }

    /** 反射取 FileDescriptor 内部的 int 句柄。 */
    private fun FileDescriptor.toIntFd(): Int {
        return try {
            val field = FileDescriptor::class.java.getDeclaredField("fd")
            field.isAccessible = true
            field.getInt(this)
        } catch (_: Throwable) {
            -1
        }
    }
}
