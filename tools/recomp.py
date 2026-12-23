#!/usr/bin/env python3
# Multivania. Copyright (C) 2026 the Multivania contributors.
# SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY.
"""Static recompiler: turns the 6502 code in an iNES mapper-5 (MMC5) ROM into C.

Castlevania III uses the MMC5 in PRG mode 2: a switchable 16 KB bank at $8000 ($5115),
a switchable 8 KB bank at $C000 ($5116) and the last 8 KB bank fixed at $E000.
Every reachable instruction becomes a labelled block of C inside one function
per region: each 16 KB bank as seen at $8000, each 8 KB bank as seen at $C000, and the fixed bank. Branches and jumps whose target is known become gotos;
anything indirect (RTS, RTI, JMP (ind), cross-bank calls) goes back through a
dispatcher. Code the analysis never found is run by a generated interpreter,
which is built from the same instruction templates so both agree exactly.

usage: recomp.py ROM OUTDIR [profile.txt ...]
"""
import sys, hashlib, os

# ---------------------------------------------------------------- opcode table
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

READ_BODY = {
    'LDA': 'A=m; SETNZ(A);', 'LDX': 'X=m; SETNZ(X);', 'LDY': 'Y=m; SETNZ(Y);',
    'ADC': 'op_adc(m);', 'SBC': 'op_adc((uint8_t)~m);', 'AND': 'A&=m; SETNZ(A);', 'ORA': 'A|=m; SETNZ(A);',
    'EOR': 'A^=m; SETNZ(A);', 'CMP': 'op_cmp(A,m);', 'CPX': 'op_cmp(X,m);', 'CPY': 'op_cmp(Y,m);',
    'BIT': 'op_bit(m);', 'NOP': '(void)m;',
}
RMW_FN = {'ASL': 'op_asl', 'LSR': 'op_lsr', 'ROL': 'op_rol', 'ROR': 'op_ror', 'INC': 'op_inc', 'DEC': 'op_dec'}
STORE_REG = {'STA': 'A', 'STX': 'X', 'STY': 'Y'}

# ---------------------------------------------------------------- ROM
rom = open(sys.argv[1], 'rb').read()
hdr = rom[:16]
if hdr[:4] != b'NES\x1a':
    sys.exit('recomp.py: %s is not an NES ROM (.nes)' % sys.argv[1])
# The port works with this exact ROM: Castlevania II: Simon's Quest (USA) with Bisqwit's English
# re-translation (+map) applied, in its default build (NTSC, MMC4 chip). Hooks patch specific addresses
# in that code, so any other version is refused. (The 16-byte iNES header isn't hashed: dumping and
# patching tools write it differently.)
KNOWN_ROMS = {
    '23c4dafcc17fa75e8d682931702277659cd59735': "Castlevania III: Dracula's Curse (USA) (MMC5)",
}
_sha = hashlib.sha1(rom[16:16 + hdr[4] * 0x4000 + hdr[5] * 0x2000]).hexdigest()
if _sha not in KNOWN_ROMS:
    sys.exit('recomp.py: this ROM is not the version the port works with.\n'
             '  this file\'s SHA-1 (without the 16-byte header): %s\n'
             '  supported:\n%s\n'
             'See "Getting the ROM" in README.md.' % (_sha, '\n'.join('    %s  %s' % kv for kv in KNOWN_ROMS.items())))
print('ROM: %s' % KNOWN_ROMS[_sha])
mapper = (hdr[6] >> 4) | (hdr[7] & 0xF0)
assert mapper == 5, 'only mapper 5 (MMC5) is supported'
nb = hdr[4]                                   # 16 KB units
PRG = rom[16:16 + nb * 0x4000]
N8 = nb * 2                                   # 8 KB banks
B8 = [PRG[i * 0x2000:(i + 1) * 0x2000] for i in range(N8)]
FIXED = B8[-1]                                # $E000-$FFFF
FIX = 'F'
# regions: 16 KB bank k at $8000 (an int), 8 KB bank n at $C000 ('C%d' % n), the fixed bank ('F')
BANKS = [PRG[i * 0x4000:(i + 1) * 0x4000] for i in range(nb)]
LIVE = [k for k in range(nb - 1) if any(x not in (0, 0xFF) for x in BANKS[k])]
CBANKS = [30, 7]                              # what the game ever maps at $C000 (fixed code at $E2D6/$E2DA)
CREG = ['C%d' % n for n in CBANKS]
def is_c(r): return isinstance(r, str) and r.startswith('C')
def cnum(r): return int(r[1:])

