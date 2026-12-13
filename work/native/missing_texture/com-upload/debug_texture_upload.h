#pragma once
#include <windows.h>
#include <d3d9.h>

namespace bf2oe {
struct ImageInfo {
    DWORD width, height, depth, mipLevels, format, resourceType, imageFileFormat;
};
struct PreparedTexture {
    IDirect3DBaseTexture9* base;
    ImageInfo info;
};
// out is a fresh output slot; release an earlier successful result before reuse.
// Failure zeros out. Success transfers exactly one owned BaseTexture9 reference.
HRESULT PrepareDebugTexture(IDirect3DDevice9*, D3DPOOL, PreparedTexture*);
void ReleasePreparedTexture(PreparedTexture*);
}
