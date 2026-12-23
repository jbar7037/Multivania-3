# Multivania III. Copyright (C) 2026 the Multivania contributors.
# SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY.
# A disassembler for your ROM (development only): python3 tools/dis.py BANK8K BASE ADDR COUNT, e.g. 31 E000 E00B 20
import sys
sys.path.insert(0,'tools')
from ops6502 import *
d=open('rom/cv3.nes','rb').read()[16:16+0x40000]
def B(b): return d[b*0x2000:(b+1)*0x2000]
def dis(b, base, a, n):
    for _ in range(n):
        o=a-base
        op=B(b)[o]
        if op not in OPS: print('%04X: db %02X'%(a,op)); a+=1; continue
        m,mode=OPS[op]; L=LEN[mode]; ops=[B(b)[o+i] for i in range(1,L)]
        w = ops[0]|ops[1]<<8 if L==3 else (ops[0] if L==2 else None)
        fmt={'imp':'','acc':'A','imm':'#$%02X','zp':'$%02X','zpx':'$%02X,X','zpy':'$%02X,Y','abs':'$%04X','absx':'$%04X,X','absy':'$%04X,Y','ind':'($%04X)','indx':'($%02X,X)','indy':'($%02X),Y','rel':'$%04X'}[mode]
        if mode=='rel': w=(a+2+(ops[0]-256 if ops[0]>127 else ops[0]))&0xFFFF
        print('%04X: %s %s'%(a,m,(fmt%w) if '%' in fmt else fmt)); a+=L
b=int(sys.argv[1]); base=int(sys.argv[2],16); dis(b,base,int(sys.argv[3],16),int(sys.argv[4]))
