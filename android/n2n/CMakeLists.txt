# n2n 3.1.1 静态库（安卓 NDK 构建，edge 客户端侧）
#
# 裁剪说明（相对上游 src/）：
#   - 排除 supernode.c       ：supernode 守护进程，含 daemon/setuid 等安卓不需要的逻辑
#   - 排除 n2n_port_mapping.c：依赖未纳入仓库的 miniupnp/natpmp 子模块
#   - 排除 tuntap_*.c        ：平台虚拟网卡后端，改由安卓自研后端（见 jni 层）提供
#
# 不定义 HAVE_LIBCRYPTO / HAVE_ZSTD / HAVE_LIBCAP / N2N_HAVE_TCP，
# 走上游自带 AES/SPECK/TF/LZO 实现，不引入系统库依赖。

cmake_minimum_required(VERSION 3.22)
project(n2n C)

set(N2N_SRC_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(N2N_INC_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/include)

set(N2N_SOURCES
    ${N2N_SRC_DIR}/aes.c
    ${N2N_SRC_DIR}/auth.c
    ${N2N_SRC_DIR}/cc20.c
    ${N2N_SRC_DIR}/curve25519.c
    ${N2N_SRC_DIR}/edge.c
    ${N2N_SRC_DIR}/edge_management.c
    ${N2N_SRC_DIR}/edge_utils.c
    ${N2N_SRC_DIR}/header_encryption.c
    ${N2N_SRC_DIR}/hexdump.c
    ${N2N_SRC_DIR}/json.c
    ${N2N_SRC_DIR}/management.c
    ${N2N_SRC_DIR}/minilzo.c
    ${N2N_SRC_DIR}/n2n.c
    ${N2N_SRC_DIR}/n2n_regex.c
    ${N2N_SRC_DIR}/network_traffic_filter.c
    ${N2N_SRC_DIR}/pearson.c
    ${N2N_SRC_DIR}/random_numbers.c
    ${N2N_SRC_DIR}/sn_management.c
    ${N2N_SRC_DIR}/sn_selection.c
    ${N2N_SRC_DIR}/sn_utils.c
    ${N2N_SRC_DIR}/speck.c
    ${N2N_SRC_DIR}/tf.c
    ${N2N_SRC_DIR}/transform_aes.c
    ${N2N_SRC_DIR}/transform_cc20.c
    ${N2N_SRC_DIR}/transform_lzo.c
    ${N2N_SRC_DIR}/transform_null.c
    ${N2N_SRC_DIR}/transform_speck.c
    ${N2N_SRC_DIR}/transform_tf.c
    ${N2N_SRC_DIR}/transform_zstd.c
    ${N2N_SRC_DIR}/wire.c
)

add_library(n2n STATIC ${N2N_SOURCES})

target_include_directories(n2n PUBLIC ${N2N_INC_DIR} PRIVATE ${N2N_SRC_DIR})

target_compile_options(n2n PRIVATE
    -w
    -fno-strict-aliasing
    -DHAVE_CONFIG_H
)

# JNI 共享库：安卓专用 tuntap 后端 + 引擎生命周期封装，链接上面的静态库
add_library(n2nengine SHARED
    ${CMAKE_CURRENT_SOURCE_DIR}/jni/tuntap_android.c
    ${CMAKE_CURRENT_SOURCE_DIR}/jni/n2n_jni.c
)

target_link_libraries(n2nengine n2n log)
