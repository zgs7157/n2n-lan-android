import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

import 'core/public_nodes.dart';
import 'core/room_code.dart';
import 'engine/n2n_engine.dart';

void main() => runApp(const N2nLanApp());

class N2nLanApp extends StatelessWidget {
  const N2nLanApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'N2N LAN',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        colorScheme: ColorScheme.fromSeed(seedColor: const Color(0xFF63C74D)),
        useMaterial3: true,
      ),
      home: const HomePage(),
    );
  }
}

class HomePage extends StatefulWidget {
  const HomePage({super.key});

  @override
  State<HomePage> createState() => _HomePageState();
}

class _HomePageState extends State<HomePage> {
  static const int _mtu = 1290;

  final _engine = N2nEngine();
  final _codeCtrl = TextEditingController();
  final _nodeCtrl = TextEditingController();
  final _ipCtrl = TextEditingController();
  final _customNodesCtrl = TextEditingController();

  RoomParams? _params;
  EngineState _state = EngineState.idle;
  String _log = '状态：待连接';
  bool _usedFallback = false;
  bool _ready = false;

  @override
  void initState() {
    super.initState();
    _engine.listen();
    _engine.events.listen(_onEngineEvent);
    _restore();
    _codeCtrl.addListener(_rederive);
  }

  @override
  void dispose() {
    _engine.dispose();
    _codeCtrl.dispose();
    _nodeCtrl.dispose();
    _ipCtrl.dispose();
    _customNodesCtrl.dispose();
    super.dispose();
  }

  Future<void> _restore() async {
    final prefs = await SharedPreferences.getInstance();
    setState(() {
      _codeCtrl.text = prefs.getString('room_code') ?? '';
      _nodeCtrl.text = prefs.getString('supernode') ?? '';
      _customNodesCtrl.text = prefs.getString('custom_nodes') ?? '';
      _ready = true;
    });
    _rederive();
  }

  Future<void> _persist() async {
    if (!_ready) return;
    final prefs = await SharedPreferences.getInstance();
    await prefs.setString('room_code', _codeCtrl.text.trim());
    await prefs.setString('supernode', _nodeCtrl.text.trim());
    await prefs.setString('custom_nodes', _customNodesCtrl.text.trim());
  }

  void _rederive() {
    final p = RoomCode.derive(_codeCtrl.text);
    setState(() {
      _params = p;
      if (p != null && _ipCtrl.text.isEmpty) _ipCtrl.text = '${p.subnet}.2';
    });
    _persist();
  }

  void _randomCode() {
    _codeCtrl.text = RoomCode.generateRandom();
  }

  List<String> get _customNodes => _customNodesCtrl.text
      .split(RegExp('[\n,，;；]'))
      .map((e) => e.trim())
      .where((e) => e.isNotEmpty)
      .toList();

  void _onEngineEvent(EngineEvent e) {
    if (e.logLine != null) {
      setState(() => _log = '${_log.isEmpty ? '' : '$_log\n'}${e.logLine}');
      return;
    }
    setState(() {
      _state = e.state;
      _log = e.message;
    });
    if (e.state == EngineState.connected && _usedFallback) {
      _showFallbackWarning();
    }
  }

  Future<void> _toggle() async {
    if (_state == EngineState.connected || _state == EngineState.connecting) {
      await _engine.stop();
      setState(() {
        _state = EngineState.idle;
        _usedFallback = false;
        _log = '已断开';
      });
      return;
    }

    final p = _params;
    if (p == null) {
      setState(() => _log = '请先输入 8 位房间码');
      return;
    }
    final ip = _ipCtrl.text.trim();
    if (ip.isEmpty) {
      setState(() => _log = '请填写本机虚拟 IP');
      return;
    }

    // 节点：用户自建优先；为空则兜底到内置公共节点池（整池作为候选列表下发）。
    var node = _nodeCtrl.text.trim();
    _usedFallback = false;
    if (node.isEmpty) {
      final pool = PublicNodes.candidates(_customNodes);
      node = pool.join(',');
      _usedFallback = pool.isNotEmpty;
    }
    if (node.isEmpty) {
      setState(() => _log = '未找到可用节点：请填写自建 supernode，或检查网络后重试。');
      return;
    }

    setState(() {
      _state = EngineState.connecting;
      _log = '正在连接 $node …';
    });

    try {
      final authorized = await _engine.prepare();
      if (!authorized) {
        setState(() {
          _state = EngineState.failed;
          _log = '未获得 VPN 授权，无法建立隧道。';
        });
        return;
      }
      await _engine.connect(
        params: p,
        supernode: node,
        localIp: ip,
        mtu: _mtu,
      );
    } on MissingPluginException {
      setState(() {
        _state = EngineState.failed;
        _log = '原生引擎尚未接入（通道无实现）。';
      });
    } catch (e) {
      setState(() {
        _state = EngineState.failed;
        _log = '连接失败：$e';
      });
    }
  }

