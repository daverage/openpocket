"""Private Alpha 14 extraction and conservative instruction/reference index."""
import hashlib
import json
import re
import struct
from collections import deque
from functools import lru_cache
from pathlib import Path

from pi32v2isa import codec, table

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = Path(__file__).resolve().parent
PACKED_SHA = "0e3c20b0078655bc219d7c38e42d7fcaa671bc804325186f47f6fbebdc67057e"
APP_SHA = "599d9537225a36f94a121f8d42e4b1309eb3da642fe0a0f91c47779bdaa56bd5"
FLASH = 0x02000120
RAM = 0x01C00000
LOAD = 0x93AC0
RAM_SIZE = 81480
BSS_SIZE = 114388
BRANCH = re.compile(r"(?:goto\w*|call) \{(\w+)\}")
IMMEDIATE = re.compile(r"r(\d+) = (\d+|0x[\da-fA-F]+)$")
# Alpha 14 case ranges established from unsigned guards and index scaling.
SWITCH_BOUNDS = {0x38B38: (0x38B1C, 46), 0x38D12: (0x38D06, 49),
                 0x390D8: (0x390D0, 45), 0x9BB7C: (0x9BB46, 52),
                 0x9DD88: (0x9DD80, 35), 0x9DF26: (0x9DF20, 38),
                 0x9E374: (0x9E370, 52), 0x9F8D4: (0x9F8D0, 49),
                 0x9FA14: (0x9FA10, 49), 0x9FD38: (0x9FD34, 49),
                 0xA0DCE: (0xA0DCA, 4)}


