# SPDX-License-Identifier: GPL-3.0-only
"""APT action operand reader used by the offline HUD catalog.

Based on the existing MIT action reader, Copyright (c) 2026 Skate 3 Custom
Engine Layer contributors. Its license is retained in REFERENCE_LICENSE.txt.
GetURL's two aligned pointers are checked against the owned main.apt loader
records (URLs and _level targets, followed by independent next instructions).
"""

def extended_actions(module):
    class ExtendedActions(module.Actions):
        def stream(self, offset, end=None, nesting=0):
            if nesting > 64:
                raise ValueError('APT action nesting exceeds 64')
            r = self.apt
            end = len(r.data) if end is None else end
            r.require(offset, end - offset)
            result = []
            noarg = {4,5,6,7,10,11,12,13,14,15,16,17,18,19,20,21,23,24,28,29,32,33,34,35,36,37,38,39,40,42,43,44,48,51,52,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,88,89,90,91,92,93,94,96,97,98,99,100,102,103,105,112,113,114,115,116,117,118,154,158}
            while offset < end:
                at, op = offset, r.u8(offset)
                offset += 1
                row = {'offset': at, 'opcode': op}
                if op == 0:
                    result.append(row)
                    break
                if op in module.BYTE:
                    row['operand'] = r.u8(offset); offset += 1
                elif op in module.SHORT:
                    row['operand'] = r.u16be(offset); offset += 2
                elif op in (0x77, 0xB4, 0xB7):
                    row['operand'] = r.i32be(offset); offset += 4
                elif op == 0x83:
                    offset = (offset + 3) & ~3
                    r.require(offset, 8)
                    row['url'] = r.cstring(r.u32be(offset))
                    row['target_level'] = r.cstring(r.u32be(offset + 4))
                    row['operand'] = [row['url'], row['target_level']]
                    offset += 8
                elif op in module.WORD | module.STRING | {0x94}:
                    offset = (offset + 3) & ~3
                    value = r.u32be(offset)
                    row['operand'] = r.cstring(value) if op in module.STRING else value
                    if op in (0x99, 0x9D, 0x94, 0xB8):
                        row['target'] = offset + 4 + r.i32be(offset)
                    offset += 4
                elif op in (0x88, 0x96):
                    offset = (offset + 3) & ~3
                    count, pointer = r.u32be(offset), r.u32be(offset + 4)
                    r.require(pointer, count * 4)
                    indices = [r.u32be(pointer + i * 4) for i in range(count)]
                    if any(i >= len(self.constants) for i in indices):
                        raise ValueError(f'CONST index outside table at {at:x}')
                    row['values'] = [self.constants[i] for i in indices]
                    offset += 8
                elif op in (0x8E, 0x9B):
                    offset = (offset + 3) & ~3
                    size = 28 if op == 0x8E else 24
                    r.require(offset, size)
                    row['name'] = r.cstring(r.u32be(offset))
                    count = r.u32be(offset + 4)
                    pointer = r.u32be(offset + (12 if op == 0x8E else 8))
                    length = r.u32be(offset + (16 if op == 0x8E else 12))
                    stride = 8 if op == 0x8E else 4
                    r.require(pointer, count * stride)
                    row['parameters'] = [{'register': r.u32be(pointer + i * 8) if op == 0x8E else 0, 'name': r.cstring(r.u32be(pointer + i * stride + (4 if op == 0x8E else 0)))} for i in range(count)]
                    row['flags'] = r.u32be(offset + 8) if op == 0x8E else 0
                    offset += size
                    row['body'] = self.stream(offset, offset + length, nesting + 1)
                    offset += length
                elif op not in noarg:
                    raise ValueError(f'Unsupported APT opcode {op:02X} at {at:x}; raw bytes retained')
                row['next'] = offset
                if offset > end:
                    raise ValueError(f'APT instruction crosses function boundary at {at:x}')
                result.append(row)
            return result
    return ExtendedActions