def byte(region, a):
    a &= 0xFFFF
    if a >= 0xE000: return FIXED[a - 0xE000]
    if a >= 0xC000: return B8[cnum(region)][a - 0xC000] if is_c(region) else None
    if a >= 0x8000: return BANKS[region][a - 0x8000] if isinstance(region, int) else None
    return None

def region_of(src_region, a):
    """Which function holds code at address a, reached from src_region."""
    if a >= 0xE000: return FIX
    if a >= 0xC000: return src_region if is_c(src_region) else None
    if a >= 0x8000: return src_region if isinstance(src_region, int) else None
    return None  # RAM, or a switchable slot seen from elsewhere: decided at run time

def decode(region, a):
    op = byte(region, a)
    if op is None or op not in OFFICIAL: return None
    m, mode = OPS[op]
    L = LEN[mode]
    ops = [byte(region, a + i) for i in range(1, L)]
    if any(o is None for o in ops): return None
    return m, mode, L, ops

def target_of(m, mode, a, ops):
    if mode == 'rel':
        off = ops[0] - 256 if ops[0] >= 128 else ops[0]
        return (a + 2 + off) & 0xFFFF
    if m in ('JSR', 'JMP') and mode == 'abs':
        return ops[0] | ops[1] << 8
    return None

def plausible(region, a, n=6):
    for _ in range(n):
        d = decode(region, a)
        if d is None or d[0] == 'BRK': return False
        m, mode, L, ops = d
        if m in ('RTS', 'RTI', 'JMP'): return True
        a += L
        if region_of(region, a) != region and not (region != FIX and a >= 0xE000): return False
    return True

# ---------------------------------------------------------------- discovery
found = {FIX: {}}
for b in LIVE: found[b] = {}
for r in CREG: found[r] = {}
work = []
def seed(region, a, check=False):
    if region is None or a in found[region]: return
    if region_of(region, a) != region: return
    if check and not plausible(region, a): return
    work.append((region, a))

def seed_any(src_region, a, check):
    r = region_of(src_region, a)
    if r is not None:
        seed(r, a, check)
    elif 0x8000 <= a < 0xC000:  # calling into "whatever 16 KB bank is mapped"
        for b in LIVE: seed(b, a, True)
    elif 0xC000 <= a < 0xE000:  # ... or whatever 8 KB bank is at $C000
        for r in CREG: seed(r, a, True)

# C hooks: (region, address) -> (function, can_redirect). A redirecting hook returns
# non-zero after setting pc, and execution continues from that pc.
HOOKS = {
    ('F', 0xF51B): ('coop_before_p1', False),      # player 1's turn is about to run (a stand-in reads no buttons)
    ('F', 0xF5C3): ('coop_before_p1', False),
    ('F', 0xF52B): ('coop_after_p1', False),       # the game has run the player: run the mates the same way
    ('F', 0xF5D3): ('coop_after_p1', False),       # ... (in a room that scrolls up and down)
    ('F', 0xF539): ('coop_after_scroll', False),   # the camera has moved: the others move with the scenery
    ('F', 0xF5DD): ('coop_after_scroll', False),   # ... (up and down, $CB0B)
    (14, 0x8996): ('coop_hook_timer', True),       # the clock's tick: no time limit, as in the first Multivania
    (14, 0x875D): ('coop_hook_scroll_r', True),    # a scroll right: not away from someone at the left edge
    (14, 0x8792): ('coop_hook_scroll_l', True),    # ... or left
    (14, 0x86F7): ('coop_hook_scroll_d', True),    # ... or down (rooms that scroll up and down)
    (14, 0x870D): ('coop_hook_scroll_u', True),    # ... or up
    ('F', 0xE69A): ('coop_hook_room_edge', True),  # the edge of the screen leads out of the room: player 1 only
    (11, 0xB1FB): ('coop_p1_collide', True),       # an enemy against player 1: not against a stand-in
    ('F', 0xFE15): ('coop_enemy_target', False),   # an enemy is about to move: it sees the nearest player
    ('F', 0xFE73): ('coop_enemy_target_done', False),
    ('F', 0xFE7E): ('coop_enemy_target_done', False),
    ('F', 0xE25F): ('coop_sound', True),           # a sound: not a mate's death tune
    ('F', 0xFE86): ('coop_after_entities', False), # the enemies have moved and been checked against him: check them against the mates
    (13, 0x8001): ('coop_sprites_begin', True),    # the sprite list starts
    (13, 0x801B): ('coop_draw_hook', True),        # player 1 is in the sprite list: the mates go right after him
}
vec = lambda o: FIXED[o] | FIXED[o + 1] << 8
for o in (0x1FFA, 0x1FFC, 0x1FFE): seed(FIX, vec(o))
for (r, h) in HOOKS: seed(r, h)

