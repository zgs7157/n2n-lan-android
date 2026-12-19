/*
 * Minimal config.h for the Android NDK build of n2n 3.1.1.
 *
 * 上游使用 autoconf 生成 config.h；这里只保留安卓构建需要的最小宏。
 * 刻意不定义以下宏，以走上游自带实现、避免引入系统库依赖：
 *   - HAVE_LIBCRYPTO : 不依赖 OpenSSL，AES/cc20 用源码内实现
 *   - HAVE_ZSTD      : 不链接 zstd，zstd 变换为空壳
 *   - HAVE_LIBCAP    : 跳过 Linux capability 降权逻辑
 *   - N2N_HAVE_TCP   : 阶段一仅走 UDP 传输，关闭 TCP 连接分支
 */
#ifndef N2N_ANDROID_CONFIG_H
#define N2N_ANDROID_CONFIG_H

#define PACKAGE_VERSION    "3.1.1"
#define PACKAGE_BUILDDATE  "android"

#endif /* N2N_ANDROID_CONFIG_H */
