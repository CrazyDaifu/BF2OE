#include "bridge_abi.hpp"
#include <intrin.h>

using U=std::uint32_t;using Ptr=void*;using Handle=void*;
using Create=Handle(__stdcall*)(Handle,Ptr,U,U,U,const char*);
using Map=Ptr(__stdcall*)(Handle,U,U,U,std::size_t);
using Unmap=int(__stdcall*)(const void*);
using Close=int(__stdcall*)(Handle);
using Error=U(__stdcall*)();

static bool magic(const char* a,const char* b){for(U i=0;i<8;++i)if(a[i]!=b[i])return false;return true;}
extern "C" __declspec(dllexport) U __stdcall BF2AIBridgeControl(bf2_bridge::Request* r){
 using namespace bf2_bridge;
 if(!r)return INVALID_REQUEST;
 r->status=INVALID_REQUEST;r->win32_error=0;
 if(!magic(r->magic,"BF2BRC01")||r->version!=ABI_VERSION||r->size!=sizeof(Request))return r->status;
 if(r->operation==QUERY_CAPS){r->mapping_size=MAPPING_SIZE;r->mapping_offset=MAPPING_OFFSET;r->status=SUCCEEDED;return r->status;}
 if(r->pid!=__readfsdword(0x20)||!r->creation_ticks||!r->session_nonce||
    (r->lane!=1&&r->lane!=2)||r->variant!=(r->lane==1?26u:30u)||!r->unmap_view_of_file||!r->close_handle||!r->get_last_error)return r->status;
 const auto unmap=reinterpret_cast<Unmap>(r->unmap_view_of_file);const auto close=reinterpret_cast<Close>(r->close_handle);const auto error=reinterpret_cast<Error>(r->get_last_error);
 if(r->operation==CREATE_MAPPING){
  if(r->ai_enhancement_enabled!=1||!r->create_file_mapping||!r->map_view_of_file||r->mapping_handle||r->mapping_view)return r->status;
  bool ended=false;for(U i=0;i<sizeof(r->mapping_name);++i)if(!r->mapping_name[i]){ended=i!=0;break;}if(!ended)return r->status;
  const auto create=reinterpret_cast<Create>(r->create_file_mapping);const auto map=reinterpret_cast<Map>(r->map_view_of_file);
  Handle handle=create(reinterpret_cast<Handle>(~U(0)),nullptr,0x40,0,MAPPING_SIZE,r->mapping_name);
  U last=error();if(!handle){r->status=WIN32_FAILURE;r->win32_error=last;return r->status;}
  if(last==183){close(handle);r->status=NAME_ALREADY_EXISTS;r->win32_error=last;return r->status;}
  auto* view=static_cast<unsigned char*>(map(handle,0xF001F|0x20,0,0,MAPPING_SIZE));
  if(!view){last=error();close(handle);r->status=WIN32_FAILURE;r->win32_error=last;return r->status;}
  auto* d=reinterpret_cast<SharedDescriptor*>(view);
  d->magic[0]='B';d->magic[1]='F';d->magic[2]='2';d->magic[3]='S';d->magic[4]='H';d->magic[5]='M';d->magic[6]='0';d->magic[7]='1';
  d->version=ABI_VERSION;d->ready=0;d->pid=r->pid;d->lane=r->lane;d->variant=r->variant;d->formal_size=formalSize(r->variant);
  d->target_base=reinterpret_cast<U>(view)+MAPPING_OFFSET;d->mapping_offset=MAPPING_OFFSET;d->mapping_size=MAPPING_SIZE;d->reserved=0;
  d->creation_ticks=r->creation_ticks;d->session_nonce=r->session_nonce;
  _InterlockedExchange(reinterpret_cast<volatile long*>(&d->ready),1);
  r->mapping_handle=reinterpret_cast<U>(handle);r->mapping_view=reinterpret_cast<U>(view);r->target_base=d->target_base;r->mapping_size=MAPPING_SIZE;r->mapping_offset=MAPPING_OFFSET;
  r->status=SUCCEEDED;return r->status;
 }
 if(r->operation==CLOSE_MAPPING){
  if(!r->mapping_view||r->mapping_size!=MAPPING_SIZE||r->mapping_offset!=MAPPING_OFFSET||r->target_base!=r->mapping_view+MAPPING_OFFSET)return r->status;
  auto* d=reinterpret_cast<SharedDescriptor*>(r->mapping_view);
  if(!magic(d->magic,"BF2SHM01")||d->version!=ABI_VERSION||d->pid!=r->pid||d->lane!=r->lane||d->variant!=r->variant||d->creation_ticks!=r->creation_ticks||d->session_nonce!=r->session_nonce||d->target_base!=r->target_base){r->status=DESCRIPTOR_MISMATCH;return r->status;}
  _InterlockedExchange(reinterpret_cast<volatile long*>(&d->ready),0);
  // A view holds the section reference after its handle closes. Record each
  // completed step so a failed close/unmap never retries a stale descriptor.
  if(r->mapping_handle){if(!close(reinterpret_cast<Handle>(r->mapping_handle))){r->status=WIN32_FAILURE;r->win32_error=error();return r->status;}r->mapping_handle=0;}
  if(!unmap(d)){r->status=WIN32_FAILURE;r->win32_error=error();return r->status;}
  r->mapping_handle=r->mapping_view=r->target_base=0;r->status=SUCCEEDED;return r->status;
 }
 return r->status;
}