  /// 兜底切换到公共节点后，提示隐私与延迟风险。
  void _showFallbackWarning() {
    showDialog<void>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('已切换到公共服务器节点'),
        content: const Text(
          '当前通过共享公共 supernode 中转，房间数据经过对方服务器，'
          '所有流量都可能被对方看到，请勿传输隐私文件或其他敏感资料；'
          '此外中转可能使延迟升高。',
        ),
        actions: [
          TextButton(onPressed: () => Navigator.of(ctx).pop(), child: const Text('我知道了')),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final p = _params;
    final busy = _state == EngineState.connected || _state == EngineState.connecting;
    return Scaffold(
      appBar: AppBar(title: const Text('N2N LAN')),
      body: SingleChildScrollView(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            TextField(
              controller: _codeCtrl,
              decoration: const InputDecoration(
                labelText: '房间码（8 位）',
                hintText: '粘贴朋友发来的邀请码',
                border: OutlineInputBorder(),
              ),
            ),
            const SizedBox(height: 8),
            Align(
              alignment: Alignment.centerLeft,
              child: TextButton.icon(
                onPressed: _randomCode,
                icon: const Icon(Icons.shuffle),
                label: const Text('随机生成一个房间码'),
              ),
            ),
            if (p != null) ...[
              const SizedBox(height: 8),
              Card(
                child: Padding(
                  padding: const EdgeInsets.all(12),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      _row('Community', p.community),
                      _row('网段', p.subnet),
                      _row('密钥', p.key),
                      _row('房主 IP', p.hostIp),
                    ],
                  ),
                ),
              ),
            ],
            const SizedBox(height: 16),
            TextField(
              controller: _nodeCtrl,
              decoration: const InputDecoration(
                labelText: 'Supernode 地址（留空则用公共节点兜底）',
                hintText: 'host 或 host:port（自建节点）',
                border: OutlineInputBorder(),
              ),
            ),
            const SizedBox(height: 12),
            TextField(
              controller: _customNodesCtrl,
              maxLines: 2,
              decoration: const InputDecoration(
                labelText: '备用公共节点（每行一个，可选）',
                border: OutlineInputBorder(),
              ),
            ),
            const SizedBox(height: 12),
            TextField(
              controller: _ipCtrl,
              decoration: const InputDecoration(
                labelText: '本机虚拟 IP',
                border: OutlineInputBorder(),
              ),
            ),
            const SizedBox(height: 16),
            FilledButton.icon(
              onPressed: _toggle,
              icon: Icon(busy ? Icons.stop : Icons.link),
              label: Text(busy ? '断开' : '连接房间'),
            ),
            const SizedBox(height: 12),
            Container(
              padding: const EdgeInsets.all(12),
              decoration: BoxDecoration(
                color: Theme.of(context).colorScheme.surfaceContainerHighest,
                borderRadius: BorderRadius.circular(10),
              ),
              child: Text(_log),
            ),
          ],
        ),
      ),
    );
  }

  Widget _row(String k, String v) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 3),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          SizedBox(
            width: 80,
            child: Text(k, style: const TextStyle(fontWeight: FontWeight.w600)),
          ),
          Expanded(child: SelectableText(v)),
        ],
      ),
    );
  }
}
