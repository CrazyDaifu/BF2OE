"""Read-only, commit-checked variant29 main ring reader (no game writes)."""
import struct
HEADER_SIZE=64
EVENTS=0x10000
CAPACITY=32768
SLOT_SIZE=64
UINT32=1<<32

def _read(reader,address,size):
    data=reader.read(address,size)
    if data is None or len(data)!=size:
        raise RuntimeError('ring read failed or allocation no longer present')
    return data

def _counter(reader,allocation,state):
    h=_read(reader,allocation,HEADER_SIZE)
    if h==bytes(HEADER_SIZE):
        state['waiting_header']=True;return None
    if h[:8]!=b'BF2HSP01' or struct.unpack_from('<I',h,20)[0]!=CAPACITY or struct.unpack_from('<I',h,32)[0]!=29:
        raise ValueError('expected variant29 ring identity/capacity')
    phase=struct.unpack_from('<I',h,28)[0]
    if phase==2:
        state['closed']=True;return None
    if phase==0:
        state['waiting_header']=True;return None
    if phase!=1:raise ValueError('unknown native capture phase')
    state['waiting_header']=False
    raw=struct.unpack_from('<I',h,16)[0]
    if raw&1:raise ValueError('counter is not a complete two-slot reservation')
    if 'counter_raw' not in state:
        extended=raw
    else:
        delta=(raw-state['counter_raw'])&(UINT32-1)
        if delta>=UINT32//2:raise ValueError('counter reset or ambiguous uint32 lapse')
        extended=state['counter_extended']+delta
    state['counter_raw']=raw;state['counter_extended']=extended
    return extended

def _resync(state,total):
    oldest=max(1,total-CAPACITY+1)
    if state['next_seq']<oldest:
        lost=oldest-state['next_seq'];state['missed']+=lost;state['logical_missed']+=lost//2
        state['next_seq']=oldest

def drain(reader,allocation,state):
    """Return published logical events; stop at first unpublished/unstable pair.

    state is caller-owned and must be reused for this allocation only. A fresh
    state starts at raw epoch zero; observed uint32 rollover is extended. A full
    counter revolution between polls is unobservable and is not claimed safe.
    No read exceeds4096 bytes; the total ring span never exceeds2MiB.
    """
    state.setdefault('next_seq',1);state.setdefault('missed',0);state.setdefault('logical_missed',0)
    if state['next_seq']%2!=1:raise ValueError('logical cursor must be odd')
    total=_counter(reader,allocation,state)
    if total is None:return []
    _resync(state,total);out=[]
    while state['next_seq']+1<=total:
        seq=state['next_seq'];slot=(seq-1)&(CAPACITY-1)
        pairs=min(32,(total-seq+1)//2,(CAPACITY-slot)//2)
        size=pairs*128;address=allocation+EVENTS+slot*64
        first=_read(reader,address,size);second=_read(reader,address,size)
        now=_counter(reader,allocation,state)
        if now is None:return out
        if seq<max(1,now-CAPACITY+1):
            _resync(state,now);return out
        for j in range(pairs):
            a=first[j*128:(j+1)*128];b=second[j*128:(j+1)*128]
            expected=seq+j*2
            if a!=b:return out
            e=struct.unpack('<32I',a)
            if e[0]!=(expected&(UINT32-1)) or e[16]!=((expected+1)&(UINT32-1)):
                return out
            if any(e[k]!=e[k+16] for k in (1,2,3,4,5,7)):
                raise ValueError('committed logical pair metadata mismatch')
            words=e[8:16]+e[24:32]
            event=dict(index=(expected-1)//2,sequence=e[0],sequence_extended=expected,
                       kind=e[1],tid=e[4],tsc=e[2]|e[3]<<32,aux=e[22],rva=e[7],raw=a)
            event.update((f'w{i}',v) for i,v in enumerate(words));out.append(event)
            state['next_seq']=expected+2
        # Keep the entry snapshot horizon; arrivals wait for the next drain.
        # This bounds one call even if the writer never becomes idle.
        total=min(total,now)
    return out

