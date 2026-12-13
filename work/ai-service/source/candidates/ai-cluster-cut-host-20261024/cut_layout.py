"""CUT2 reserved terminal region; successful node storage is unchanged."""
BITMAP, BITMAP_CAPACITY = 0xCAF88, 1024
DESCRIPTOR, WITNESS = 0xCB388, 0xCB408
MAGIC, VERSION = 0x32545543, 2
MAX_NODES, MAX_EDGES = 8192, 65536
DESCRIPTOR_FIELDS = ('magic','version','total_nodes','member_count','edge_count','bitmap_bytes',
                     'cluster_pointer','portal_pointer','portal_count','selector_low16')
WITNESS_FIELDS = ('magic','version','complete','status','cookie','resource','tid','ready_sequence',
    'owner','manager','graph','tree','input_revision','rows_checked','edges_checked','boundary_edges',
    'enabled_pre','enabled_post','fault_code','fault_address','fault_eip','phase','seh_active',
    'bad_cluster','bad_portal','bad_destination','actual_enabled')
STATUSES = {0:'incomplete',1:'complete',2:'enabled_changed',3:'invalid_cut',4:'guarded_read_fault'}

