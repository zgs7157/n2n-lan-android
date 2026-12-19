import 'dart:convert';
import 'dart:math';

import 'package:crypto/crypto.dart';

/// 与电脑端 `client/n2n_room_manager.py` 的 `code_to_params` 保持逐字一致：
/// 同一 8 位房间码在任何设备上算出的 community / 网段 / 密钥都相同。
class RoomParams {
  /// 清理后的 8 位房间码（大写、仅保留合法字符）。
  final String code;

  /// n2n community，形如 `room-j7n3-wd8y`。
  final String community;

  /// 虚拟网段，形如 `10.240.0`（本机 IP 为 `<网段>.x`）。
  final String subnet;

  /// n2n 加密密钥，sha256 前 16 位。
  final String key;

  /// 房主虚拟 IP，`<网段>.1`。
  final String hostIp;

  const RoomParams({
    required this.code,
    required this.community,
    required this.subnet,
    required this.key,
    required this.hostIp,
  });

  Map<String, String> toMap() => {
        'code': code,
        'community': community,
        'subnet': subnet,
        'key': key,
        'hostIp': hostIp,
      };
}

class RoomCode {
  /// 32 字符，去掉易混的 0 / 1 / I / O（与 Python 端 CODE_ALPHABET 一致）。
  static const String alphabet = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ';

  /// 去掉分隔符、空格等并转大写，只留合法字符。
  static String clean(String text) {
    final upper = text.toUpperCase();
    final sb = StringBuffer();
    for (final ch in upper.split('')) {
      if (alphabet.contains(ch)) sb.write(ch);
    }
    return sb.toString();
  }

  /// 由 8 位房间码确定性推导 n2n 参数；长度非法返回 `null`。
  static RoomParams? derive(String input) {
    final code = clean(input);
    if (code.length != 8) return null;

    final h = sha256.convert(utf8.encode('n2n-lan|$code')).toString();
    final community =
        'room-${code.substring(0, 4).toLowerCase()}-${code.substring(4).toLowerCase()}';
    final x = 2 + (int.parse(h.substring(2, 4), radix: 16) % 250);
    final subnet = '10.$x.0';

    return RoomParams(
      code: code,
      community: community,
      subnet: subnet,
      key: h.substring(0, 16),
      hostIp: '$subnet.1',
    );
  }

  /// 生成一个随机 8 位房间码（与 Python 端 gen_short_code 同义）。
  static String generateRandom([Random? random]) {
    final r = random ?? Random.secure();
    return List.generate(8, (_) => alphabet[r.nextInt(alphabet.length)]).join();
  }
}
