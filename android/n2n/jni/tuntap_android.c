/*
 * 安卓专用 tuntap 后端（替代上游 tuntap_linux.c 等平台后端）。
 *
 * 免 root 模型：虚拟网卡由系统 VpnService 建立，fd 由 Kotlin 层注入；
 * 本后端不再打开 /dev/net/tun，也不做 netlink 地址/路由配置（这些已由
 * VpnService.Builder 完成）。
 *
 * 二/三层适配桥：上游 n2n 走二层 TAP（带以太头），而 VpnService 只提供
 * 三层 TUN（纯 IP 包，无以太头）。本后端在两侧做以太头加剥：
 *   - read  : 从 tun 读到 IP 包，补一层伪以太头（目的 MAC 用广播，
 *             源 MAC 用本机 MAC，type 按 IPv4/IPv6 判定）交给上游；
 *   - write : 上游传入以太帧，剥掉前 14 字节以太头，只把 IP 包写回 tun；
 *             非 IP（ARP 等）二层帧直接丢弃。
 *
 * 上游 edge 主循环通过下列五个符号访问虚拟网卡，这里补齐静态库的未定义引用：
 *   tuntap_open / tuntap_read / tuntap_write / tuntap_close / tuntap_get_address
 */

#include "n2n.h"

#include <unistd.h>
#include <string.h>
#include <arpa/inet.h>

/* VpnService 注入的 tun fd；< 0 表示尚未注入。 */
static int g_injected_fd = -1;

void android_tuntap_set_fd(int fd) {
    g_injected_fd = fd;
}

int tuntap_open(tuntap_dev *device,
                char *dev,
                const char *address_mode,
                char *device_ip,
                char *device_mask,
                const char *device_mac,
                int mtu,
                int metric) {
    if (g_injected_fd < 0) {
        traceEvent(TRACE_ERROR, "android tuntap: no injected fd");
        return -1;
    }

    memset(device, 0, sizeof(*device));
    device->fd = g_injected_fd;
    device->mtu = (uint16_t)mtu;

    if (device_ip && device_ip[0]) {
        device->ip_addr = inet_addr(device_ip);
    }
    if (device_mask && device_mask[0]) {
        device->device_mask = inet_addr(device_mask);
    }

    if (device_mac && device_mac[0]) {
        str2mac(device->mac_addr, device_mac);
    } else {
        memrnd(device->mac_addr, N2N_MAC_SIZE);
        device->mac_addr[0] &= (uint8_t)~0x01; /* 清组播位 */
        device->mac_addr[0] |= 0x02;          /* 置本地管理位 */
    }

    if (dev && dev[0]) {
        strncpy(device->dev_name, dev, N2N_IFNAMSIZ - 1);
    } else {
        strncpy(device->dev_name, "n2n0", N2N_IFNAMSIZ - 1);
    }
    device->dev_name[N2N_IFNAMSIZ - 1] = '\0';

    return device->fd;
}

/* tun -> 网络：读 IP 包，补伪以太头后返回给上游。 */
int tuntap_read(struct tuntap_dev *tuntap, unsigned char *buf, int len) {
    if (tuntap->fd < 0) {
        return -1;
    }
    if (len < ETH_FRAMESIZE + 1) {
        return -1;
    }

    /* IP 包放进以太头之后的位置 */
    unsigned char *ip = buf + ETH_FRAMESIZE;
    int ip_len = (int)read(tuntap->fd, ip, (size_t)(len - ETH_FRAMESIZE));
    if (ip_len <= 0) {
        return ip_len;
    }

    const uint8_t ver = ip[0] >> 4;
    uint16_t type;
    if (ver == 4) {
        type = htons(0x0800); /* IPv4 */
    } else if (ver == 6) {
        type = htons(0x86dd); /* IPv6 */
    } else {
        traceEvent(TRACE_WARNING, "drop non-IP tun packet (ver=%u)", ver);
        return -1;
    }

    ether_hdr_t *eh = (ether_hdr_t *)buf;
    /* 目的 MAC：广播伪 MAC，交由上游按广播发给已知 peers */
    memset(eh->dhost, 0xff, ETH_ADDR_LEN);
    /* 源 MAC：本机 MAC */
    memcpy(eh->shost, tuntap->mac_addr, ETH_ADDR_LEN);
    eh->type = type;

    return ETH_FRAMESIZE + ip_len;
}

/* 网络 -> tun：上游传入以太帧，剥头后只把 IP 包写回 tun。 */
int tuntap_write(struct tuntap_dev *tuntap, unsigned char *buf, int len) {
    if (tuntap->fd < 0) {
        return -1;
    }
    if (len < ETH_FRAMESIZE) {
        return -1;
    }

    ether_hdr_t *eh = (ether_hdr_t *)buf;
    const uint16_t type = ntohs(eh->type);
    if (type != 0x0800 && type != 0x86dd) {
        /* ARP / 其他二层帧，三层 tun 不处理，静默丢弃 */
        traceEvent(TRACE_DEBUG, "drop non-IP ether frame type=0x%04x", type);
        return len;
    }

    const int ip_len = len - ETH_FRAMESIZE;
    return (int)write(tuntap->fd, buf + ETH_FRAMESIZE, (size_t)ip_len);
}

void tuntap_close(struct tuntap_dev *tuntap) {
    /*
     * 不关闭注入的 fd：它由 VpnService 持有并统一释放。
     * 上游在 read 出错时会 close + open 重建，这里仅复位句柄，
     * 后续 tuntap_open 会重新复用注入 fd。
     */
    if (tuntap->fd >= 0) {
        tuntap->fd = -1;
    }
}

void tuntap_get_address(struct tuntap_dev *tuntap) {
    /* 接口地址已由 VpnService.Builder 设定，无需查询。 */
    (void)tuntap;
}