# pointer tables: any little-endian word (or word+1, the RTS trick) that lands on plausible code
for region, data, base in [(FIX, FIXED, 0xE000)] + [(b, BANKS[b], 0x8000) for b in LIVE] + [(r, B8[cnum(r)], 0xC000) for r in CREG]:
    for i in range(len(data) - 1):
        w = data[i] | data[i + 1] << 8
        for c in (w, (w + 1) & 0xFFFF):
            if c >= 0x8000: seed_any(region, c, True)

for pf in sys.argv[3:]:
    for line in open(pf):
        p = line.split()
        if len(p) != 2: continue
        r = p[0] if not p[0].isdigit() else int(p[0])
        a = int(p[1], 16)
        if r == FIX or r in LIVE or r in CREG: seed(r, a)

while work:
    region, a = work.pop()
    if a in found[region]: continue
    d = decode(region, a)
    if d is None: continue
    found[region][a] = d
    m, mode, L, ops = d
    t = target_of(m, mode, a, ops)
    if t is not None: seed_any(region, t, False)
    if m in ('RTS', 'RTI', 'JMP'): continue
    nxt = (a + L) & 0xFFFF
    if m == 'BRK': nxt = (a + 2) & 0xFFFF
    seed_any(region, nxt, False)

# ---------------------------------------------------------------- code generation
def hx(v): return '0x%Xu' % v

class Ctx:
    """How operands and control flow are expressed: constants (recompiled) or run-time (interpreter)."""
    def __init__(self, region=None, a=None, ops=None):
        self.region, self.a, self.ops = region, a, ops
        self.const = region is not None
    def o1(self): return hx(self.ops[0]) if self.const else 'o1'
    def w(self): return hx(self.ops[0] | self.ops[1] << 8) if self.const else 'w'
    def next(self, L): return hx((self.a + L) & 0xFFFF) if self.const else '(uint16_t)(pc+%d)' % L
    def go(self, tgt_expr, tgt_const=None):
        """Continue at tgt. Direct goto when it is compiled code in this same function."""
        if self.const and tgt_const is not None and region_of(self.region, tgt_const) == self.region \
                and tgt_const in found[self.region]:
            return 'goto L%04X;' % tgt_const
        return 'pc=%s; return;' % tgt_expr
    def bank_guard(self, L):
        if self.const and is_c(self.region):
            return 'if(cbank!=%d){pc=%s;return;}' % (cnum(self.region), self.next(L))
        if self.const and self.region != FIX:
            return 'if(bank!=%d){pc=%s;return;}' % (self.region, self.next(L))
        return ''

def const_read(ctx, a):
    if a < 0x2000: return 'ram[%s]' % hx(a & 0x7FF)
    if a >= 0xE000: return hx(FIXED[a - 0xE000])
    if a >= 0xC000: return hx(B8[cnum(ctx.region)][a - 0xC000]) if is_c(ctx.region) else 'prg_c[%s]' % hx(a - 0xC000)
    if a >= 0x8000: return hx(BANKS[ctx.region][a - 0x8000]) if isinstance(ctx.region, int) else 'prg_bank[%s]' % hx(a - 0x8000)
    if 0x6000 <= a < 0x8000: return 'sram[%s]' % hx(a - 0x6000)
    return 'io_read(%s)' % hx(a)

