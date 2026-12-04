"""Reproduce selected timing, CPU1 and pitch evidence from the two images."""

import hashlib
import json
import struct
from collections import deque
from fractions import Fraction

from analyse import APP_SHA, OUTPUT, Analyzer, codec, extract, mapped
from compare import OLDER_APP_SHA, check_startup


def check_sites(app, sites):
    layout = check_startup(app)
    analyzer = Analyzer(app, layout["load"], layout["size"])
    result = []
    for offset, expected in sites.items():
        insn, fields, width = analyzer.decode(offset)
        assembly = codec.format(insn, fields)
        assert assembly == expected, (hex(offset), assembly, expected)
        result.append(dict(offset=offset, instruction=assembly,
                           encoding=app[offset:offset + width].hex()))
    return result


def reachable(records, start, target):
    queue = deque([start])
    visited = set()
    while queue:
        address = queue.popleft()
        if address == target:
            return True
        if address in visited or address not in records:
            continue
        visited.add(address)
        queue.extend(dest for kind, dest in records[address]["edges"] if kind != "call")
    return False


def main():
    old = (OUTPUT / "alpha13.1" / "decoded-app.bin").read_bytes()
    assert hashlib.sha256(old).hexdigest() == OLDER_APP_SHA
    new = extract()
    old_sites = check_sites(old, {
        0x5B04: "r0 = 1280", 0x5B08: "r1 = 2", 0x5B0A: "[r7+r0<<2] = r1",
        0x5BE6: "[r0+8] = r4", 0x5BE8: "[r0+12] = r4", 0x5BEA: "[r0+16] = r4",
        0x8CE64: "r4 <= insert(r3, p:1, l:31)", 0x8CE74: "if (r1 != r3) {",
        0x8CEA8: "r1 = r5 + 64",
        0x42382: "r0 = 14120", 0x4242A: "r3 = r2 + 1023",
        0x42432: "[r11+40] = r3", 0x42444: "[r11+52] = 0x200",
        0x8FA54: "r0 = 56480", 0x1509A: "if (r6 != -6) goto 60",
        0x6860: "r0 = 29449516", 0x6866: "r2 = 29462828",
    })
    new_sites = check_sites(new, {
        0x6844: "r0 = 1435", 0x6848: "r1 = 2", 0x684A: "[r7+r0<<2] = r1",
        0x6928: "[r0+8] = r5", 0x692A: "[r0+12] = r5", 0x692C: "[r0+16] = r5",
        0x97CCE: "r2 = r2 << 1", 0x97D04: "b[r9+20] = r0", 0x97D62: "r1 = r14 + 64",
        0x97BAC: "r0 = 1331  #", 0x97BE8: "[r9+0] = r5", 0x95F6A: "r1 = r1 * 0x28",
        0x4F396: "r2 = 827077185", 0x99B26: "[r11+32] = r0", 0x9962C: "[r8+36] = r0",
        0x38562: "[r4+48] = r5", 0x38564: "[r4+52] = r6",
        0x8C24: "r0 = 29378158", 0x8C2A: "call 194788",
        0x9942E: "r1 = [r8+48]", 0x99432: "r0 = [r8+52]", 0x99438: "call r1",
        0x1411C: "if (r6 != -6) goto 60",
        0x75C6: "r0 = 29445804", 0x75CC: "r2 = 29459116",
        0x27F10: "r2 = [r4+24]", 0x27F14: "r1 = [r4+20]",
        0x27F16: "call -133542", 0x27DEE: "[r1+r2<<2] = r3",
        0x39560: "r0 = 36512", 0x4431A: "r0 = 9128",
        0x44388: "r3 = r1 + 106", 0x44390: "[r11+40] = r3",
        0x443A2: "[r11+52] = 0x200", 0x440AC: "[r4+0] = 0x2000",
        0x44564: "call -596", 0x40E7A: "r2 = r7 >> 1",
        0x40182: "r0 += r14", 0x4018C: "r3_r2 >>= 16",
    })
    index = json.loads((OUTPUT / "alpha14-index.json").read_text())
    assert index["app_sha256"] == APP_SHA
    records = {record["address"]: record for record in index["instructions"]}
    cases = index["jump_tables"][str(0x9BB7C)]["case_targets"]
    for type_id, call in ((7, 0x9C2D8), (29, 0x9C6B0)):
        owners = [i + 1 for i, entry in enumerate(cases) if reachable(records, entry, mapped(call))]
        assert owners == [type_id], owners
    address, = struct.unpack_from("<I", new, 0x66500 + 29 * 4)
    assert new[address - mapped(0):].startswith(b"pitchpro\0")
    for source, target in ((0x967AC, 0x9F51C), (0xA0184, 0x9DA86), (0x9E4B0, 0x9B926),
                           (0x9C6B0, 0x41114), (0x4116A, 0x40DD4), (0x40ED8, 0x3FD9A),
                           (0x40F94, 0x3FD9A), (0x3FE80, 0xA0964), (0x40508, 0xA0964),
                           (0x99502, 0xA0EE2), (0x998BC, 0xA0EE2)):
        assert ["call", mapped(target)] in records[mapped(source)]["edges"]
    assert struct.unpack_from("<hhh", new, 0x66C2C + 6 * 8) == (0, 2, 0)
    assert new[0x60BAA:].startswith(b"FXT  pp modes=0,2")
    assert reachable(records, cases[44], mapped(0x9CDA4))
    assert ["call", mapped(0x41216)] in records[mapped(0x9CDA4)]["edges"]
    assert ["call", mapped(0x41216)] in records[mapped(0x41078)]["edges"]
    for call in (0x9D38A, 0x9D422):
        assert reachable(records, cases[24], mapped(call))
        assert ["call", mapped(0x54594)] in records[mapped(call)]["edges"]
    assert cases[23] == mapped(0x9C81C)
    assert records[mapped(0x9C81E)]["assembly"] == "{pc, r15-r4} = [sp++]"

    old_layout = check_startup(old)
    new_layout = check_startup(new)
    static_delta = old_layout["bss_end"] - new_layout["bss_end"]
    assert static_delta == 27400
    assert 29462828 - 29449516 == 29459116 - 29445804 == 13312
    old_pitch_bytes = 14120 * 4
    new_pitch_bytes = 9128 * 4
    assert old_pitch_bytes - new_pitch_bytes == 19968

    data = dict(alpha14_sha256=APP_SHA, alpha13_local_sha256=OLDER_APP_SHA,
                alpha13_local_sites=old_sites, alpha14_sites=new_sites,
                service_ms=str(Fraction(64 * 1000, 48000)),
                input_block_ms=str(Fraction(128 * 1000, 48000)),
                priming_services=4, queue_capacity_blocks=4,
                startup_bytes_reduced=static_delta,
                pitch_high=dict(fft_size=1024, hop_size=512, internal_hz=24000,
                                alpha13_local_bytes=old_pitch_bytes,
                                alpha14_bytes=new_pitch_bytes))
    (OUTPUT / "audio-phase-check.json").write_text(json.dumps(data, indent=2) + "\n")
    print("Matched timing, CPU1 callback and pitch dispatch/initialization anchors verified.")


if __name__ == "__main__":
    main()
