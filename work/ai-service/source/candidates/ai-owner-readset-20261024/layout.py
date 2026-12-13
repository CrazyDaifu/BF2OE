"""Local slot reserved-area ABI, no game process access."""
ACTUAL,MAX_WORDS,META=0x9000,4096,0xD000
MAGIC,VERSION=0x3153524F,1 # ORS1
FIELDS={name:META+i*4 for i,name in enumerate(('magic','version','word_count','complete','cookie','resource','tid','ready_sequence','owner','manager','tree','check_bytes','fault_code','fault_address','fault_eip','status'))}
DESC=META+0x40
FIRST_BAD,EXPECTED,OBSERVED,CAPTURED,SEH_ACTIVE=META+0x60,META+0x64,META+0x68,META+0x6C,META+0x70
RANGES,RANGE_COUNT=META+0x80,12
ADOPT_HELPER,FAULT_EPILOGUE,SAFE_READ,SEH_HANDLER,RANGE_HELPER=0xD000,0xF400,0xF500,0xF600,0xF800
SEH_FRAME_BYTES=24
assert ACTUAL+MAX_WORDS*4==META
assert RANGES+RANGE_COUNT*8<0x10000
