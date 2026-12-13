"""Local slot reserved-area ABI, no game process access."""
ACTUAL,MAX_WORDS,META=0x9000,4096,0xD000
MAGIC,VERSION=0x3153524F,1 # ORS1
FIELDS={name:META+i*4 for i,name in enumerate(('magic','version','word_count','complete','cookie','resource','tid','ready_sequence','owner','manager','tree','check_bytes','fault_code','fault_address','fault_eip','status'))}
DESC=META+0x40
FIRST_BAD,EXPECTED,OBSERVED,CAPTURED,SEH_ACTIVE=META+0x60,META+0x64,META+0x68,META+0x6C,META+0x70
RANGES,RANGE_COUNT=META+0x80,12
ADOPT_HELPER,FAULT_EPILOGUE,SAFE_READ,SEH_HANDLER,RANGE_HELPER=0xD000,0xF400,0xF500,0xF600,0xF800
SEH_FRAME_BYTES=24
COST_EXPECTED_CAPACITY=0xD1F0
COST_META,COST_ACTUAL,COST_MAX=0xD200,0xD280,64
COST_MAGIC,COST_VERSION=0x31545343,1 # CST1
COST_FIELDS={name:COST_META+i*4 for i,name in enumerate(('magic','version','count','complete','cookie','resource','tid','ready_sequence','owner','manager','cost_object','begin','end','capacity','captured','fault_code','fault_address','fault_eip','status','bad_index','expected_pointer','actual_pointer','expected_bits','actual_bits','seh_active','phase'))}
COST_FAULT_EPILOGUE,COST_SAFE_READ=0xF480,0xF510
assert ACTUAL+MAX_WORDS*4==META
assert RANGES+RANGE_COUNT*8<0x10000
assert RANGES+RANGE_COUNT*8<COST_EXPECTED_CAPACITY<COST_META
assert COST_META+len(COST_FIELDS)*4<=COST_ACTUAL
assert COST_ACTUAL+COST_MAX*8<0x10000
