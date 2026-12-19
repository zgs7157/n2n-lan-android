/// 内置公共超级节点候选池。
///
/// 与电脑端 `client/n2n_room_manager.py` 的 `BUILTIN_PUBLIC_NODES` 保持一致：
/// 均为社区共享节点，可达性与协议版本以运行时探测 / 握手为准；
/// 用户也可在「备用公共节点」里补充自有节点。
class PublicNodes {
  static const List<String> builtin = [
    'n2n.laiyx.win:10090',
    'nton.eu.org:10090',
    'n2n.lu8.win:10090',
    'n2n.haoren.eu.org:10090',
    'hk1.davisye.cn:7654',
    'n2n.lucktu.com:10088',
  ];

  /// 合并用户备用公共节点与内置候选，去重保序（用户自配优先）。
  static List<String> candidates(List<String> custom) {
    final out = <String>[];
    for (final n in [...custom, ...builtin]) {
      final t = n.trim();
      if (t.isNotEmpty && !out.contains(t)) out.add(t);
    }
    return out;
  }

  /// 挑选兜底节点。
  ///
  /// 阶段 2 先按候选顺序返回第一个；阶段 4 接入真实 UDP 探测后，
  /// 改为探测 DNS 可解析且端口可达的最优先节点。
  static String? pick(List<String> custom) {
    final list = candidates(custom);
    return list.isEmpty ? null : list.first;
  }
}
