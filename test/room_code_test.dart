import 'package:flutter_test/flutter_test.dart';
import 'package:n2n_lan_android/core/room_code.dart';

void main() {
  group('RoomCode.derive（对齐电脑端 code_to_params）', () {
    test('样例 J7N3-WD8Y 派生结果与电脑端一致', () {
      final p = RoomCode.derive('J7N3-WD8Y');
      expect(p, isNotNull);
      expect(p!.code, 'J7N3WD8Y');
      expect(p.community, 'room-j7n3-wd8y');
      expect(p.subnet, '10.240.0');
      expect(p.key, 'd3ee528c5ac6b776');
      expect(p.hostIp, '10.240.0.1');
    });

    test('小写、空格、横杠都会被清洗后再派生', () {
      final a = RoomCode.derive('j7n3 wd8y');
      final b = RoomCode.derive('J7N3WD8Y');
      expect(a!.toMap(), b!.toMap());
    });

    test('长度非法返回 null', () {
      expect(RoomCode.derive('J7N3'), isNull);
      expect(RoomCode.derive('J7N3WD8YZ'), isNull);
      expect(RoomCode.derive(''), isNull);
    });

    test('非法字符（0/1/I/O）被剔除后不足 8 位返回 null', () {
      expect(RoomCode.derive('00000000'), isNull);
    });

    test('同一码重复派生结果稳定', () {
      final p1 = RoomCode.derive('ABCD2345');
      final p2 = RoomCode.derive('ABCD2345');
      expect(p1!.toMap(), p2!.toMap());
    });

    test('随机码长度为 8 且字符合法', () {
      final c = RoomCode.generateRandom();
      expect(c.length, 8);
      expect(RoomCode.clean(c), c);
    });
  });
}
