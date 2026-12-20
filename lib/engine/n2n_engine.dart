import 'dart:async';

import 'package:flutter/services.dart';

import '../core/room_code.dart';

/// 隧道连接状态，与原生侧 TunnelState 对齐。
enum EngineState { idle, connecting, connected, failed, stopped, unknown }

/// 原生侧回传的事件：状态变更或一行日志。
class EngineEvent {
  final EngineState state;
  final String message;
  final String? logLine;

  const EngineEvent.state(this.state, this.message) : logLine = null;
  const EngineEvent.log(this.logLine)
      : state = EngineState.unknown,
        message = '';

  factory EngineEvent.fromMap(Map<dynamic, dynamic> map) {
    if (map['type'] == 'log') {
      return EngineEvent.log(map['line'] as String? ?? '');
    }
    final s = map['state'] as String? ?? '';
    return EngineEvent.state(_parseState(s), map['message'] as String? ?? '');
  }

  static EngineState _parseState(String s) {
    switch (s) {
      case 'CONNECTING':
        return EngineState.connecting;
      case 'CONNECTED':
        return EngineState.connected;
      case 'FAILED':
        return EngineState.failed;
      case 'STOPPED':
        return EngineState.stopped;
      case 'IDLE':
        return EngineState.idle;
      default:
        return EngineState.unknown;
    }
  }
}

/// 原生引擎通道封装。
///
/// 第一阶段打通 MethodChannel（prepare/connect/stop）与 EventChannel（状态/日志）；
/// n2n v3 引擎（VpnService + JNI）在后续阶段接入。
class N2nEngine {
  static const MethodChannel _channel = MethodChannel('n2n_lan/engine');
  static const EventChannel _events = EventChannel('n2n_lan/events');

  StreamSubscription<dynamic>? _sub;
  final _controller = StreamController<EngineEvent>.broadcast();

  /// 订阅原生侧状态 / 日志事件。
  Stream<EngineEvent> get events => _controller.stream;

  /// 开始监听原生事件。
  void listen() {
    _sub?.cancel();
    _sub = _events.receiveBroadcastStream().listen(
      (dynamic e) => _controller.add(EngineEvent.fromMap(e as Map<dynamic, dynamic>)),
      onError: (Object e) => _controller.add(EngineEvent.log('事件通道错误：$e')),
    );
  }

  /// 申请系统 VPN 授权；已授权返回 true。
  Future<bool> prepare() async {
    final res = await _channel.invokeMapMethod<String, dynamic>('prepare');
    return res?['authorized'] == true;
  }

  /// 用派生参数连接房间。
  ///
  /// [params] 房间码派生结果；[supernode] 自建/公共节点地址（host 或 host:port）；
  /// [localIp] 本机虚拟 IP；[mtu] 虚拟网卡 MTU。
  Future<void> connect({
    required RoomParams params,
    required String supernode,
    required String localIp,
    int mtu = 1290,
  }) async {
    await _channel.invokeMethod('connect', {
      'community': params.community,
      'code': params.code,
      'key': params.key,
      'localIp': localIp,
      'subnet': params.subnet,
      'supernode': supernode,
      'mtu': mtu,
    });
  }

  /// 停止当前隧道。
  Future<void> stop() => _channel.invokeMethod('stop');

  void dispose() {
    _sub?.cancel();
    _controller.close();
  }
}
