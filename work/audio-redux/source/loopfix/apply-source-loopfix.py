"""Apply only the two BF2 LoopFix semantic edits to pristine 1.25.2 source."""
from pathlib import Path
import argparse,hashlib
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('source_root',type=Path)
args=parser.parse_args()
path=args.source_root/'al/source.cpp'
data=path.read_bytes()
expected='ED2DABD064399BA3C9D81991763DA451AD3C53CA3C256375EDD9BA8C1047179B'
if hashlib.sha256(data).hexdigest().upper()!=expected:raise RuntimeError('Expected pristine official 1.25.2 al/source.cpp')
text=data.decode('utf-8')
changes=[
 ('    if(source->mLooping)\n        context->throw_error(AL_INVALID_VALUE, "Unqueueing from looping source {}", src);\n',''),
 ('            /* Buffers on a looping source are in a perpetual state of PENDING,\n             * so don\'t report any as PROCESSED.\n             */\n            if(!Source->mLooping && Source->mSourceType == AL_STREAMING\n',
  '            /* BF2 LoopFix: report processed streaming buffers while looping. */\n            if(Source->mSourceType == AL_STREAMING\n'),
]
for old,new in changes:
 if text.count(old)!=1:raise RuntimeError('Source LoopFix preimage mismatch')
 text=text.replace(old,new,1)
path.write_bytes(text.encode('utf-8'))
print('Applied two LoopFix semantic changes. No build or execution was performed.')
