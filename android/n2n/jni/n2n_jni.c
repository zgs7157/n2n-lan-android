/*
 * n2n v3 引擎 JNI 封装。
 *
 * 嵌入流程（替代命令行 quick_edge_init）：
 *   1. Kotlin 建立 VpnService 拿到 tun fd，先 nativeSetFd 注入后端；
 *   2. nativeSetCallback 注册 Kotlin 回调（protectFd / log）；
 *   3. nativeStart 构造 conf、edge_init、挂设备句柄、注册 sock_opened
 *      回调、起后台主循环线程与日志读线程；
 *   4. nativeStop 停止主循环、回收日志线程、edge_term 释放。
 *
 * 已补齐：
 *   - UDP socket 经 sock_opened 回调交给 VpnService.protect() 保护；
 *   - 原生日志经管道读线程回传 Flutter 事件通道。
 */

#include <jni.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>
#include <sys/socket.h>
#include <android/log.h>

#include "n2n.h"

#define N2N_TAG "n2n_jni"
#define NLOG(...) __android_log_print(ANDROID_LOG_DEBUG, N2N_TAG, __VA_ARGS__)

typedef struct {
    n2n_edge_t *eee;
    pthread_t   thread;
    int         started;
    bool        keep_running_flag;
} engine_ctx_t;

/* 后端（tuntap_android.c）注入 tun fd / edge 句柄 */
extern void android_tuntap_set_fd(int fd);
extern void android_tuntap_set_edge(n2n_edge_t *eee);

/* 上游未在 n2n.h 导出：主动建主 UDP socket（首次注册前调用，保证 protect 早于首包） */
extern int supernode_connect(n2n_edge_t *eee);

static JavaVM    *g_jvm        = NULL;
static jobject    g_callback    = NULL;

/* 日志管道：写端交给 setTraceFile，读端由日志线程消费 */
static int        g_log_pipe[2] = {-1, -1};
static FILE      *g_log_file   = NULL;
static pthread_t  g_log_thread;
static int        g_log_running = 0;

static const char *jstr_to_c(JNIEnv *env, jstring js) {
    if (js == NULL) return NULL;
    return (*env)->GetStringUTFChars(env, js, NULL);
}

static void release_jstr(JNIEnv *env, jstring js, const char *c) {
    if (js != NULL && c != NULL) {
        (*env)->ReleaseStringUTFChars(env, js, c);
    }
}

static void *loop_thread(void *arg) {
    engine_ctx_t *ctx = (engine_ctx_t *)arg;
    run_edge_loop(ctx->eee);
    return NULL;
}

/* 新 supernode socket 建好后，回调 Kotlin 用 VpnService.protect() 保护，
 * 避免隧道 UDP 包被自己路由回 tun。 */
static void cb_sock_opened(n2n_edge_t *eee) {
    int fd = edge_get_n2n_socket(eee);
    NLOG("cb_sock_opened fd=%d", fd);
    if (fd < 0 || g_callback == NULL || g_jvm == NULL) return;

    JNIEnv *env = NULL;
    /* 关键：回调既可能来自原生主循环线程，也可能来自 Java 主线程（nativeStart 内主动 connect）。
     * 直接 AttachCurrentThread 对已是 Java 线程的情况是空操作，此时再 DetachCurrentThread
     * 会让 ART 判定 "Detaching thread with non-null env" 直接 abort。
     * 所以先用 GetEnv 判断，只有我们自己 attach 的线程才 detach。 */
    int did_attach = 0;
    if ((*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) {
        if ((*g_jvm)->AttachCurrentThread(g_jvm, &env, NULL) != JNI_OK) return;
        did_attach = 1;
    }

    jclass cls = (*env)->GetObjectClass(env, g_callback);
    jmethodID mid = (*env)->GetMethodID(env, cls, "protectFd", "(I)Z");
    if (mid != NULL) {
        (*env)->CallBooleanMethod(env, g_callback, mid, (jint)fd);
    }
    (*env)->DeleteLocalRef(env, cls);
    if (did_attach) (*g_jvm)->DetachCurrentThread(g_jvm);
}

static void *log_reader_thread(void *arg) {
    (void)arg;
    NLOG("log_reader_thread started");
    if (g_jvm == NULL || g_log_file == NULL) return NULL;

    JNIEnv *env = NULL;
    if ((*g_jvm)->AttachCurrentThread(g_jvm, &env, NULL) != JNI_OK) return NULL;

    char line[1024];
    while (g_log_running && fgets(line, sizeof(line), g_log_file) != NULL) {
        size_t n = strlen(line);
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) {
            line[--n] = '\0';
        }
        if (n == 0 || g_callback == NULL) continue;

        NLOG("trace> %s", line);
        jclass cls = (*env)->GetObjectClass(env, g_callback);
        jmethodID mid = (*env)->GetMethodID(env, cls, "log", "(Ljava/lang/String;)V");
        if (mid != NULL) {
            jstring js = (*env)->NewStringUTF(env, line);
            (*env)->CallVoidMethod(env, g_callback, mid, js);
            (*env)->DeleteLocalRef(env, js);
        }
        (*env)->DeleteLocalRef(env, cls);
    }

    (*g_jvm)->DetachCurrentThread(g_jvm);
    return NULL;
}

