"""HLD1 local pending input/owned registration; slot/result ABI is unchanged."""
MAGIC=0x31444C48
ACTIVE,COUNT,MAPS,MAX_MAPS=0x60,0x64,0x68,4
MAP_FIELDS=('tree','cost_object','polygon_count','polygon_array','neighbor_array')
MAP_STRIDE=20
READY_COUNT,SKIP_COUNT,FAULT,FAULT_RESOURCE,FAULT_REASON,PROTOCOL=0xB8,0xBC,0xC0,0xC4,0xC8,0xCC
GEN,GEN_COUNT,GEN_STRIDE=0xB000,64,32
GEN_FIELDS=('resource','tid','ready_sequence','owner','start_pointer','goal_pointer','manager','eligible')
HELD,HELD_STRIDE=0xB800,16
HELD_FIELDS=('ready_sequence','tid','resource','manager')
FAULTS={1:'generation_or_request_identity',2:'unexpected_raw_state',3:'advanced_held_request',
        4:'fxsave_unavailable_while_held',5:'pending_configuration_changed',6:'held_owned_map_changed',
        7:'held_native_limits_changed'}
assert GEN+GEN_COUNT*GEN_STRIDE==HELD
assert HELD+GEN_COUNT*HELD_STRIDE<=0xC000
assert MAPS+MAX_MAPS*MAP_STRIDE==READY_COUNT

# GEN+1C is generation-local ownership/eligibility, never a truthy flag.
GEN_INELIGIBLE,GEN_ELIGIBLE,GEN_NATIVE_RETURNED=0,1,2
