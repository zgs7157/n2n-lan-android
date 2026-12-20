package com.zgs7157.n2n_lan_android

import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.InetSocketAddress
import java.util.concurrent.atomic.AtomicBoolean

/**
 * 房主侧发号服务，协议与电脑端 `IpAllocator` 对齐：
 *
 *   收 `N2NLANIP|REQ|<code>|<mid>`，回 `N2NLANIP|OK|<code>|<IP>`。
 *
 * 绑定 `<subnet>.1:23336`，同一机器标识固定同一尾号（.2 起）；
 * 发号表存内存，重启房间后按新连接重新分配。
 */
class IpAllocatorServer(
    private val subnet: String,
    private val code: String,
) {

    private companion object {
        const val PORT = 23336
        const val TAG = "N2NLANIP"
        const val BUF = 512
    }

    private val running = AtomicBoolean(false)
    private var socket: DatagramSocket? = null
    private var thread: Thread? = null
    private val alloc = mutableMapOf<String, Int>()
    private var nextTail = 2

    fun start() {
        if (running.get()) return
        val bindAddr = InetAddress.getByName("$subnet.1")
        val s = DatagramSocket(null)
        s.reuseAddress = true
        s.bind(InetSocketAddress(bindAddr, PORT))
        socket = s
        running.set(true)
        thread = Thread { loop() }.also { it.start() }
    }

    private fun loop() {
        val buf = ByteArray(BUF)
        while (running.get()) {
            val pkt = DatagramPacket(buf, buf.size)
            try {
                socket?.receive(pkt)
            } catch (_: Throwable) {
                break
            }
            val text = String(pkt.data, 0, pkt.length, Charsets.UTF_8).trim()
            val parts = text.split("|")
            if (parts.size != 4 || parts[0] != TAG ||
                parts[1] != "REQ" || parts[2] != code
            ) continue

            val mid = parts[3].trim()
            if (mid.isEmpty()) continue

            val ip = serve(mid) ?: continue
            val reply = "$TAG|OK|$code|$ip".toByteArray(Charsets.UTF_8)
            try {
                socket?.send(DatagramPacket(reply, reply.size, pkt.address, pkt.port))
            } catch (_: Throwable) {
            }
        }
    }

    private fun serve(mid: String): String? {
        alloc[mid]?.let { return "$subnet.$it" }
        if (nextTail > 254) return null
        alloc[mid] = nextTail
        return "$subnet.${nextTail++}"
    }

    fun stop() {
        running.set(false)
        try { socket?.close() } catch (_: Throwable) { }
        socket = null
        thread = null
    }
}
