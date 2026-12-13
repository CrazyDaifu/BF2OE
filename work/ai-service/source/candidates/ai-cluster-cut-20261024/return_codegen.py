"""Cluster owner-only return of one exact, still unadvanced generation."""
KIND, RETURNED, ACCEPTED, DUPLICATE = 3, 2, 0x100, 0x101
TAG, VERSION = 0x31524E43, 1  # CNR1; private mailbox, not a worker result.
HELPER, LIMIT = 0x1400, 0x1800
XYZ, LIMITS, COMMAND, COMMAND_VERSION = 0xD0, 0xE8, 0xF0, 0xF4


def emit(api,c,allocation):
    """BX=current resource, DX=exact GEN, DI=claimed packet; outer PUSHAD."""
    load,store,imm,cmpi,cmp,mset = (api[n] for n in ('load','store','imm','cmpi','cmp','mset'))
    AX,CX,DX,BX,SP,BP,SI,DI=range(8)
    for off,value in ((0xC,1),(0x44,2),(0x4C,0)):
        imm(c,SI,allocation);load(c,AX,SI,off);cmpi(c,AX,value);c.branch('0f85','return_reject')
    for off,value in ((COMMAND,TAG),(COMMAND_VERSION,VERSION),(0xF8,0),(0xFC,0),
                      (0x2C,0),(0x3C,0),(0x38,0),(0x58,0),(0x8C,3),(0xB4,0)):
        load(c,AX,DI,off);cmpi(c,AX,value);c.branch('0f85','return_reject')
    load(c,AX,DI,0x88);cmpi(c,AX,0);c.branch('0f84','return_reject')
    # A duplicate transfers no ownership again, including after native advance.
    load(c,AX,DX,0x1C);cmpi(c,AX,RETURNED);c.branch('0f84','return_duplicate')
    cmpi(c,AX,1);c.branch('0f85','return_reject')
    for off,value in ((0,1),(0x10,0)):
        load(c,AX,BX,off);cmpi(c,AX,value);c.branch('0f85','return_reject')
    for off,packet in ((8,LIMITS),(12,LIMITS+4)):
        load(c,AX,BX,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','return_reject')
    load(c,SI,BX,0x20)
    for off,packet in ((0,0x20),(4,0x1C),(0x48,0x28)):
        load(c,AX,SI,off);load(c,CX,DI,packet);cmp(c,AX,CX);c.branch('0f85','return_reject')
    for index in range(6):
        load(c,AX,SI,8+index*4);load(c,CX,DI,XYZ+index*4);cmp(c,AX,CX);c.branch('0f85','return_reject')
    for pointer,cluster in ((0x40,0x30),(0x44,0x34)):
        load(c,SI,DI,pointer);load(c,AX,SI,20);c.emit('25ffff0000')
        load(c,CX,DI,cluster);cmp(c,AX,CX);c.branch('0f85','return_reject')
    # Preserve OPEN/CLOSED, native raw/result, manager scratch and input fields.
    # Pending sees !=1 and enters the original continuation on this advance.
    mset(c,DX,0x1C,RETURNED);mset(c,DI,0x54,ACCEPTED);c.branch('e9','return_receipt')
    c.label('return_duplicate');mset(c,DI,0x54,DUPLICATE)
    c.label('return_receipt')
    load(c,AX,BX,0);store(c,DI,0xB8,AX)
    load(c,AX,BX,0x44);store(c,DI,0xC0,AX);store(c,DI,0x80,AX)
    mset(c,DI,0,5);c.emit('c3')
    c.label('return_reject');mset(c,DI,0x54,1);mset(c,DI,0,5);c.emit('c3')
