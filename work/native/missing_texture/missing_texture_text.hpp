#pragma once
static size_t ByteLength(const char* value){size_t count=0;while(value[count])++count;return count;}
static size_t WideLength(const wchar_t* value){size_t count=0;while(value[count])++count;return count;}
static void BytesCopy(void* destination,const void* source,size_t length){volatile BYTE* out=static_cast<volatile BYTE*>(destination);const BYTE* in=static_cast<const BYTE*>(source);for(size_t i=0;i<length;++i)out[i]=in[i];}
static void BytesZero(void* destination,size_t length){volatile BYTE* out=static_cast<volatile BYTE*>(destination);for(size_t i=0;i<length;++i)out[i]=0;}
static bool BytesEqual(const void* left,const void* right,size_t length){const BYTE* a=static_cast<const BYTE*>(left);const BYTE* b=static_cast<const BYTE*>(right);for(size_t i=0;i<length;++i)if(a[i]!=b[i])return false;return true;}
static wchar_t* LastSlash(wchar_t* value){wchar_t* last=nullptr;while(*value){if(*value==L'\\')last=value;++value;}return last;}
static bool WideStarts(const wchar_t* value,const wchar_t* prefix){while(*prefix)if(*value++!=*prefix++)return false;return true;}
template<size_t N> static int WideCopy(wchar_t (&out)[N],const wchar_t* text){const size_t count=WideLength(text);if(count>=N)return 1;for(size_t i=0;i<=count;++i)out[i]=text[i];return 0;}
template<size_t N> static int WideCat(wchar_t (&out)[N],const wchar_t* text){const size_t used=WideLength(out),count=WideLength(text);if(count>=N-used)return 1;for(size_t i=0;i<=count;++i)out[used+i]=text[i];return 0;}
template<class C> struct TextBuilder {
    C* data;size_t capacity,used;bool good;
    TextBuilder(C* buffer,size_t size):data(buffer),capacity(size),used(0),good(size!=0){if(size)data[0]=0;}
    void Character(C value){if(!good)return;if(used+1>=capacity){good=false;return;}data[used++]=value;data[used]=0;}
    void Append(const C* text){while(*text&&good)Character(*text++);}
    void Decimal(DWORD value){C digits[10];unsigned count=0;do{digits[count++]=static_cast<C>('0'+value%10);value/=10;}while(value);while(count)Character(digits[--count]);}
    void Hex(DWORD value){const char digits[]="0123456789abcdef";for(int shift=28;shift>=0;shift-=4)Character(static_cast<C>(digits[(value>>shift)&15]));}
};
