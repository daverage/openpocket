"""Cross-check representative encodings and compare local Alpha 13.1 against Alpha 14."""
import hashlib
import json
import struct
from collections import deque

from analyse import Analyzer, FLASH, LOAD, OUTPUT, RAM, RAM_SIZE, codec, decode_image, extract

OLDER_PACKED_SHA = "d13c50a25fbd4a45fedcb68b35c6314d610c7f1cd75307229e7e3d0d5a6a763b"
OLDER_APP_SHA = "0a90062a757e936f96a28b841b588be3658af0e03b5c29900a569877a8385b0d"


def signed(value, width):
    return (value ^ (1 << (width - 1))) - (1 << (width - 1))


def check_startup(app):
    # Independent small decoder using the published bit layouts for these forms.
    word, = struct.unpack_from("<H", app)
    assert word & 0xE00C == 0x8004
    displacement = ((word & 3) << 9) | (((word >> 4) & 15) << 5) | ((word >> 8) & 31)
    assert 2 + 2 * signed(displacement, 11) == 0x6A

    def load_immediate(offset):
        opcode, immediate = struct.unpack_from("<HI", app, offset)
        assert opcode & 0xFFF0 in {0xFFC0, 0xFFE0}
        return immediate

    base = load_immediate(0xD4) - 0x04000000 + 0x02000000
    assert base == FLASH
    assert load_immediate(0x92) == RAM
    load = load_immediate(0x98) - base
    size = load_immediate(0x9E)
    assert load_immediate(0x7C) == RAM + size
    assert load + size <= len(app)

    return dict(load=load, size=size, bss_start=load_immediate(0x7C),
                bss_end=load_immediate(0x7C) + load_immediate(0x84))


def check_calls(app):
    for offset, target in ((0x3FE80, 0x01C0CEA4), (0x40508, 0x01C0CEA4),
                           (0xA040C, 0x01C0CEA4), (0xA057A, 0x01C0CEA4),
                           (0x9989C, 0x01C0CF52), (0x99996, 0x01C0CF52)):
        opcode, displacement = struct.unpack_from("<HI", app, offset)
        assert opcode == 0xFF80 and displacement & 1 == 0
        address = FLASH + offset if offset < LOAD else RAM + offset - LOAD
        assert address + 6 + signed(displacement, 32) == target
    word0, word1 = struct.unpack_from("<HH", app, 0xA09F8)
    assert (word0 & 0xFFF8, word1 & 3) == (0xECD0, 1)
    displacement = ((word0 & 7) << 6) | (((word1 >> 8) & 15) << 2) | ((word1 >> 2) & 3)
    assert ((word1 >> 4) & 15, signed(displacement, 9) * 4, word1 >> 12) == (8, 0, 3)


def local_signature(analyzer, root):
    analyzer.traverse({root: "comparison root"}, follow_calls=False)
    todo = deque([root])
    instructions = {}
    while todo:
        address = todo.popleft()
        record = analyzer.records.get(address)
        if record is None or address in instructions:
            continue
        instructions[address] = record
        todo.extend(target for kind, target in record["edges"] if kind != "call")
    return [
        (address - root, record["opcode"], record["length"],
         [(kind, None if kind == "call" else target - root)
          for kind, target in record["edges"]])
        for address, record in sorted(instructions.items())
    ]


def task_roots(app):
    name = app.index(b"#C0tankg_audio\0")
    literal = struct.pack("<I", FLASH + name)
    sites = [i for i in range(2, len(app) - 24, 2)
             if app[i - 2:i + 4] == b"\xC5\xFF" + literal]
    assert len(sites) == 1
    site = sites[0]
    for delta in (6, 20):
        assert app[site + delta - 2:site + delta] == b"\xC0\xFF"
    return [struct.unpack_from("<I", app, site + delta)[0] for delta in (6, 20)]


def iis_configuration(analyzer, points_offset, rate_offset, irq_offset):
    result = {}
    for name, offset, expected in (("points", points_offset, "r0 = 128"),
                                   ("rate", rate_offset, "r2 = 48000")):
        insn, fields, size = analyzer.decode(offset)
        assembly = codec.format(insn, fields)
        assert assembly == expected
        result[name] = dict(value=int(assembly.split()[-1]), offset=offset,
                            runtime_address=FLASH + offset)
        insn, fields, _ = analyzer.decode(offset + size)
        if name == "points":
            assert codec.format(insn, fields) == "h[r1+14] = r0"
    opcode, address = struct.unpack_from("<HI", analyzer.app, irq_offset)
    assert opcode == 0xFFC2
    result["irq"] = dict(offset=analyzer.file_offset(address), runtime_address=address)
    return result


def main():
    packed = (OUTPUT / "alpha13.1" / "bb_ui29_020_app.bin").read_bytes()
    start, older = decode_image(packed, 651264, OLDER_PACKED_SHA)
    assert start == 0x120 and len(older) == 0x9E028
    assert hashlib.sha256(older).hexdigest() == OLDER_APP_SHA
    newer = extract()
    check_calls(newer)
    old_map, new_map = check_startup(older), check_startup(newer)
    assert (new_map["load"], new_map["size"]) == (LOAD, RAM_SIZE)

    # Independently locate the math-register immediates in each RAM image.
    register = struct.pack("<I", 0x01EE0400)
    result = {}
    for label, app, layout in (("13.1-local", older, old_map), ("14", newer, new_map)):
        lo, size = layout["load"], layout["size"]
        matches = [i for i in range(lo, lo + size - 3, 2) if app[i:i + 4] == register]
        assert len(matches) == 3
        roots = [RAM + matches[0] - lo - 0x10, RAM + matches[1] - lo - 0x32,
                 RAM + matches[2] - lo - 0x1C]
        signatures = [local_signature(Analyzer(app, lo, size), root) for root in roots]
        callbacks = task_roots(app)
        analyzer = Analyzer(app, lo, size)
        task_shapes = [local_signature(analyzer, callback) for callback in callbacks]
        iis_offsets = (0x5CBC, 0x5A16, 0x5CC8) if label == "13.1-local" else (0x6A24, 0x6756, 0x6A30)
        iis = iis_configuration(analyzer, *iis_offsets)
        irq_shape = local_signature(Analyzer(app, lo, size), iis["irq"]["runtime_address"])
        result[label] = dict(layout=layout, roots=roots, signatures=signatures,
                             task_callbacks=callbacks, task_signatures=task_shapes,
                             iis=iis, irq_signature=irq_shape)
    matches = [a == b for a, b in zip(result["13.1-local"]["signatures"],
                                     result["14"]["signatures"])]
    (OUTPUT / "version-comparison.json").write_text(json.dumps(result, indent=2) + "\n")
    print("Local control-flow and opcode-shape matches (poll, FFT, vector):", matches)
    print("Task callback shape matches (CPU0, CPU1):",
          [a == b for a, b in zip(result["13.1-local"]["task_signatures"],
                                  result["14"]["task_signatures"])])
    print("I2S IRQ local shape match:", result["13.1-local"]["irq_signature"] == result["14"]["irq_signature"])
    for label, item in result.items():
        print(label, {k: hex(v) for k, v in item["layout"].items()},
              [hex(r) for r in item["roots"]])


if __name__ == "__main__":
    main()
