/*
 * n2n v3 引擎 JNI 封装。
 *
 * 嵌入流程（替代命令行 quick_edge_init）：
 *   1. Kotlin 建立 VpnService 拿到 tun fd，先调 nativeSetFd 注入后端；
 *   2. nativeStart 构造 conf、edge_init、把注入 fd 挂到 eee->device，
 *      起后台线程跑 run_edge_loop；
 *   3. nativeStop 停止主循环、join 线程、edge_term 释放。
 *
 * 阶段一：打通生命周期与通道；UDP socket protect、日志桥接、
 * 二/三层适配在后续阶段补齐。
 */

#include <jni.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "n2n.h"

typedef struct {
    n2n_edge_t *eee;
    pthread_t   thread;
    int         started;
    bool        keep_running_flag;
} engine_ctx_t;

/* 后端（tuntap_android.c）注入 tun fd */
extern void android_tuntap_set_fd(int fd);

static const char *jstr_to_c(JNIEnv *env, jstring js) {
    if (js == NULL) return NULL;
    const char *s = (*env)->GetStringUTFChars(env, js, NULL);
    return s; /* 调用方用 ReleaseStringUTFChars 释放 */
}

static void *loop_thread(void *arg) {
    engine_ctx_t *ctx = (engine_ctx_t *)arg;
    run_edge_loop(ctx->eee);
    return NULL;
}

JNIEXPORT jlong JNICALL
Java_com_zgs7157_n2n_lan_android_NativeEngine_nativeStart(
        JNIEnv *env, jobject thiz,
        jstring jcommunity, jstring jkey,
        jstring jip, jstring jmask,
        jint jmtu, jstring jsn) {

    n2n_edge_conf_t conf;
    int rv = 0;

    const char *community = jstr_to_c(env, jcommunity);
    const char *key       = jstr_to_c(env, jkey);
    const char *ip        = jstr_to_c(env, jip);
    const char *mask      = jstr_to_c(env, jmask);
    const char *sn        = jstr_to_c(env, jsn);

    if (!community || !key || !ip || !mask || !sn) {
        if (community) (*env)->ReleaseStringUTFChars(env, jcommunity, community);
        if (key)      (*env)->ReleaseStringUTFChars(env, jkey, key);
        if (ip)       (*env)->ReleaseStringUTFChars(env, jip, ip);
        if (mask)     (*env)->ReleaseStringUTFChars(env, jmask, mask);
        if (sn)       (*env)->ReleaseStringUTFChars(env, jsn, sn);
        return 0;
    }

    edge_init_conf_defaults(&conf);

    strncpy((char *)conf.community_name, community, N2N_COMMUNITY_SIZE - 1);
    conf.community_name[N2N_COMMUNITY_SIZE - 1] = '\0';

    conf.encrypt_key   = strdup(key);
    conf.transop_id    = N2N_TRANSFORM_ID_AES;
    conf.compression   = N2N_COMPRESSION_ID_NONE;
    conf.header_encryption = HEADER_ENCRYPTION_NONE;
    conf.drop_multicast = 1;
    conf.allow_p2p      = 1;

    if (edge_conf_add_supernode(&conf, sn) != 0) {
        free(conf.encrypt_key);
        goto fail_release;
    }

    if (edge_verify_conf(&conf) != 0) {
        free(conf.encrypt_key);
        goto fail_release;
    }

    engine_ctx_t *ctx = (engine_ctx_t *)calloc(1, sizeof(engine_ctx_t));
    if (!ctx) goto fail_release;

    ctx->eee = edge_init(&conf, &rv);
    if (!ctx->eee) {
        free(ctx);
        free(conf.encrypt_key);
        goto fail_release;
    }

    /* 把注入的 tun fd 挂到设备句柄（后端从 g_injected_fd 取） */
    if (tuntap_open(&ctx->eee->device, "n2n0", "static",
                    (char *)ip, (char *)mask, NULL, (int)jmtu, 0) < 0) {
        edge_term(ctx->eee);
        free(ctx);
        free(conf.encrypt_key);
        goto fail_release;
    }

    ctx->keep_running_flag = 1;
    ctx->eee->keep_running = &ctx->keep_running_flag;

    if (pthread_create(&ctx->thread, NULL, loop_thread, ctx) != 0) {
        edge_term(ctx->eee);
        free(ctx);
        free(conf.encrypt_key);
        goto fail_release;
    }
    ctx->started = 1;

    free(conf.encrypt_key);

fail_release:
    (*env)->ReleaseStringUTFChars(env, jcommunity, community);
    (*env)->ReleaseStringUTFChars(env, jkey, key);
    (*env)->ReleaseStringUTFChars(env, jip, ip);
    (*env)->ReleaseStringUTFChars(env, jmask, mask);
    (*env)->ReleaseStringUTFChars(env, jsn, sn);
    return (jlong)(intptr_t)ctx;
}

JNIEXPORT void JNICALL
Java_com_zgs7157_n2n_lan_android_NativeEngine_nativeSetFd(
        JNIEnv *env, jobject thiz, jlong handle, jint fd) {
    (void)env; (void)thiz;
    if (handle == 0) return;
    android_tuntap_set_fd((int)fd);
}

JNIEXPORT void JNICALL
Java_com_zgs7157_n2n_lan_android_NativeEngine_nativeStop(
        JNIEnv *env, jobject thiz, jlong handle) {
    (void)env; (void)thiz;
    if (handle == 0) return;

    engine_ctx_t *ctx = (engine_ctx_t *)(intptr_t)handle;
    if (ctx->started) {
        ctx->keep_running_flag = 0;
        pthread_join(ctx->thread, NULL);
        ctx->started = 0;
    }
    if (ctx->eee) {
        edge_term(ctx->eee);
        ctx->eee = NULL;
    }
    free(ctx);
}
