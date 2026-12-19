package com.zgs7157.n2n_lan_android

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Intent
import android.net.VpnService
import android.os.Build
import android.os.ParcelFileDescriptor
import androidx.core.app.NotificationCompat
import java.io.FileDescriptor

/**
 * 隧道配置（与电脑端 edge 启动参数口径对齐）。
 *
 * @property community n2n community，形如 room-xxxx-xxxx
 * @property key 16 位传输密钥
 * @property localIp 本机虚拟 IP，形如 10.30.0.2
 * @property subnet 虚拟网段，形如 10.30.0
 * @property supernode 超级节点地址 host:port
 * @property mtu 虚拟网卡 MTU
 */
data class TunnelConfig(
    val community: String,
    val key: String,
    val localIp: String,
    val subnet: String,
    val supernode: String,
    val mtu: Int,
)

/** 隧道生命周期状态，回传给 Flutter 层。 */
enum class TunnelState { IDLE, CONNECTING, CONNECTED, FAILED, STOPPED }

/**
 * 免 root 隧道托管服务。
 *
 * 路线：由系统 [VpnService] 建立三层 tun 接口并拿到 fd，再把 fd 交给引擎层收发 IP 包；
 * 不直接打开 /dev/net/tun，因此不需要 root。
 *
 * 当前阶段：先把 VPN 建链、授权、前台通知与生命周期跑通；
 * n2n v3 引擎（NDK/JNI）在后续阶段接入 [TunnelEngine]。
 */
class N2NService : VpnService() {

    companion object {
        const val ACTION_CONNECT = "com.zgs7157.n2n_lan.CONNECT"
        const val ACTION_STOP = "com.zgs7157.n2n_lan.STOP"

        const val EXTRA_CONFIG = "config"

        private const val CHANNEL_ID = "n2n_lan_tunnel"
        private const val NOTIF_ID = 1001

        /** 当前运行的服务实例，供 Activity 注册回调。 */
        @Volatile
        var instance: N2NService? = null
    }

    private var tunFd: ParcelFileDescriptor? = null
    private var engine: TunnelEngine? = null
    private var config: TunnelConfig? = null

    /** 状态 / 日志回调，由 MainActivity 注册。 */
    var listener: Listener? = null

    interface Listener {
        fun onState(state: TunnelState, message: String)
        fun onLog(line: String)
    }

    override fun onCreate() {
        super.onCreate()
        instance = this
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP -> {
                stopTunnel()
                return START_NOT_STICKY
            }
            ACTION_CONNECT -> {
                @Suppress("DEPRECATION")
                val map = intent.getSerializableExtra(EXTRA_CONFIG) as? HashMap<*, *>
                if (map != null) {
                    val cfg = TunnelConfig(
                        community = map["community"] as? String ?: "",
                        key = map["key"] as? String ?: "",
                        localIp = map["localIp"] as? String ?: "",
                        subnet = map["subnet"] as? String ?: "",
                        supernode = map["supernode"] as? String ?: "",
                        mtu = (map["mtu"] as? Number)?.toInt() ?: 1280,
                    )
                    startTunnel(cfg)
                }
            }
            else -> Unit
        }
        return START_STICKY
    }

    /** 建立 VPN 隧道并启动引擎。 */
    private fun startTunnel(cfg: TunnelConfig) {
        stopTunnelInternal(notify = false)
        config = cfg
        listener?.onState(TunnelState.CONNECTING, "正在建立隧道 ${cfg.community} …")

        val builder = Builder()
        builder.setMtu(cfg.mtu)
        builder.addAddress(cfg.localIp, 24)
        builder.addRoute("${cfg.subnet}.0", 24)
        // 不接管全局流量，只路由虚拟网段；出站连接由引擎通过 protect() 走原始网卡。
        builder.setSession("N2N LAN · ${cfg.community}")

        val fd = try {
            builder.establish()
        } catch (t: Throwable) {
            listener?.onState(TunnelState.FAILED, "建立虚拟网卡失败：${t.message}")
            return
        }
        if (fd == null) {
            listener?.onState(TunnelState.FAILED, "建立虚拟网卡失败：系统返回空 fd")
            return
        }
        tunFd = fd

        startForegroundNotification()

        // 引擎接入点：n2n v3 原生引擎（NDK/JNI），tun fd 交给原生后端收发。
        val eng = engine ?: run {
            engine = NativeEngine(this)
            engine!!
        }
        eng.attach(fd.fileDescriptor, cfg) { line -> listener?.onLog(line) }

        listener?.onState(TunnelState.CONNECTED, "隧道已建立：${cfg.community}（${cfg.localIp}）")
    }

    /** 停止隧道并释放 fd。 */
    fun stopTunnel() {
        stopTunnelInternal(notify = true)
    }

    private fun stopTunnelInternal(notify: Boolean) {
        try { engine?.stop() } catch (_: Throwable) {}
        engine = null
        try { tunFd?.close() } catch (_: Throwable) {}
        tunFd = null
        stopForeground(STOP_FOREGROUND_REMOVE)
        if (notify) listener?.onState(TunnelState.STOPPED, "已断开")
        config = null
    }

    private fun startForegroundNotification() {
        val nm = getSystemService(NotificationManager::class.java)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val channel = NotificationChannel(
                CHANNEL_ID,
                "N2N LAN 隧道",
                NotificationManager.IMPORTANCE_LOW,
            )
            nm.createNotificationChannel(channel)
        }

        val pendingIntent = PendingIntent.getActivity(
            this,
            0,
            packageManager.getLaunchIntentForPackage(packageName),
            PendingIntent.FLAG_IMMUTABLE,
        )

        val notification: Notification = NotificationCompat.Builder(this, CHANNEL_ID)
            .setContentTitle("N2N LAN")
            .setContentText("虚拟局域网运行中")
            .setSmallIcon(R.mipmap.ic_launcher)
            .setContentIntent(pendingIntent)
            .setOngoing(true)
            .build()

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            startForeground(NOTIF_ID, notification, android.content.pm.ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE)
        } else {
            startForeground(NOTIF_ID, notification)
        }
    }

    override fun onDestroy() {
        stopTunnelInternal(notify = false)
        if (instance === this) instance = null
        super.onDestroy()
    }

    /** 供引擎层保护出站 socket，避免隧道流量被自己回环进 tun。 */
    fun protectSocket(socket: java.net.DatagramSocket): Boolean = protect(socket)

    /** 引擎抽象：阶段 4 替换为 n2n v3 原生实现。 */
    interface TunnelEngine {
        fun attach(fd: FileDescriptor, cfg: TunnelConfig, onLog: (String) -> Unit)
        fun stop()
    }
}
