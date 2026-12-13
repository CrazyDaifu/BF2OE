#pragma once
// Private, scalar-only, bounded successful-selection memory. No engine PRNG.
namespace SelectionHistory {
typedef unsigned int Word;
template<Word Subjects,Word Groups> struct Book {
 struct Entry {Word generation,subject,key,last[Groups];};
 Entry entries[Subjects];Word next,revision;
 void clear(){++revision;if(!revision)++revision;for(Word i=0;i<Subjects;i++)entries[i]=Entry();next=0;}
 // A native connection boundary invalidates only this scalar Player identity.
 // Do not bump the whole-book revision: other Players' pending receives survive.
 void eraseSubject(Word subject){if(subject)for(Word i=0;i<Subjects;i++)if(entries[i].subject==subject)entries[i]=Entry();}
 Entry* find(Word generation,Word subject,Word key,bool create){
  if(!generation||!subject)return 0;
  for(Word i=0;i<Subjects;i++)if(entries[i].generation==generation&&entries[i].subject==subject&&entries[i].key==key)return &entries[i];
  if(!create)return 0;
  Word index=Subjects;
  for(Word i=0;i<Subjects;i++)if(entries[i].generation!=generation){index=i;break;}
  if(index==Subjects){index=next;next=(next+1)%Subjects;}
  entries[index]=Entry();entries[index].generation=generation;entries[index].subject=subject;entries[index].key=key;return &entries[index];
 }
 Word previous(Word generation,Word subject,Word key,Word group){Entry* e=find(generation,subject,key,false);return e&&group<Groups?e->last[group]:0;}
 void commit(Word generation,Word subject,Word key,Word group,Word target){if(!target||group>=Groups)return;Entry* e=find(generation,subject,key,true);if(e)e->last[group]=target;}
};
// Map a uniform index over the eligible subset; a sole candidate may repeat.
static Word eligibleCount(Word count,Word previousIndex){return count>1&&previousIndex<count?count-1:count;}
static Word poolIndex(Word index,Word count,Word previousIndex){return count>1&&previousIndex<count&&index>=previousIndex?index+1:index;}
}
