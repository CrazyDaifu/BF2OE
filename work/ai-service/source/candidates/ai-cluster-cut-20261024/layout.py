"""CUT2 slot input/output and fixed private code caves; no process access."""
BITMAP,BITMAP_SIZE,DESC,META=0xCAF88,1024,0xCB388,0xCB408
MAGIC,VERSION=0x32545543,2
MAX_ROWS,MAX_EDGES=8192,65536
INPUT_FIELDS={n:DESC+4*i for i,n in enumerate(('magic','version','node_count','member_count','edge_count','bitmap_bytes','cluster_pointer','portal_pointer','portal_count','selector'))}
FIELDS={n:META+4*i for i,n in enumerate(('magic','version','complete','status','cookie','resource','tid','ready_sequence','owner','manager','graph','tree','input_revision','rows','edges','boundary_edges','enabled_pre','enabled_post','fault_code','fault_address','fault_eip','phase','seh_active','bad_cluster','bad_portal','bad_destination','actual_enabled'))}
HELPER,SAFE_READ,SEH_HANDLER,FAULT_EPILOGUE=0xF000,0x1000,0x1100,0x1300
FINAL_HELPER=0xF900
STATUS={0:'incomplete',1:'complete',2:'enabled_changed',3:'certificate_topology_or_bounds',4:'guarded_read_fault'}
REASON_INVALID,REASON_FAULT=22,23
assert META+128<=0xCC000 and BITMAP+BITMAP_SIZE==DESC
