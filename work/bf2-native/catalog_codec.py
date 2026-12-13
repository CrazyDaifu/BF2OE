import json,gzip

def expand(value,pool):
    if isinstance(value,dict):
        if set(value)=={'$s'}:
            n=value['$s']
            if type(n) is not int or not 0<=n<len(pool):raise ValueError('invalid catalog reference')
            return pool[n]
        return {k:expand(v,pool) for k,v in value.items()}
    if isinstance(value,list):return [expand(v,pool) for v in value]
    return value

def read_catalog(path):
    value=json.loads(gzip.decompress(path.read_bytes()))
    if 'CompactCatalog' not in value:return value
    if value['CompactCatalog']!=1:raise ValueError('unknown compact catalog version')
    return expand(value['Data'],value['Strings'])

def encode_catalog(catalog):
    pool=[];ids={}
    def pack(v):
        if isinstance(v,str) and len(v)>=64:
            if v not in ids:ids[v]=len(pool);pool.append(v)
            return {'$s':ids[v]}
        if isinstance(v,list):return [pack(x) for x in v]
        if isinstance(v,dict):return {k:pack(x) for k,x in v.items()}
        return v
    data=pack(catalog)
    assert expand(data,pool)==catalog,'catalog must roundtrip without dropping historical data'
    raw=json.dumps({'CompactCatalog':1,'Strings':pool,'Data':data},ensure_ascii=False,separators=(',',':')).encode()
    return gzip.compress(raw,mtime=0)