def const_write(ctx, a, v, L):
    if a < 0x2000: return 'ram[%s]=%s;' % (hx(a & 0x7FF), v)
    if 0x6000 <= a < 0x8000: return 'sram[%s]=%s;' % (hx(a - 0x6000), v)
    s = 'io_write(%s,%s);' % (hx(a), v)
    if 0x5113 <= a <= 0x5117: s += ctx.bank_guard(L)
    return s

def ea_code(ctx, mode, need_pen):
    """Returns (setup, ea_expr, kind) kind: 'zp' (ram index), 'const', 'dyn'. pen: page-cross penalty added to cyc."""
    o1 = ctx.o1() if LEN[mode] >= 2 else None
    w = ctx.w() if LEN[mode] == 3 else None
    if mode == 'zp': return '', o1, 'zp'
    if mode == 'zpx': return 'uint8_t ea=(uint8_t)(%s+X);' % o1, 'ea', 'zp'
    if mode == 'zpy': return 'uint8_t ea=(uint8_t)(%s+Y);' % o1, 'ea', 'zp'
    if mode == 'abs':
        if ctx.const: return '', w, 'const'
        return '', 'w', 'dyn'
    if mode in ('absx', 'absy'):
        r = 'X' if mode == 'absx' else 'Y'
        s = 'uint16_t ea=(uint16_t)(%s+%s);' % (w, r)
        if need_pen: s += 'cyc+=((%s&0xFF)+%s)>0xFF;' % (w, r)
        return s, 'ea', 'dyn'
    if mode == 'indx':
        return 'uint8_t zz=(uint8_t)(%s+X); uint16_t ea=(uint16_t)(ram[zz]|(ram[(uint8_t)(zz+1)]<<8));' % o1, 'ea', 'dyn'
    if mode == 'indy':
        s = 'uint16_t bb=(uint16_t)(ram[%s]|(ram[(uint8_t)(%s+1)]<<8)); uint16_t ea=(uint16_t)(bb+Y);' % (o1, o1)
        if need_pen: s += 'cyc+=((bb&0xFF)+Y)>0xFF;'
        return s, 'ea', 'dyn'
    raise ValueError(mode)

def read_expr(ctx, kind, ea):
    if kind == 'zp': return 'ram[%s]' % ea
    if kind == 'const': return const_read(ctx, int(ea.rstrip('u'), 16))
    return 'rd(%s)' % ea

def write_stmt(ctx, kind, ea, v, L):
    if kind == 'zp': return 'ram[%s]=%s;' % (ea, v)
    if kind == 'const': return const_write(ctx, int(ea.rstrip('u'), 16), v, L)
    return 'wr(%s,%s);' % (ea, v) + ctx.bank_guard(L)

