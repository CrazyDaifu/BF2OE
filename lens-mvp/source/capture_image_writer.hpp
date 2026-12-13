#pragma once
#include <windows.h>
#include <wincodec.h>
#include <objbase.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Only the explicit F7 CPU writer calls this helper. WIC objects and the file
// stream are created and released on that worker; no game/D3D object is used.
namespace bf2oe_capture_image {
template<class T> struct Ptr {
    T* p=nullptr;~Ptr(){if(p)p->Release();}T** out(){return &p;}
    Ptr()=default;Ptr(const Ptr&)=delete;Ptr& operator=(const Ptr&)=delete;
};
enum class Format { SceneJpeg, ExactPng };
struct Result {HRESULT hr=S_FALSE;const char* stage="not_requested";};

// WIC's filename stream can replace an existing file. Retain CREATE_NEW and a
// strict encoded-size bound by giving it this worker-owned seekable stream.
class FileStream final:public IStream {
    LONG refs_=1;HANDLE file_=INVALID_HANDLE_VALUE;ULONGLONG limit_=0;
    ~FileStream(){if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);}
    static HRESULT last(){return HRESULT_FROM_WIN32(GetLastError());}
public:
    FileStream(HANDLE file,ULONGLONG limit):file_(file),limit_(limit){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid==__uuidof(IUnknown)||iid==__uuidof(ISequentialStream)||iid==__uuidof(IStream)){*out=static_cast<IStream*>(this);AddRef();return S_OK;}return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ULONG(InterlockedIncrement(&refs_));}
    ULONG STDMETHODCALLTYPE Release() override{const LONG refs=InterlockedDecrement(&refs_);if(!refs)delete this;return ULONG(refs);}
    HRESULT STDMETHODCALLTYPE Read(void* data,ULONG bytes,ULONG* read) override {
        if(read)*read=0;if(bytes&&!data)return STG_E_INVALIDPOINTER;DWORD got=0;
        if(!ReadFile(file_,data,bytes,&got,nullptr))return last();if(read)*read=got;return got==bytes?S_OK:S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE Write(const void* data,ULONG bytes,ULONG* written) override {
        if(written)*written=0;if(bytes&&!data)return STG_E_INVALIDPOINTER;LARGE_INTEGER zero{},position{};
        if(!SetFilePointerEx(file_,zero,&position,FILE_CURRENT))return last();
        if(position.QuadPart<0||ULONGLONG(position.QuadPart)>limit_||bytes>limit_-ULONGLONG(position.QuadPart))return STG_E_MEDIUMFULL;
        DWORD count=0;if(!WriteFile(file_,data,bytes,&count,nullptr))return last();if(written)*written=count;return count==bytes?S_OK:STG_E_WRITEFAULT;
    }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER move,DWORD origin,ULARGE_INTEGER* result) override {
        if(origin>STREAM_SEEK_END)return STG_E_INVALIDFUNCTION;LARGE_INTEGER base{},zero{};
        if(origin==STREAM_SEEK_CUR){if(!SetFilePointerEx(file_,zero,&base,FILE_CURRENT))return last();}
        else if(origin==STREAM_SEEK_END){if(!GetFileSizeEx(file_,&base))return last();}
        if((move.QuadPart<0&&move.QuadPart<-base.QuadPart)||(move.QuadPart>=0&&ULONGLONG(move.QuadPart)>limit_-ULONGLONG(base.QuadPart)))return STG_E_INVALIDFUNCTION;
        LARGE_INTEGER target{};target.QuadPart=base.QuadPart+move.QuadPart;
        if(target.QuadPart<0||ULONGLONG(target.QuadPart)>limit_)return STG_E_INVALIDFUNCTION;
        if(!SetFilePointerEx(file_,target,&target,FILE_BEGIN))return last();if(result)result->QuadPart=ULONGLONG(target.QuadPart);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER size) override {
        if(size.QuadPart>limit_)return STG_E_MEDIUMFULL;LARGE_INTEGER zero{},old{},end{};
        if(!SetFilePointerEx(file_,zero,&old,FILE_CURRENT))return last();end.QuadPart=LONGLONG(size.QuadPart);
        if(!SetFilePointerEx(file_,end,nullptr,FILE_BEGIN))return last();const BOOL okay=SetEndOfFile(file_);const HRESULT result=okay?S_OK:last();
        if(!SetFilePointerEx(file_,old,nullptr,FILE_BEGIN))return last();return result;
    }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*,ULARGE_INTEGER,ULARGE_INTEGER*,ULARGE_INTEGER*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override{return FlushFileBuffers(file_)?S_OK:last();}
    HRESULT STDMETHODCALLTYPE Revert() override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override{return STG_E_INVALIDFUNCTION;}
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override{return STG_E_INVALIDFUNCTION;}
    HRESULT STDMETHODCALLTYPE Stat(STATSTG* out,DWORD flags) override {
        if(!out)return STG_E_INVALIDPOINTER;if(flags!=STATFLAG_DEFAULT&&flags!=STATFLAG_NONAME)return STG_E_INVALIDFLAG;
        LARGE_INTEGER size{};if(!GetFileSizeEx(file_,&size))return last();*out={};out->type=STGTY_STREAM;out->cbSize.QuadPart=ULONGLONG(size.QuadPart);out->grfMode=STGM_READWRITE;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Clone(IStream** out) override{if(out)*out=nullptr;return E_NOTIMPL;}
};

