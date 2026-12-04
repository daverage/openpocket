"""Check selected application instruction forms against recorded oracle samples."""

import json

from analyse import APP_SHA, OUTPUT, Analyzer, codec, extract, mapped, table

SITES = (0x0, 0x98, 0x6A26, 0x97A2C, 0x2840C, 0xA040C, 0xA09F8,
         0x38D12, 0x9BB7C, 0x95F2E, 0x95FA4, 0x97E62, 0x974DE)


def main():
    app = extract()
    isa = table.load()
    analyzer = Analyzer(app)
    results = []
    for offset in SITES:
        instruction, fields, width = analyzer.decode(offset)
        reference, ref_fields, ref_width = codec.decode(isa, app, offset)
        assert instruction.id == reference.id and (fields, width) == (ref_fields, ref_width)
        assert codec.encode(instruction, fields) == app[offset:offset + width]
        examples = []
        for example in instruction.examples:
            if not example.origin.startswith("oracle:"):
                continue
            observed, values, length = codec.decode(isa, example.bytes)
            assert observed is reference and length == len(example.bytes)
            assert codec.format(observed, values) == example.text
            examples.append(dict(bytes=example.bytes.hex(), text=example.text, origin=example.origin))
        assert examples
        results.append(dict(offset=offset, address=mapped(offset), instruction=instruction.id,
                            width=width, bytes=app[offset:offset + width].hex(),
                            exact_example_match=any(bytes.fromhex(example["bytes"]) == app[offset:offset + width]
                                                    for example in examples),
                            examples=examples))
    summary = dict(app_sha256=APP_SHA, sites=results)
    (OUTPUT / "oracle-check.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(len(results), "application sites checked,",
          sum(site["exact_example_match"] for site in results), "exact recorded byte matches")


if __name__ == "__main__":
    main()