def gen(m, mode, ctx):
    """C statements for one instruction, ending in a control transfer."""
    L = LEN[mode]
    c = 'cyc+=%d;' % cycles(m, mode)
    nxt = ctx.next(L)
    nxt_c = (ctx.a + L) & 0xFFFF if ctx.const else None
    if m in READ and mode != 'imp':
        if mode == 'imm':
            body = 'uint8_t m=%s; %s' % (ctx.o1(), READ_BODY[m])
        else:
            setup, ea, kind = ea_code(ctx, mode, True)
            body = '%s uint8_t m=%s; %s' % (setup, read_expr(ctx, kind, ea), READ_BODY[m])
        return c + '{' + body + '}' + ctx.go(nxt, nxt_c)
    if m in STORE:
        setup, ea, kind = ea_code(ctx, mode, False)
        return c + '{' + setup + write_stmt(ctx, kind, ea, STORE_REG[m], L) + '}' + ctx.go(nxt, nxt_c)
    if m in RMW:
        if mode == 'acc':
            return c + 'A=%s(A);' % RMW_FN[m] + ctx.go(nxt, nxt_c)
        setup, ea, kind = ea_code(ctx, mode, False)
        body = '%s uint8_t m=%s; m=%s(m); %s' % (setup, read_expr(ctx, kind, ea), RMW_FN[m],
                                                  write_stmt(ctx, kind, ea, 'm', L))
        return c + '{' + body + '}' + ctx.go(nxt, nxt_c)
    if m in BRANCH:
        if ctx.const:
            t = target_of(m, mode, ctx.a, ctx.ops)
            pen = 1 + (((ctx.a + 2) ^ t) & 0xFF00 != 0)
            return c + 'if(%s){cyc+=%d; %s}' % (BRANCH[m], pen, ctx.go(hx(t), t)) + ctx.go(nxt, nxt_c)
        return c + ('if(%s){int8_t off=(int8_t)o1; uint16_t t=(uint16_t)(pc+2+off); '
                    'cyc+=1+(((pc+2)^t)&0xFF00?1:0); pc=t; return;} pc+=2; return;') % BRANCH[m]
    if m in IMPLIED:
        return c + IMPLIED[m] + ctx.go(nxt, nxt_c)
    if m == 'JMP':
        if mode == 'abs':
            return c + ctx.go(ctx.w(), (ctx.ops[0] | ctx.ops[1] << 8) if ctx.const else None)
        w = ctx.w()
        return c + '{uint16_t ia=%s; pc=(uint16_t)(rd(ia)|(rd((uint16_t)((ia&0xFF00)|((ia+1)&0xFF)))<<8));} return;' % w
    if m == 'JSR':
        ret = hx((ctx.a + 2) & 0xFFFF) if ctx.const else '(uint16_t)(pc+2)'
        return c + '{uint16_t r=%s; PUSH(r>>8); PUSH(r&0xFF);}' % ret + \
            ctx.go(ctx.w(), (ctx.ops[0] | ctx.ops[1] << 8) if ctx.const else None)
    if m == 'RTS':
        return c + '{uint16_t lo=POP(); uint16_t hi=POP(); pc=(uint16_t)(((hi<<8)|lo)+1);} return;'
    if m == 'RTI':
        return c + '{SETP(POP()); uint16_t lo=POP(); uint16_t hi=POP(); pc=(uint16_t)((hi<<8)|lo);} return;'
    if m == 'BRK':
        ret = hx((ctx.a + 2) & 0xFFFF) if ctx.const else '(uint16_t)(pc+2)'
        return c + '{uint16_t r=%s; PUSH(r>>8); PUSH(r&0xFF); PUSH(GETP(1)); fI=1; ' \
                   'pc=(uint16_t)(prg_fixed[0x1FFE]|(prg_fixed[0x1FFF]<<8));} return;' % ret
    raise ValueError(m)

import os
outdir = sys.argv[2]
os.makedirs(outdir, exist_ok=True)
sha = hashlib.sha1(PRG).hexdigest()
files = {}
def open_unit(name):
    lines = ['/* Generated by recomp.py from a ROM with SHA-1 %s. Do not edit. */' % sha, '#include "cpu.h"']
    files[name] = lines
    return lines.append

