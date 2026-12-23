# Multivania III. Copyright (C) 2026 the Multivania contributors.
# SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY.
# 6502 opcode table (shared by the CV3 tools)

OPS = {}
def add(m, pairs):
    for op, mode in pairs:
        OPS[op] = (m, mode)

R8 = ['imm', 'zp', 'zpx', 'abs', 'absx', 'absy', 'indx', 'indy']
def std(m, base):  # ADC/AND/... share the usual 8-mode layout
    offs = {'indx': 0x01, 'zp': 0x05, 'imm': 0x09, 'abs': 0x0D, 'indy': 0x11, 'zpx': 0x15, 'absy': 0x19, 'absx': 0x1D}
    add(m, [(base + o - 1, md) for md, o in offs.items()])

std('ORA', 0x01); std('AND', 0x21); std('EOR', 0x41); std('ADC', 0x61)
std('LDA', 0xA1); std('CMP', 0xC1); std('SBC', 0xE1)
add('STA', [(0x81, 'indx'), (0x85, 'zp'), (0x8D, 'abs'), (0x91, 'indy'), (0x95, 'zpx'), (0x99, 'absy'), (0x9D, 'absx')])
for m, b in (('ASL', 0x00), ('ROL', 0x20), ('LSR', 0x40), ('ROR', 0x60)):
    add(m, [(b + 0x0A, 'acc'), (b + 0x06, 'zp'), (b + 0x16, 'zpx'), (b + 0x0E, 'abs'), (b + 0x1E, 'absx')])
add('INC', [(0xE6, 'zp'), (0xF6, 'zpx'), (0xEE, 'abs'), (0xFE, 'absx')])
add('DEC', [(0xC6, 'zp'), (0xD6, 'zpx'), (0xCE, 'abs'), (0xDE, 'absx')])
add('LDX', [(0xA2, 'imm'), (0xA6, 'zp'), (0xB6, 'zpy'), (0xAE, 'abs'), (0xBE, 'absy')])
add('LDY', [(0xA0, 'imm'), (0xA4, 'zp'), (0xB4, 'zpx'), (0xAC, 'abs'), (0xBC, 'absx')])
add('STX', [(0x86, 'zp'), (0x96, 'zpy'), (0x8E, 'abs')])
add('STY', [(0x84, 'zp'), (0x94, 'zpx'), (0x8C, 'abs')])
add('CPX', [(0xE0, 'imm'), (0xE4, 'zp'), (0xEC, 'abs')])
add('CPY', [(0xC0, 'imm'), (0xC4, 'zp'), (0xCC, 'abs')])
add('BIT', [(0x24, 'zp'), (0x2C, 'abs')])
for m, op in (('BPL', 0x10), ('BMI', 0x30), ('BVC', 0x50), ('BVS', 0x70), ('BCC', 0x90), ('BCS', 0xB0), ('BNE', 0xD0), ('BEQ', 0xF0)):
    add(m, [(op, 'rel')])
for m, op in (('BRK', 0x00), ('PHP', 0x08), ('CLC', 0x18), ('PLP', 0x28), ('SEC', 0x38), ('RTI', 0x40), ('PHA', 0x48),
              ('CLI', 0x58), ('RTS', 0x60), ('PLA', 0x68), ('SEI', 0x78), ('DEY', 0x88), ('TXA', 0x8A), ('TYA', 0x98),
              ('TXS', 0x9A), ('TAY', 0xA8), ('TAX', 0xAA), ('CLV', 0xB8), ('TSX', 0xBA), ('INY', 0xC8), ('DEX', 0xCA),
              ('CLD', 0xD8), ('INX', 0xE8), ('NOP', 0xEA), ('SED', 0xF8)):
    add(m, [(op, 'imp')])
add('JSR', [(0x20, 'abs')]); add('JMP', [(0x4C, 'abs'), (0x6C, 'ind')])
OFFICIAL = set(OPS)
# unofficial opcodes: only for the interpreter, as harmless NOPs of the right size
for op in (0x1A, 0x3A, 0x5A, 0x7A, 0xDA, 0xFA): OPS[op] = ('NOP', 'imp')
for op in (0x80, 0x82, 0x89, 0xC2, 0xE2): OPS[op] = ('NOP', 'imm')
for op in (0x04, 0x44, 0x64): OPS[op] = ('NOP', 'zp')
for op in (0x14, 0x34, 0x54, 0x74, 0xD4, 0xF4): OPS[op] = ('NOP', 'zpx')
OPS[0x0C] = ('NOP', 'abs')
for op in (0x1C, 0x3C, 0x5C, 0x7C, 0xDC, 0xFC): OPS[op] = ('NOP', 'absx')
OPS[0xEB] = ('SBC', 'imm')

LEN = {'imp': 1, 'acc': 1, 'imm': 2, 'zp': 2, 'zpx': 2, 'zpy': 2, 'rel': 2, 'indx': 2, 'indy': 2,
       'abs': 3, 'absx': 3, 'absy': 3, 'ind': 3}
READ = {'LDA', 'LDX', 'LDY', 'ADC', 'SBC', 'AND', 'ORA', 'EOR', 'CMP', 'CPX', 'CPY', 'BIT', 'NOP'}
STORE = {'STA', 'STX', 'STY'}
RMW = {'ASL', 'LSR', 'ROL', 'ROR', 'INC', 'DEC'}
BRANCH = {'BPL': '!fN', 'BMI': 'fN', 'BVC': '!fV', 'BVS': 'fV', 'BCC': '!fC', 'BCS': 'fC', 'BNE': '!fZ', 'BEQ': 'fZ'}
IMPLIED = {
    'CLC': 'fC=0;', 'SEC': 'fC=1;', 'CLI': 'fI=0;', 'SEI': 'fI=1;', 'CLV': 'fV=0;', 'CLD': 'fD=0;', 'SED': 'fD=1;',
    'TAX': 'X=A; SETNZ(X);', 'TAY': 'Y=A; SETNZ(Y);', 'TXA': 'A=X; SETNZ(A);', 'TYA': 'A=Y; SETNZ(A);',
    'TSX': 'X=S; SETNZ(X);', 'TXS': 'S=X;', 'INX': 'X++; SETNZ(X);', 'INY': 'Y++; SETNZ(Y);',
    'DEX': 'X--; SETNZ(X);', 'DEY': 'Y--; SETNZ(Y);', 'NOP': '', 'PHA': 'PUSH(A);', 'PHP': 'PUSH(GETP(1));',
    'PLA': 'A=POP(); SETNZ(A);', 'PLP': 'SETP(POP());',
}
IMP_CYC = {'PHA': 3, 'PHP': 3, 'PLA': 4, 'PLP': 4}

def cycles(m, mode):
    if m in BRANCH: return 2
    if m == 'BRK': return 7
    if m == 'JSR': return 6
    if m in ('RTS', 'RTI'): return 6
    if m == 'JMP': return 3 if mode == 'abs' else 5
    if mode == 'imp': return IMP_CYC.get(m, 2)
    if mode == 'acc': return 2
    if m in RMW: return {'zp': 5, 'zpx': 6, 'abs': 6, 'absx': 7}[mode]
    if m in STORE: return {'zp': 3, 'zpx': 4, 'zpy': 4, 'abs': 4, 'absx': 5, 'absy': 5, 'indx': 6, 'indy': 6}[mode]
    return {'imm': 2, 'zp': 3, 'zpx': 4, 'zpy': 4, 'abs': 4, 'absx': 4, 'absy': 4, 'indx': 6, 'indy': 5}[mode]

