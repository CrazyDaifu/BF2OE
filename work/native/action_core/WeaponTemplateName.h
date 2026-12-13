#pragma once

// Read the live native template name shared by ordinary profiles and
// registered animation adapters. Each caller still owns its own admission.
static const char* WeaponProfileTemplateName(void* weapon,u32& length){
 length=0;
 void* definition=weapon?field<void*>(weapon,0x14):nullptr;
 if(!definition)return nullptr;
 void* vtable=field<void*>(definition,0);
 if(!vtable||!field<void*>(vtable,0x28))return nullptr;
 using NameGetter=void* (__thiscall*)(void*);
 void* text=method<NameGetter>(definition,0x28)(definition);
 if(!text)return nullptr;
 const u32 size=field<u32>(text,0x14),capacity=field<u32>(text,0x18);
 if(!size||size>95||capacity<size||capacity>4096)return nullptr;
 const char* name=capacity>=16?field<const char*>(text,4):(const char*)text+4;
 if(!name)return nullptr;
 length=size;
 return name;
}
