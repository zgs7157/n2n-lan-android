/*
 * 安卓专用 tuntap 后端（替代上游 tuntap_linux.c 等平台后端）。
 *
 * 免 root 模型：虚拟网卡由系统 VpnService 建立，fd 由 Kotlin 层注入；
 * 本后端不再打开 /dev/net/tun，也不做 netlink 地址/路由配置（这些已由
 * VpnService.Builder 完成）。read/write 直接在注入的 fd 上进行。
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

int tuntap_read(struct tuntap_dev *tuntap, unsigned char *buf, int len) {
    if (tuntap->fd < 0) {
        return -1;
    }
    return (int)read(tuntap->fd, buf, (size_t)len);
}

int tuntap_write(struct tuntap_dev *tuntap, unsigned char *buf, int len) {
    if (tuntap->fd < 0) {
        return -1;
    }
    return (int)write(tuntap->fd, buf, (size_t)len);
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