class Writer {
    HRESULT apartment_=E_FAIL,ready_=E_FAIL;Ptr<IWICImagingFactory> factory_;
public:
    Writer(){apartment_=CoInitializeEx(nullptr,COINIT_MULTITHREADED);if(SUCCEEDED(apartment_))ready_=CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IWICImagingFactory),reinterpret_cast<void**>(factory_.out()));else ready_=apartment_;}
    ~Writer(){if(factory_.p){factory_.p->Release();factory_.p=nullptr;}if(SUCCEEDED(apartment_))CoUninitialize();}
    Writer(const Writer&)=delete;Writer& operator=(const Writer&)=delete;
    Result write(const std::wstring& path,UINT width,UINT height,const std::vector<std::uint32_t>& argb,Format format){
        Result result;auto step=[&](HRESULT hr,const char* stage){if(FAILED(hr)){result={hr,stage};return false;}return true;};
        if(!width||!height||std::uint64_t(width)*height>4194304u||argb.size()!=size_t(width)*height)return {E_INVALIDARG,"image_invalid_pixels"};
        if(!step(ready_,"image_WIC_initialize"))return result;
        const ULONGLONG limit=ULONGLONG(argb.size())*4u+1024u*1024u;
        HANDLE file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return {HRESULT_FROM_WIN32(GetLastError()),"image_create_new"};
        Ptr<IStream> stream;try{stream.p=new FileStream(file,limit);}catch(...){CloseHandle(file);DeleteFileW(path.c_str());throw;}
        struct Finish {const std::wstring& path;Ptr<IStream>& stream;bool complete=false;~Finish(){if(stream.p){stream.p->Release();stream.p=nullptr;}if(!complete)DeleteFileW(path.c_str());}} finish{path,stream};
        // Release WIC/stream before deleting an incomplete file.
        {
            Ptr<IWICBitmapEncoder> encoder;Ptr<IWICBitmapFrameEncode> frame;Ptr<IPropertyBag2> properties;
            const GUID& container=format==Format::SceneJpeg?GUID_ContainerFormatJpeg:GUID_ContainerFormatPng;
            bool okay=step(factory_.p->CreateEncoder(container,nullptr,encoder.out()),"image_create_encoder")&&
                step(encoder.p->Initialize(stream.p,WICBitmapEncoderNoCache),"image_encoder_initialize")&&
                step(encoder.p->CreateNewFrame(frame.out(),properties.out()),"image_create_frame");
            if(okay&&format==Format::SceneJpeg){PROPBAG2 property{};property.pstrName=const_cast<LPOLESTR>(L"ImageQuality");VARIANT quality{};quality.vt=VT_R4;quality.fltVal=.90f;
                okay=properties.p&&step(properties.p->Write(1,&property,&quality),"image_JPEG_quality");if(!properties.p)result={E_UNEXPECTED,"image_JPEG_properties"};}
            if(okay)okay=step(frame.p->Initialize(properties.p),"image_frame_initialize")&&step(frame.p->SetSize(width,height),"image_size");
            const GUID& wanted=format==Format::SceneJpeg?GUID_WICPixelFormat24bppBGR:GUID_WICPixelFormat32bppBGRA;GUID pixel=wanted;
            if(okay)okay=step(frame.p->SetPixelFormat(&pixel),"image_pixel_format");
            if(okay&&pixel!=wanted){result={WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT,"image_pixel_format_changed"};okay=false;}
            if(okay&&format==Format::SceneJpeg){std::vector<BYTE> row(size_t(width)*3);
                for(UINT y=0;y<height&&okay;++y){const auto* source=reinterpret_cast<const BYTE*>(argb.data()+size_t(y)*width);
                    for(UINT x=0;x<width;++x)memcpy(row.data()+size_t(x)*3,source+size_t(x)*4,3);
                    okay=step(frame.p->WritePixels(1,UINT(row.size()),UINT(row.size()),row.data()),"image_JPEG_pixels");}}
            else if(okay)for(UINT y=0;y<height&&okay;++y){const auto* row=reinterpret_cast<const BYTE*>(argb.data()+size_t(y)*width);
                okay=step(frame.p->WritePixels(1,width*4,width*4,const_cast<BYTE*>(row)),"image_PNG_pixels");}
            if(okay)okay=step(frame.p->Commit(),"image_frame_commit")&&step(encoder.p->Commit(),"image_encoder_commit")&&step(stream.p->Commit(STGC_DEFAULT),"image_file_commit");
            if(okay){result={S_OK,"saved"};finish.complete=true;}
        }
        return result;
    }
};
}
