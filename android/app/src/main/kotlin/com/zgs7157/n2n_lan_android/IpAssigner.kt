package com.zgs7157.n2n_lan_android

import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.InetSocketAddress

/**
 * 好友侧领号客户端，协议与电脑端 `client/n2n_room_manager.py` 逐字对齐：
 *
 *   请求：`N2NLANIP|REQ|<code>|<mid>`
 *   应答：`N2NLANIP|OK|<code>|<IP>`
 *
 * 端口 23336，目标房主地址 `<subnet>.1`。
 *
 * 注意：
 *   - 必须绑自己的虚拟 IP 发出，否则包会从物理网卡走、进不了虚拟网段；
 *   - 该 socket **不调用 protect**：目标是虚拟网段，应走 tun 隧道，
 *     protect 只用于直连 supernode 的出站 socket。
 */
class IpAssigner(
    private val subnet: String,
    private val code: String,
    private val mid: String,
) {

    companion object {
        private const val PORT = 23336
        private const val TAG = "N2NLANIP"
        private const val BUF = 512
    }

    /**
     * 向房主申请房间内唯一的虚拟 IP。
     *
     * @param currentIp 本机当前虚拟 IP（用于绑定源地址）
     * @param timeoutMs 整体等待超时（对应 PC 端 22 秒）
     * @return 房主分配的 IP（如 `10.30.0.5`）；超时或失败返回 `null`
     */
    fun requestIp(currentIp: String, timeoutMs: Long = 22000): String? {
        if (subnet.isEmpty() || code.isEmpty() || currentIp.isEmpty()) return null

        val sock = DatagramSocket()
        try {
            sock.bind(InetSocketAddress(InetAddress.getByName(currentIp), 0))
            sock.soTimeout = 1200

            val msg = "$TAG|REQ|$code|$mid".toByteArray(Charsets.UTF_8)
            val host = InetAddress.getByName("$subnet.1")
            val deadline = System.currentTimeMillis() + timeoutMs

            while (System.currentTimeMillis() < deadline) {
                try {
                    sock.send(DatagramPacket(msg, msg.size, host, PORT))
                } catch (_: Throwable) {
                    /* 继续重试，直到超时 */
                }

                val buf = ByteArray(BUF)
                val pkt = DatagramPacket(buf, buf.size)
                try {
                    sock.receive(pkt)
                } catch (_: Throwable) {
                    continue
                }

                val text = String(pkt.data, 0, pkt.length, Charsets.UTF_8).trim()
                val parts = text.split("|")
                if (parts.size == 4 &&
                    parts[0] == TAG && parts[1] == "OK" && parts[2] == code
                ) {
                    return parts[3].trim().ifEmpty { null }
                }
            }
        } catch (_: Throwable) {
            return null
        } finally {
            try { sock.close() } catch (_: Throwable) { }
        }
        return null
    }
}
