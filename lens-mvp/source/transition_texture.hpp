#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d9.h>
#include <memory>
#include <cstring>
#include "transition_distance.hpp"
namespace bf2oe_transition {
struct Texture {
    IDirect3DTexture9* texture=nullptr;
    Bounds bounds;unsigned width=0,height=0;
    float centerX=0,centerY=0;
    double safeA=1.0;
    const char* reason="distance_texture_ready";
    ~Texture(){if(texture)texture->Release();}
    Texture()=default;Texture(const Texture&)=delete;Texture& operator=(const Texture&)=delete;
    bool permits(float ratio,float cx,float cy) const {return texture&&ratio>=1.f&&ratio<=4.f&&cx==centerX&&cy==centerY&&1.0-1.0/ratio<safeA;}
};
inline std::shared_ptr<Texture> upload(IDirect3DDevice9* device,const Image& image,float cx,float cy,const char*& reason){
    if(!device||!image.valid){reason=image.reason;return {};}
    auto result=std::make_shared<Texture>();result->bounds=image.bounds;result->width=image.width;result->height=image.height;result->centerX=cx;result->centerY=cy;
    result->safeA=mapping_limit(image,cx,cy);
    IDirect3DTexture9* system=nullptr;
    HRESULT hr=device->CreateTexture(image.width,image.height,1,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&system,nullptr);
    if(FAILED(hr)){reason="distance_upload_system_failed";return {};}
    D3DLOCKED_RECT lock{};hr=system->LockRect(0,&lock,nullptr,0);
    if(SUCCEEDED(hr)){
        if(!lock.pBits||lock.Pitch<0||size_t(lock.Pitch)<size_t(image.width)*4)hr=E_INVALIDARG;
        else for(unsigned y=0;y<image.height;++y)std::memcpy(static_cast<char*>(lock.pBits)+size_t(y)*lock.Pitch,image.rgba.data()+size_t(y)*image.width,size_t(image.width)*4);
        const HRESULT unlock=system->UnlockRect(0);if(SUCCEEDED(hr))hr=unlock;
    }
    if(SUCCEEDED(hr))hr=device->CreateTexture(image.width,image.height,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&result->texture,nullptr);
    if(SUCCEEDED(hr))hr=device->UpdateTexture(system,result->texture);
    system->Release();if(FAILED(hr)){reason="distance_texture_upload_failed";return {};}
    reason="distance_final_support_ready";return result;
}
}