def decode_image(packed, size, digest):
    if len(packed) != size or hashlib.sha256(packed).hexdigest() != digest:
        raise ValueError("Unexpected encoded image")
    decoded = bytearray()
    for offset in range(0, len(packed), 32):
        state = (0x980F ^ (offset // 4)) & 0xFFFF
        for byte in packed[offset:offset + 32]:
            decoded.append(byte ^ (state % 256))
            state = ((state * 2) ^ (0x1021 * (state >> 15))) % 65536
    bounds = struct.unpack_from("<II", decoded, 0x24)
    if decoded[0x10:0x1D] != b"app_area_head" or sum(bounds) > len(decoded):
        raise ValueError("Unexpected application header")
    start, length = bounds
    return start, bytes(decoded[start:start + length])


def extract():
    packed = (ROOT / "a14rf_bb_app.bin").read_bytes()
    start, app = decode_image(packed, 696320, PACKED_SHA)
    if (start, len(app)) != (0x120, 0xA7928) or hashlib.sha256(app).hexdigest() != APP_SHA:
        raise ValueError("Unexpected decoded application")
    return app


def mapped(offset):
    if offset < LOAD:
        return FLASH + offset
    return RAM + offset - LOAD


class Analyzer:
    def __init__(self, app, load=LOAD, ram_size=RAM_SIZE, bss_size=BSS_SIZE,
                 switch_bounds=None):
        self.app = app
        self.load = load
        self.ram_size = ram_size
        self.bss_size = bss_size
        self.instructions = table.load().insns
        self.entries = {}
        self.records = {}
        self.coverage = {}
        self.stops = set()
        self.switch_bounds = switch_bounds or {}
        self.data = {}

    def switch_targets(self, opcode, offset, base):
        bound = self.switch_bounds.get(offset)
        if bound is None:
            return []
        guard_offset, count = bound
        guard = self.decode(guard_offset)
        if guard is None or not guard[0].id.startswith("bgt.") or f"> {count - 1})" not in codec.format(*guard[:2]):
            raise ValueError(f"Unexpected switch guard at {guard_offset:#x}")
        width = 1 if opcode == "tbb" else 2
        first = offset + 2
        end = first + count * width
        targets = [base + 2 * int.from_bytes(self.app[pos:pos + width], "little")
                   for pos in range(first, end, width)]
        if any(target < base + count * width or self.file_offset(target) is None for target in targets):
            raise ValueError(f"Switch target outside expected code at {offset:#x}")
        self.data[offset] = dict(guard_offset=guard_offset, first=first, end=end,
                                 case_targets=targets)
        return sorted(set(targets))

    def file_offset(self, address):
        if FLASH <= address < FLASH + self.load:
            return address - FLASH
        if RAM <= address < RAM + self.ram_size:
            return self.load + address - RAM
        return None

    @lru_cache(maxsize=65536)
    def candidates(self, word):
        return tuple(i for i in self.instructions
                     if word & (i.mask >> (i.nbits - 16)) == i.value >> (i.nbits - 16))

    @lru_cache(maxsize=None)
    def decode(self, offset):
        end = self.load if offset < self.load else self.load + self.ram_size
        word = int.from_bytes(self.app[offset:offset + 2], "little")
        for insn in self.candidates(word):
            length = insn.nbits // 8
            if offset + length > end:
                continue
            encoded = codec._words(self.app, offset, length // 2)
            if encoded & insn.mask == insn.value:
                return insn, codec.fields_of(insn, self.app, offset), length
        return None

    def traverse(self, roots, follow_calls=True):
        queue = deque((entry, entry, why, None) for entry, why in roots.items())
        while queue:
            address, entry, edge, register_value = queue.popleft()
            offset = self.file_offset(address)
            if offset is None or offset % 2:
                self.stops.add((address, "unmapped or unaligned"))
                continue
            if address == entry:
                self.entries.setdefault(address, set()).add(edge)
            if address in self.records:
                continue
            if offset in self.coverage:
                self.stops.add((address, "overlapping instruction"))
                continue
            decoded = self.decode(offset)
            if decoded is None:
                self.stops.add((address, "decode gap"))
                continue
            insn, fields, length = decoded
            if any(o in self.coverage for o in range(offset, offset + length, 2)):
                self.stops.add((address, "overlapping instruction"))
                continue
            for o in range(offset, offset + length, 2):
                self.coverage[o] = offset
            asm = codec.format(insn, fields)
            next_address = address + length
            match = BRANCH.search(insn.syntax)
            target = None
            edges = []
            if match and insn.fields[match[1]].kind in {"simm", "uimm"}:
                name = match[1]
                target = next_address + codec.value(insn.fields[name], fields[name],
                                                   len(insn.field_bits(name)))
            if insn.id in {"goto.r", "call.r"}:
                if register_value and register_value[0] == fields["x"]:
                    target = register_value[1]
                else:
                    self.stops.add((address, "unresolved indirect transfer"))
            if insn.id in {"tbb", "tbh"}:
                switch_targets = self.switch_targets(insn.id, offset, next_address)
                if not switch_targets:
                    self.stops.add((address, "unresolved jump table"))
                for destination in switch_targets:
                    edges.append(("switch", destination))
                    queue.append((destination, entry, "switch", None))
            if target is not None:
                kind = "call" if asm.startswith("call ") else "branch"
                edges.append((kind, target))
                if kind != "call" or follow_calls:
                    queue.append((target, target if kind == "call" else entry, kind, None))
            terminates = (asm.startswith(("goto", "rts", "rti", "rte", "rtx"))
                          or asm.startswith("{pc") or insn.id in {"trigger", "tbb", "tbh"})
            literal = IMMEDIATE.fullmatch(asm.removesuffix("  #").strip())
            references = []
            value = None
            if literal and insn.id.startswith("li."):
                reg, number = int(literal[1]), int(literal[2], 0)
                value = (reg, number)
                if (self.file_offset(number) is not None
                    or RAM + self.ram_size <= number < RAM + self.ram_size + self.bss_size
                    or 0x01EE0000 <= number < 0x02000000):
                    references.append(number)
            if asm.startswith("reti = ") and insn.id.startswith("li."):
                resume = int(asm.split()[-1], 0)
                if self.file_offset(resume) is not None:
                    references.append(resume)
                    # Only promote the immediate when the next instruction is RTI.
                    following = self.decode(offset + length)
                    if following and following[0].id == "rti":
                        edges.append(("exception return", resume))
                        queue.append((resume, resume, "exception return", None))
            if not terminates:
                edges.append(("fallthrough", next_address))
                queue.append((next_address, entry, "fallthrough", value))
            self.records[address] = dict(offset=offset, address=address, entry=entry,
                                         length=length, opcode=insn.id, assembly=asm,
                                         starts_parallel_pair=insn.id.endswith(".p"),
                                         edges=edges, immediate_references=references)


def main():
    app = extract()
    analyzer = Analyzer(app, switch_bounds=SWITCH_BOUNDS)
    startup = {FLASH: "application entry"}
    analyst_roots = {mapped(o): "analyst seed with function prologue"
                     for o in (0x4B82, 0x6806, 0x3FD9A, 0x99680, 0x996FA,
                               0xA03DA, 0xA0540, 0xA0918, 0xA0964, 0xA0A12)}
    analyst_roots.update({mapped(0x95FDA): "CPU0 task callback at 0x6862",
                          mapped(0x2830A): "CPU1 task callback at 0x686E",
                          mapped(0x9937E): "CPU1 worker passed at 0x28326",
                          mapped(0x97F5E): "I2S interrupt handler passed at 0x6A3C",
                          mapped(0x97A12): "I2S input callback registered at 0x6092",
                          mapped(0x97B82): "I2S output callback registered at 0x60B0"})
    analyzer.traverse(startup)
    startup_reached = set(analyzer.records)
    analyzer.traverse(analyst_roots)
    targets = {mapped(o) for o in (0x606BC, 0x606CB, 0x66293, 0x66299, 0x68560,
                                     0x6806, 0x3FD9A, 0x99680, 0x996FA, 0xA03DA,
                                     0xA0540, 0xA0918, 0xA0964, 0xA0A12,
                                     0x63BE0, 0x95FDA, 0x2830A)}
    pointer_candidates = []
    for offset in range(0, LOAD + RAM_SIZE - 3, 4):
        pointer = struct.unpack_from("<I", app, offset)[0]
        if pointer in targets:
            pointer_candidates.append({"offset": offset, "address": mapped(offset), "value": pointer})
    call_targets = {mapped(o) for o in (0x6806, 0x3FD9A, 0x99680, 0x996FA,
                                        0xA03DA, 0xA0540, 0xA0918, 0xA0964, 0xA0A12)}
    long_call_candidates = []
    for offset in range(0, LOAD + RAM_SIZE - 5, 2):
        opcode, displacement = struct.unpack_from("<Hi", app, offset)
        if opcode != 0xFF80 or displacement & 1:
            continue
        address = mapped(offset)
        target = address + 6 + displacement
        if target in call_targets:
            record = analyzer.records.get(address)
            long_call_candidates.append(dict(offset=offset, address=address, target=target,
                                             traversed=record is not None and
                                             ("call", target) in record["edges"]))
    resolutions = {
        mapped(0x2840C): {"targets": [mapped(0x97A12), mapped(0x97B82)],
                         "registration_offsets": [0x6092, 0x60B0]},
        mapped(0x99222): {"targets": [mapped(0x9937E)],
                         "registration_offsets": [0x28314, 0x28326]},
    }
    issues = []
    for address, reason in sorted(analyzer.stops):
        offset = analyzer.file_offset(address)
        record = analyzer.records.get(address, {})
        issues.append(dict(address=address, offset=offset, reason=reason,
                           opcode=record.get("opcode"), assembly=record.get("assembly"),
                           bytes=app[offset:offset + 6].hex() if offset is not None else None,
                           known_context=resolutions.get(address)))
    data = dict(app_sha256=APP_SHA, startup_reached=len(startup_reached),
                functions={hex(k): sorted(v) for k, v in sorted(analyzer.entries.items())},
                instructions=sorted(analyzer.records.values(), key=lambda r: r["offset"]),
                stops=sorted(analyzer.stops), issues=issues, jump_tables=analyzer.data,
                aligned_pointer_candidates=pointer_candidates,
                long_call_candidates=long_call_candidates)
    (OUTPUT / "alpha14-index.json").write_text(json.dumps(data, indent=2) + "\n")
    print(f"{len(analyzer.records)} instructions, {len(analyzer.entries)} entry candidates,"
          f" {len(analyzer.stops)} traversal stops")


if __name__ == "__main__":
    main()
