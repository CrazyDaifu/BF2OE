// Included in main: private PWB2 helper protocol. Each item retains its own
// Operation lock and native publish/recycle validation. This is not a transaction.
if(command=="--publisher-batch"){
 if(argc!=5)throw std::runtime_error("publisher-batch argc");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));PublisherLease lease(pid,ticks,base);
 {Operation operation(pid,ticks,base);allocation(h.h,base);if(word(h.h,base+PIN)!=1)throw std::runtime_error("publisher lifetime is not pinned");}
 if(_setmode(_fileno(stdin),_O_BINARY)==-1||_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("binary pipe mode failed");
 auto sendBatch=[](const std::string& metadata,const Bytes& proof){
  const auto encoded=proof.empty()?Bytes{}:packet_codec::encode(proof.data(),static_cast<uint32_t>(proof.size()));
  const uint32_t lengths[2]={static_cast<uint32_t>(metadata.size()),static_cast<uint32_t>(encoded.size())};
  std::cout.write(reinterpret_cast<const char*>(lengths),sizeof(lengths));std::cout.write(metadata.data(),metadata.size());
  if(!encoded.empty())std::cout.write(reinterpret_cast<const char*>(encoded.data()),encoded.size());
  std::cout.flush();if(!std::cout)throw std::runtime_error("publisher response lost; pin retained");
 };
 sendBatch("{\"ready\":true,\"protocol\":\"PWB2\",\"variant\":"+std::to_string(PUBLISHER_VARIANT)+",\"slots\":8,\"max_batch\":16}",{});
 uint32_t expectedBatch=1;
 for(;;){
  uint32_t size=0;std::cin.read(reinterpret_cast<char*>(&size),4);
  if(std::cin.gcount()!=4)throw std::runtime_error("publisher EOF/truncated batch before DONE; pin retained");
  if(size<36||size>16+16*(20+MAILSIZE+16))throw std::runtime_error("publisher batch frame bounds; pin retained");
  Bytes frame(size);if(!std::cin.read(reinterpret_cast<char*>(frame.data()),size))throw std::runtime_error("publisher batch truncated; pin retained");
  const auto* p=frame.data();const uint32_t batch=packet_codec::u32(p+4),count=packet_codec::u32(p+8);
  if(memcmp(p,"PWB2",4)||batch!=expectedBatch||count<1||count>16||packet_codec::u32(p+12))throw std::runtime_error("publisher batch header identity; pin retained");
  struct Item{uint32_t op,slot,cookie;Bytes packet;};std::vector<Item> items;size_t cursor=16;
  // Decode and validate the complete envelope before executing its first item.
  for(uint32_t index=0;index<count;++index){
   if(cursor+20>size)throw std::runtime_error("publisher item header truncated; pin retained");
   const auto* q=p+cursor;Item item{packet_codec::u32(q+4),packet_codec::u32(q+8),packet_codec::u32(q+12),{}};const uint32_t bytes=packet_codec::u32(q+16);cursor+=20;
   if(packet_codec::u32(q)!=index||bytes>size-cursor)throw std::runtime_error("publisher item identity/extent; pin retained");
   if(item.op==1){item.packet=packet_codec::decode(p+cursor,bytes);}
   else if((item.op!=2&&item.op!=3&&item.op!=4)||bytes)throw std::runtime_error("publisher opcode/packet mismatch; pin retained");
   if((item.op==3||item.op==4)&&(item.slot||item.cookie))throw std::runtime_error("DONE/STOP requires zero slot/cookie; pin retained");
   if(item.op==3&&count!=1)throw std::runtime_error("DONE must be a separate single operation; pin retained");
   cursor+=bytes;items.push_back(std::move(item));
  }
  if(cursor!=size)throw std::runtime_error("publisher batch trailing bytes; pin retained");
  ++expectedBatch;
  for(uint32_t index=0;index<count;++index){
   const auto& item=items[index];const auto opcode=item.op,slot=item.slot,cookie=item.cookie;
   const NativeIo ioBegin=nativeIo;const SharedIo sharedBegin=sharedIo;uint32_t before=UINT32_MAX,after=UINT32_MAX;bool done=false;Bytes proof;std::string opError;
   {
    Operation operation(pid,ticks,base);
    try{
     allocation(h.h,base);if(slot<SLOTCOUNT)before=word(h.h,slotAddress(base,slot));
     if(opcode==1)publish(h.h,base,slot,cookie,item.packet);
     else if(opcode==2)proof=recycle(h.h,base,slot,cookie);
     else if(opcode==3){publisherDone(h.h,base);done=true;}
     else if(opcode==4)put(h.h,base+0x54,1);
    }catch(const std::exception&e){opError=e.what();}
    try{if(slot<SLOTCOUNT)after=word(h.h,slotAddress(base,slot));}catch(...){}
   }
   std::ostringstream response;
   response<<"{\"protocol\":\"PWB2\",\"batch_id\":"<<batch<<",\"index\":"<<index<<",\"count\":"<<count<<",\"ok\":"<<(opError.empty()?"true":"false")<<",\"op\":"<<opcode<<",\"slot\":"<<slot<<",\"cookie\":"<<cookie<<",\"state_before\":";
   if(before==UINT32_MAX)response<<"null";else response<<before;
   response<<",\"state_after\":";if(after==UINT32_MAX)response<<"null";else response<<after;
   response<<",\"state_changed\":";if(before==UINT32_MAX||after==UINT32_MAX)response<<"null";else response<<(before!=after?"true":"false");
   if(!opError.empty())response<<",\"error\":\""<<escaped(opError)<<'"';
   response<<",\"remote_io\":"<<ioJson(ioDelta(ioBegin));
   response<<",\"shared_io\":"<<sharedJson(sharedDelta(sharedBegin));
   if(done)response<<",\"publisher_done\":true";
   response<<"}";sendBatch(response.str(),proof);if(done)return 0;
  }
 }
}
