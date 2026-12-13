#pragma once
namespace InvocationCompletion {
enum {Capacity=4};
struct Stack {u32 ids[Capacity];volatile u32 returned[Capacity];u32 depth,next;};
static u32 Enter(Stack& s){if(s.depth==Capacity)return 0;u32 id=++s.next;if(!id)id=++s.next;s.ids[s.depth]=id;s.returned[s.depth++]=0;return id;}
// Called by the native-return wrapper even when the observation lock is busy.
// An aligned u32 store is atomic on the x86 target; the actual reader of this
// marker runs under the same lock as the rest of adapter state.
static bool Returned(Stack& s,u32 id){if(!id)return false;for(u32 i=0;i<s.depth;++i)if(s.ids[i]==id){s.returned[i]=1;return true;}return false;}
static bool Top(const Stack& s,u32 id){return s.depth&&s.ids[s.depth-1]==id;}
static bool Reapable(const Stack& s,u32 currentId){return s.depth&&s.returned[s.depth-1]&&s.ids[s.depth-1]!=currentId;}
static bool Pop(Stack& s,u32 id){if(!Top(s,id)||!s.returned[s.depth-1])return false;--s.depth;return true;}
}