def emit_bitmap(P, name, addrs, base, size=0x4000):
    bits = bytearray(size // 8)
    for a in addrs:
        o = a - base
        bits[o >> 3] |= 1 << (o & 7)
    P('const uint8_t %s[%d] = {%s};' % (name, len(bits), ','.join(str(x) for x in bits)))

def emit_function(P, name, region):
    addrs = sorted(found[region])
    P('void %s(void) {' % name)
    if region == FIX:
        P('  if (frame_done || pc < 0xE000) return;')
    elif is_c(region):
        P('  if (frame_done || pc < 0xC000 || pc >= 0xE000 || cbank != %d) return;' % cnum(region))
    else:
        P('  if (frame_done || pc < 0x8000 || pc >= 0xC000 || bank != %d) return;' % region)
    P('  switch (pc) {')
    for a in addrs:
        P('  case 0x%04X: goto L%04X;' % (a, a))
    P('  default: return;')
    P('  }')
    for a in addrs:
        m, mode, L, ops = found[region][a]
        code = gen(m, mode, Ctx(region, a, ops))
        key = (region, a)
        hook = ''
        if key in HOOKS:
            fn, redirect = HOOKS[key]
            hook = ('pc=0x%04X; if (%s()) return; ' if redirect else 'pc=0x%04X; %s(); ') % (a, fn)
        P('L%04X: if(cyc>=evt){pc=0x%04X; if(cpu_service()) return;} %s%s' % (a, a, hook, code))
    P('}')

def declare_hooks(P):
    for fn, redirect in sorted(set(HOOKS.values())): P('%s %s(void);' % ('int' if redirect else 'void', fn))
P = open_unit('cv_fixed.c')
declare_hooks(P)
emit_function(P, 'f_fixed', FIX)
emit_bitmap(P, 'map_fixed', found[FIX], 0xE000, 0x2000)
for r in CREG:
    P = open_unit('cv_c%d.c' % cnum(r))
    declare_hooks(P)
    emit_function(P, 'f_c%d' % cnum(r), r)
    emit_bitmap(P, 'map_c%d' % cnum(r), found[r], 0xC000, 0x2000)
for b in LIVE:
    P = open_unit('cv_bank%d.c' % b)
    declare_hooks(P)
    emit_function(P, 'f_bank%d' % b, b)
    emit_bitmap(P, 'map_bank%d' % b, found[b], 0x8000)

P = open_unit('cv_tables.c')
P('const char *recomp_rom_sha1 = "%s";' % sha)
P('/* whole ROM (without its header): %s */' % _sha)
P('typedef void (*region_fn)(void);')
P('void f_fixed(void); extern const uint8_t map_fixed[];')
for b in LIVE: P('void f_bank%d(void); extern const uint8_t map_bank%d[];' % (b, b))
P('const region_fn recomp_bank_fn[%d] = {%s};' % (nb, ','.join('f_bank%d' % b if b in LIVE else '0' for b in range(nb))))
P('const uint8_t *const recomp_bank_map[%d] = {%s};' % (nb, ','.join('map_bank%d' % b if b in LIVE else '0' for b in range(nb))))
for r in CREG: P('void f_c%d(void); extern const uint8_t map_c%d[];' % (cnum(r), cnum(r)))
P('const region_fn recomp_cbank_fn[%d] = {%s};' % (N8, ','.join('f_c%d' % n if 'C%d' % n in CREG else '0' for n in range(N8))))
P('const uint8_t *const recomp_cbank_map[%d] = {%s};' % (N8, ','.join('map_c%d' % n if 'C%d' % n in CREG else '0' for n in range(N8))))
P('const region_fn recomp_fixed_fn = f_fixed;')
P('const uint8_t *const recomp_fixed_map = map_fixed;')
P('const int recomp_nbanks = %d;' % nb)
# the interpreter calls hooks through this table too
for fn, redirect in sorted(set(HOOKS.values())): P('%s %s(void);' % ('int' if redirect else 'void', fn))
P('int recomp_hook(int bank_now, int cbank_now, uint16_t at) {')
P('  switch (at) {')
by_addr = {}
for (r, a), v in HOOKS.items(): by_addr.setdefault(a, []).append((r, v))
for a, lst in sorted(by_addr.items()):
    P('  case 0x%04X:' % a)
    for r, (fn, redirect) in lst:
        cond = 'at >= 0xE000' if r == 'F' else ('at >= 0xC000 && cbank_now == %d' % cnum(r) if is_c(r) else 'at < 0xC000 && bank_now == %d' % r)
        P('    if (%s) { %s }' % (cond, ('return %s();' % fn) if redirect else ('%s(); return 0;' % fn)))
    P('    break;')
P('  }')
P('  return 0;')
P('}')
P('void interp_step(void) {')
P('  uint8_t op = rd(pc); uint8_t o1 = rd((uint16_t)(pc+1)); uint16_t w = (uint16_t)(o1 | (rd((uint16_t)(pc+2))<<8));')
P('  (void)w; (void)o1;')
P('  switch (op) {')
for op in range(256):
    if op in OPS:
        m, mode = OPS[op]
        P('  case 0x%02X: %s' % (op, gen(m, mode, Ctx())))
    else:
        P('  case 0x%02X: cyc+=2; pc++; return; /* illegal opcode: skipped */' % op)
P('  }')
P('}')
for name, lines in files.items():
    open(os.path.join(outdir, name), 'w').write('\n'.join(lines) + '\n')
tot = sum(len(v) for v in found.values())
print('recompiled %d instructions (fixed bank %d; %s; %s)' % (tot, len(found[FIX]),
      ', '.join('$C000 bank %s: %d' % (r[1:], len(found[r])) for r in CREG),
      ', '.join('bank %d: %d' % (b, len(found[b])) for b in LIVE)), file=sys.stderr)
