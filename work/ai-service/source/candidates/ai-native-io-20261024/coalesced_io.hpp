// Per-process counters measure actual attempted Win32 memory operations.
// Failed operations count their requested bytes, never as successful transfers.
struct NativeIo { uint64_t read_calls=0,read_requested_bytes=0,write_calls=0,write_requested_bytes=0; };
static NativeIo nativeIo;
static NativeIo ioDelta(const NativeIo&begin){return {nativeIo.read_calls-begin.read_calls,nativeIo.read_requested_bytes-begin.read_requested_bytes,nativeIo.write_calls-begin.write_calls,nativeIo.write_requested_bytes-begin.write_requested_bytes};}
static std::string ioJson(const NativeIo&v){return "{\"read_calls\":"+std::to_string(v.read_calls)+",\"read_requested_bytes\":"+std::to_string(v.read_requested_bytes)+",\"write_calls\":"+std::to_string(v.write_calls)+",\"write_requested_bytes\":"+std::to_string(v.write_requested_bytes)+"}";}
