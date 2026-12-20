package com.zgs7157.n2n_lan_android

import android.util.Log

/**
 * n2n v3 原生引擎（NDK/JNI），替换阶段一的占位引擎。
 *
 * 生命周期：
 *   attach：先把 VpnService 注入的 tun fd 交给原生后端，注册回调对象，
 *           再 nativeStart 完成 edge_init、挂设备句柄并起后台主循环线程；
 *   stop  ：停止主循环、回收原生引擎。
 *
 * 已打通：静态库编译、tun fd 注入、主循环线程、停止回收、UDP socket protect、
 *         原生日志桥接。待后续阶段补齐：二层/三层适配与领号协议。
 */
class NativeEngine(private val service: N2NService) : N2NService.TunnelEngine {

    private var handle: Long = 0L
    private var logSink: ((String) -> Unit)? = null

    companion object {
        private const val TAG = "n2n_engine"

        init {
            try {
                System.loadLibrary("n2nengine")
                Log.d(TAG, "loadLibrary n2nengine OK")
            } catch (t: Throwable) {
                Log.d(TAG, "loadLibrary FAILED: ${t.javaClass.name}: ${t.message}")
            }
        }
    }

    private external fun nativeSetCallback(callback: Any)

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

    override fun attach(fd: Int, cfg: TunnelConfig, onLog: (String) -> Unit) {
        if (fd < 0) {
            onLog("引擎挂载失败：无效的 tun fd")
            return
        }
        Log.d(TAG, "attach fd=$fd community=${cfg.community}")

        logSink = onLog

        // 注册本对象作为原生回调目标（protectFd / log）
        nativeSetCallback(this)

        // 先注入 fd，nativeStart 内的后端从该句柄取设备
        nativeSetFd(0L, fd)

        handle = nativeStart(
            community = cfg.community,
            key = cfg.key,
            ip = cfg.localIp,
            mask = "255.255.255.0",
            mtu = cfg.mtu,
            supernode = cfg.supernode,
        )
        Log.d(TAG, "nativeStart returned handle=$handle")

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
        logSink = null
    }

    /** 原生回调：保护出站 supernode UDP socket，避免被自己路由回 tun。 */
    fun protectFd(fd: Int): Boolean = service.protect(fd)

    /** 原生回调：把原生日志行回传给 Flutter 事件通道。 */
    fun log(line: String) {
        logSink?.invoke(line)
    }
}