JNIEXPORT void JNICALL
Java_com_zgs7157_n2n_1lan_1android_NativeEngine_nativeSetCallback(
        JNIEnv *env, jobject thiz, jobject callback) {
    (void)thiz;
    if (g_callback != NULL) {
        (*env)->DeleteGlobalRef(env, g_callback);
        g_callback = NULL;
    }
    if (callback != NULL) {
        g_callback = (*env)->NewGlobalRef(env, callback);
    }
}

JNIEXPORT jlong JNICALL
Java_com_zgs7157_n2n_1lan_1android_NativeEngine_nativeStart(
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
        release_jstr(env, jcommunity, community);
        release_jstr(env, jkey, key);
        release_jstr(env, jip, ip);
        release_jstr(env, jmask, mask);
        release_jstr(env, jsn, sn);
        return 0;
    }

    NLOG("nativeStart community=%s key=%s ip=%s sn=%s", community, key, ip, sn);

#ifdef NDEBUG
    /* release：引擎默认级别，只留常规/警告/错误，免得往 logcat 刷调试日志 */
    setTraceLevel(2);
#else
    /* debug：打开 DEBUG 级引擎日志，便于联调 */
    setTraceLevel(4);
#endif
    edge_init_conf_defaults(&conf);

    strncpy((char *)conf.community_name, community, N2N_COMMUNITY_SIZE - 1);
    conf.community_name[N2N_COMMUNITY_SIZE - 1] = '\0';

    conf.encrypt_key   = strdup(key);
    conf.transop_id    = N2N_TRANSFORM_ID_AES;
    conf.compression   = N2N_COMPRESSION_ID_NONE;
    conf.header_encryption = HEADER_ENCRYPTION_NONE;
    /* 与 PC 端 `-E` 对齐：接受组播/广播 MAC，不在 edge 层丢弃发现包。 */
    conf.drop_multicast = 0;
    conf.allow_p2p      = 1;

    /* supernode 列表：入参以逗号分隔，逐个加入 conf，引擎在候选间自动切换。
     * 手动扫描逗号，不使用 strtok（上游 DNS 解析链可能污染其静态状态）。 */
    {
        char sn_buf[512];
        strncpy(sn_buf, sn, sizeof(sn_buf) - 1);
        sn_buf[sizeof(sn_buf) - 1] = '\0';
        char *p = sn_buf;
        while (*p != '\0') {
            char *start = p;
            while (*p != '\0' && *p != ',') p++;
            char save = *p;
            *p = '\0';
            while (*start == ' ' || *start == '\t') start++;
            if (*start != '\0') {
                if (edge_conf_add_supernode(&conf, start) != 0) {
                    NLOG("edge_conf_add_supernode FAILED sn=%s", start);
                } else {
                    NLOG("supernode added: %s", start);
                }
            }
            if (save == ',') p++;
        }
    }
    if (conf.sn_num == 0) {
        NLOG("no supernode configured");
        free(conf.encrypt_key);
        goto fail_release;
    }

    if (edge_verify_conf(&conf) != 0) {
        NLOG("edge_verify_conf FAILED");
        free(conf.encrypt_key);
        goto fail_release;
    }
    NLOG("conf verified");

    engine_ctx_t *ctx = (engine_ctx_t *)calloc(1, sizeof(engine_ctx_t));
    if (!ctx) goto fail_release;

    /* 先保存 JavaVM：edge_init 内部会打开首个 UDP socket，需要立刻交给 protect */
    (*env)->GetJavaVM(env, &g_jvm);

    ctx->eee = edge_init(&conf, &rv);
    NLOG("edge_init returned eee=%p rv=%d", (void *)ctx->eee, rv);
    if (!ctx->eee) {
        free(ctx);
        free(conf.encrypt_key);
        goto fail_release;
    }
    /* 注意：edge_init 只初始化管理口/组播口，主 UDP socket 是在 supernode_connect()
     * 里才创建的。首次注册时 curr_sn 已等于表头，不会走 connect 分支，直接 sendto(-1)
     * 失败 → 白等 2×5 秒重试。所以这里注册回调后主动 connect 一次，让 protect 早于首包。 */
    android_tuntap_set_edge(ctx->eee);

    /* 把注入的 tun fd 挂到设备句柄（后端从 g_injected_fd 取） */
    int tap_rc = tuntap_open(&ctx->eee->device, "n2n0", "static",
                    (char *)ip, (char *)mask, NULL, (int)jmtu, 0);
    NLOG("tuntap_open rc=%d", tap_rc);
    if (tap_rc < 0) {
        edge_term(ctx->eee);
        free(ctx);
        free(conf.encrypt_key);
        goto fail_release;
    }

    /* 注册新 socket 保护回调 */
    n2n_edge_callbacks_t cb;
    memset(&cb, 0, sizeof(cb));
    cb.sock_opened = cb_sock_opened;
    edge_set_callbacks(ctx->eee, &cb);

    /* 建主 UDP socket → 内部触发 cb.sock_opened → Kotlin protect(fd) */
    int sock_rc = supernode_connect(ctx->eee);
    NLOG("supernode_connect rc=%d fd=%d", sock_rc, edge_get_n2n_socket(ctx->eee));

    /* 日志管道：写端交给上游，读端起线程回传 Kotlin */
    if (pipe(g_log_pipe) == 0) {
        g_log_file = fdopen(g_log_pipe[0], "r");
        if (g_log_file != NULL) {
            FILE *log_write = fdopen(g_log_pipe[1], "w");
            if (log_write != NULL) {
                setTraceFile(log_write);
                g_log_running = 1;
                pthread_create(&g_log_thread, NULL, log_reader_thread, NULL);
            }
        }
    }

    /* 保存 JavaVM，供后台线程 attach 回 Kotlin */
    (*env)->GetJavaVM(env, &g_jvm);

    ctx->keep_running_flag = 1;
    ctx->eee->keep_running = &ctx->keep_running_flag;

    int thr_rc = pthread_create(&ctx->thread, NULL, loop_thread, ctx);
    NLOG("loop_thread pthread_create rc=%d", thr_rc);
    if (thr_rc != 0) {
        edge_term(ctx->eee);
        free(ctx);
        free(conf.encrypt_key);
        goto fail_release;
    }
    ctx->started = 1;
    NLOG("engine started, ctx=%p", (void *)ctx);

    free(conf.encrypt_key);

