package com.zgs7157.n2n_lan_android

import android.content.Intent
import android.net.VpnService
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity(), N2NService.Listener {

    companion object {
        const val CHANNEL = "n2n_lan/engine"
        const val EVENTS = "n2n_lan/events"
        private const val REQ_VPN = 1001
    }

    private var channel: MethodChannel? = null
    private var events: EventChannel.EventSink? = null
    private var prepareResult: MethodChannel.Result? = null

    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)

        channel = MethodChannel(flutterEngine.dartExecutor.binaryMessenger, CHANNEL)
        channel?.setMethodCallHandler { call, result ->
            when (call.method) {
                "prepare" -> prepareVpn(result)
                "connect" -> {
                    val args = call.arguments as? Map<*, *> ?: emptyMap<Any?, Any?>()
                    val intent = Intent(this, N2NService::class.java).apply {
                        action = N2NService.ACTION_CONNECT
                        putExtra(N2NService.EXTRA_CONFIG, HashMap(args))
                    }
                    startService(intent)
                    result.success(mapOf("status" to "started"))
                }
                "stop" -> {
                    val intent = Intent(this, N2NService::class.java).apply {
                        action = N2NService.ACTION_STOP
                    }
                    startService(intent)
                    result.success(mapOf("status" to "stopped"))
                }
                else -> result.notImplemented()
            }
        }

        EventChannel(flutterEngine.dartExecutor.binaryMessenger, EVENTS).apply {
            setStreamHandler(object : EventChannel.StreamHandler {
                override fun onListen(arguments: Any?, sink: EventChannel.EventSink) {
                    events = sink
                    N2NService.onInstanceCreated = { svc -> svc.listener = this@MainActivity }
                    N2NService.instance?.listener = this@MainActivity
                }

                override fun onCancel(arguments: Any?) {
                    events = null
                    N2NService.instance?.listener = null
                }
            })
        }
    }

    /** 调起系统 VPN 授权；已授权直接回 true，否则弹系统框。 */
    private fun prepareVpn(result: MethodChannel.Result) {
        val intent: Intent? = VpnService.prepare(this)
        if (intent == null) {
            result.success(mapOf("authorized" to true))
        } else {
            prepareResult = result
            startActivityForResult(intent, REQ_VPN)
        }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQ_VPN) {
            prepareResult?.success(mapOf("authorized" to (resultCode == RESULT_OK)))
            prepareResult = null
        }
    }

    override fun onState(state: TunnelState, message: String) {
        events?.success(mapOf("type" to "state", "state" to state.name, "message" to message))
    }

    override fun onLog(line: String) {
        events?.success(mapOf("type" to "log", "line" to line))
    }

    override fun onDestroy() {
        channel?.setMethodCallHandler(null)
        super.onDestroy()
    }
}
