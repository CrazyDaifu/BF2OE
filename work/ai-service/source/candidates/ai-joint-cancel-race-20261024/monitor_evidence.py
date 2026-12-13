"""Bounded diagnostic samples; never used as an adoption authority."""
from pathlib import Path
import json

class Evidence:
    def __init__(self,root,success_limit=8,error_limit=32):
        self.root=Path(root)/'MONITOR_SAMPLES';self.limits={'success':success_limit,'error':error_limit}
        self.seen={'success':0,'error':0};self.rows=[];self.closed=False
    def record(self,slot,cookie,rid,packet=None,receipt=None,error=None):
        kind='error' if error is not None else 'success';self.seen[kind]+=1
        if self.seen[kind]>self.limits[kind]:return
        if packet is not None and len(packet) not in (65536,0xCC000):raise ValueError('evidence packet size')
        if receipt is not None and len(receipt) not in (1024,65536,0xCC000):raise ValueError('evidence receipt size')
        self.rows.append((dict(kind=kind,slot=slot,cookie=cookie,request_id=rid,error=str(error) if error is not None else None,
            proof_scope='full' if receipt is not None and len(receipt)>1024 else 'compact-receipt-only'),packet,receipt))
    def close(self):
        if self.closed:return
        self.root.mkdir(exist_ok=True)
        records=[]
        for i,(row,packet,receipt) in enumerate(self.rows):
            row=dict(row)
            for name,blob in [('packet',packet),('receipt',receipt)]:
                if blob is not None:
                    file=str(i)+'-'+name+'.bin';(self.root/file).write_bytes(blob);row[name]=file
            records.append(row)
        (self.root/'INDEX.json').write_text(json.dumps(dict(seen=self.seen,limits=self.limits,records=records,
            limitations='First bounded samples only; buffered until orderly finish/abort. Abrupt process termination can lose samples. Compact receipts do not contain full proof/output bytes.'),indent=2))
        self.closed=True