fail_release:
    release_jstr(env, jcommunity, community);
    release_jstr(env, jkey, key);
    release_jstr(env, jip, ip);
    release_jstr(env, jmask, mask);
    release_jstr(env, jsn, sn);
    return (jlong)(intptr_t)ctx;
}

JNIEXPORT void JNICALL
Java_com_zgs7157_n2n_1lan_1android_NativeEngine_nativeSetFd(
        JNIEnv *env, jobject thiz, jlong handle, jint fd) {
    (void)env; (void)thiz; (void)handle;
    android_tuntap_set_fd((int)fd);
}

JNIEXPORT void JNICALL
Java_com_zgs7157_n2n_1lan_1android_NativeEngine_nativeStop(
        JNIEnv *env, jobject thiz, jlong handle) {
    (void)env; (void)thiz;
    if (handle == 0) return;

    engine_ctx_t *ctx = (engine_ctx_t *)(intptr_t)handle;

    /* 停日志线程：半关闭写端让 fgets 收到 EOF；pipe[1] 底层 fd 由
     * edge_term -> closeTraceFile 统一关闭，这里不重复 close。 */
    g_log_running = 0;
    if (g_log_pipe[1] >= 0) { shutdown(g_log_pipe[1], SHUT_WR); }
    if (g_log_thread) {
        pthread_join(g_log_thread, NULL);
        g_log_thread = 0;
    }

    if (ctx->started) {
        ctx->keep_running_flag = 0;
        pthread_join(ctx->thread, NULL);
        ctx->started = 0;
    }
    if (ctx->eee) {
        edge_term(ctx->eee);
        ctx->eee = NULL;
    }
    /* 读端管道：写端已由 edge_term -> closeTraceFile 关闭，这里收掉读端。 */
    if (g_log_file != NULL) { fclose(g_log_file); g_log_file = NULL; }
    if (g_log_pipe[0] >= 0) { close(g_log_pipe[0]); g_log_pipe[0] = -1; }
    free(ctx);

    if (g_callback != NULL) {
        (*env)->DeleteGlobalRef(env, g_callback);
        g_callback = NULL;
    }
}
