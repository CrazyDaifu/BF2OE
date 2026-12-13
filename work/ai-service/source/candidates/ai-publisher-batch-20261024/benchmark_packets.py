"""Bounded offline codec cost/size replay over two existing game captures."""
from collections import Counter
import json
from pathlib import Path
import statistics
import struct
import time
from publisher_connection import Codec
import qualification

HERE=Path(__file__).resolve().parent
PROJECT=HERE.parents[2]
SOURCES=[('previous','ai-joint-address-20261023/1792771969098851500'),
         ('latest','ai-joint-batch-20261024/1792773893517712900')]

def load(root):
 result={'local':[],'cluster':[]}
 for round_path in sorted(root.glob('round-*')):
  content=(round_path/'local/PACKETS.bin').read_bytes();stride=16+65536;assert len(content)%stride==0
  result['local'].extend(content[i+16:i+stride] for i in range(0,len(content),stride))
  result['cluster'].extend(p.read_bytes() for p in sorted((round_path/'cluster/formal').glob('packet-*.bin')))
 return result

def percentile(v,fraction):return sorted(v)[min(len(v)-1,int(len(v)*fraction))]

def bench(codec,packets):
 modes=Counter();wire=old=raw=0
 for packet in packets:
  encoded=codec.encode(packet);assert codec.decode(encoded)==packet
  modes[struct.unpack_from('<I',encoded,8)[0]]+=1;wire+=len(encoded);old+=len(packet.rstrip(b'\0'));raw+=len(packet)
 # Timing excludes file IO and roundtrip verification, includes Python ctypes
 # dispatch, output allocation and complete returned bytes object construction.
 codec_samples=[];prefix_samples=[]
 for _ in range(5):
  for packet in packets:
   start=time.perf_counter_ns();codec.encode(packet);codec_samples.append(time.perf_counter_ns()-start)
   start=time.perf_counter_ns();packet.rstrip(b'\0');prefix_samples.append(time.perf_counter_ns()-start)
 return dict(packets=len(packets),raw_bytes=raw,pwb1_prefix_bytes=old,pwb2_encoded_bytes=wire,
             pwb2_fraction_of_pwb1=wire/old,sparse_reduction_vs_pwb1=1-wire/old,modes=dict(modes),
             encode_median_us=statistics.median(codec_samples)/1000,encode_p95_us=percentile(codec_samples,.95)/1000,
             encode_total_per_pass_ms=sum(codec_samples)/5/1e6,prefix_median_us=statistics.median(prefix_samples)/1000,
             prefix_p95_us=percentile(prefix_samples,.95)/1000,
             evidence='offline saved materialized packets, exact decode equality; not IPC latency or FPS')

if __name__=='__main__':
 codec=Codec();report={'identity':qualification.identity(),'sources':[]}
 for label,relative in SOURCES:
  source=PROJECT/'temp/runs'/relative;packets=load(source)
  report['sources'].append(dict(label=label,source=str(source),lanes={lane:bench(codec,values) for lane,values in packets.items()}))
 report['passed']=True;(HERE/'PACKET_BENCHMARK.json').write_text(json.dumps(report,indent=2));print(json.dumps({k:v for k,v in report.items() if k!='identity'},indent=2))
