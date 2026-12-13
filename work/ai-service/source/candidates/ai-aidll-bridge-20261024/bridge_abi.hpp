#pragma once
#include <cstdint>
#include <cstddef>

// DWORD game addresses. The caller is an x86 native owner and resolves APIs in
// the target process, never forwards a 64-bit host function pointer.
namespace bf2_bridge {
constexpr std::uint32_t ABI_VERSION=2,LOCAL_FORMAL_SIZE=0x490000,CLUSTER_FORMAL_SIZE=0xA70000,MAPPING_OFFSET=0x1000,MAPPING_SIZE=0xA71000;
constexpr std::uint32_t formalSize(std::uint32_t variant){return variant==26?LOCAL_FORMAL_SIZE:variant==30?CLUSTER_FORMAL_SIZE:0;}
constexpr std::uint32_t OWNER_MODULE_OFFSET=0x40,OWNER_CONTROL_RVA_OFFSET=0x44;
constexpr std::uint32_t CREATE_MAPPING=1,CLOSE_MAPPING=2,QUERY_CAPS=3;
constexpr std::uint32_t PENDING=0,SUCCEEDED=1,INVALID_REQUEST=2,WIN32_FAILURE=3,NAME_ALREADY_EXISTS=4,DESCRIPTOR_MISMATCH=5;
#pragma pack(push,4)
struct SharedDescriptor {
 char magic[8];                         // BF2SHM01
 std::uint32_t version,ready,pid,lane,variant,formal_size,target_base,mapping_offset,mapping_size,reserved;
 std::uint64_t creation_ticks,session_nonce;
};
struct Request {
 char magic[8];                         // BF2BRC01
 std::uint32_t version,size,operation,lane,pid,variant;
 std::uint32_t ai_enhancement_enabled;  // CREATE_MAPPING requires exactly 1
 std::uint64_t creation_ticks,session_nonce;
 char mapping_name[156];                // NUL terminated ASCII name
 std::uint32_t create_file_mapping,map_view_of_file,unmap_view_of_file,close_handle,get_last_error;
 std::uint32_t status,win32_error,mapping_handle,mapping_view,target_base,mapping_size,mapping_offset;
};
struct Control {
 char magic[8];                         // BF2BRG01
 std::uint32_t version,size,enhancement_enabled,active_local,active_cluster,local_base,cluster_base,dispatch_count;
 std::uint32_t dispatch[17];            // mutable only while owner freezes all game threads
 std::uint32_t inactive[17];            // relocated native instruction replay addresses
};
#pragma pack(pop)
static_assert(sizeof(SharedDescriptor)==64,"shared descriptor size");
static_assert(offsetof(SharedDescriptor,creation_ticks)==48,"shared descriptor FILETIME");
static_assert(sizeof(Request)==256,"bridge request size");
static_assert(offsetof(Request,create_file_mapping)==208,"API function addresses");
static_assert(offsetof(Request,status)==228,"request status");
static_assert(offsetof(Control,dispatch)==40,"dispatch offset");
static_assert(sizeof(Control)==176,"control table size");
// DWORD WINAPI BF2AIBridgeControl(Request*); explicit cold callback, not DllMain.
}
#if __has_include("bridge_layout.hpp")
#include "bridge_layout.hpp"
#endif
