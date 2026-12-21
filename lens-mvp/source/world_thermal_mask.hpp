#pragma once
#include "coverage.hpp"
#include "retained_ps_id.hpp"
#include <array>
#include <new>
#include <vector>

// A world draw is identified by the caller while the native queue owns it.
// Here only D3D resources/state are retained, and only until the current view's
// final world-depth boundary. Nothing from one frame authorizes the next.
namespace bf2oe_world_heat {
using coverage::Ref;

struct Result {
    bool restored = true;
    HRESULT hr = S_FALSE;
    const char* stage = "world_heat_no_capture";
    bool ready = false;
};

enum class Source { Soldier, WornGear, Vehicle };

inline bool same_screen_area(const D3DVIEWPORT9& a, const D3DVIEWPORT9& b) noexcept {
    return a.X == b.X && a.Y == b.Y && a.Width == b.Width && a.Height == b.Height;
}

inline bool same_viewport(const D3DVIEWPORT9& a, const D3DVIEWPORT9& b) noexcept {
    return same_screen_area(a, b) && a.MinZ == b.MinZ && a.MaxZ == b.MaxZ;
}

// The cheap constant-output shader is eligible only where the original PS
// writes ordinary clip depth and has no per-pixel discard.
inline bool constant_output_safe(const DWORD* words, size_t count, bool& legacy) noexcept {
    if (!words || count < 2 || count > 262144) return false;
    for (unsigned minor = 1; minor <= 4; ++minor) {
        if (words[0] != D3DPS_VERSION(1, minor)) continue;
        legacy = true;
        return bf2oe_shader_depth::ps1_uses_clip_depth(words, count, minor, false);
    }
    if (!bf2oe_shader_depth::uses_clip_depth(words, count) ||
        (words[0] != D3DPS_VERSION(2, 0) && words[0] != D3DPS_VERSION(3, 0))) return false;
    bool writesColor = false;
    for (size_t at = 1; at < count;) {
        const DWORD token = words[at];
        const DWORD opcode = token & D3DSI_OPCODE_MASK;
        if (opcode == D3DSIO_END) return writesColor;
        if (opcode == D3DSIO_TEXKILL) return false;
        const UINT length = opcode == D3DSIO_COMMENT
            ? (token & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT
            : (token & D3DSI_INSTLENGTH_MASK) >> D3DSI_INSTLENGTH_SHIFT;
        if (opcode != D3DSIO_COMMENT && length != 0) {
            const DWORD destination = words[at + 1];
            writesColor |= (destination & 0x80000000u) &&
                bf2oe_shader_depth::register_type(destination) == D3DSPR_COLOROUT &&
                (destination & D3DSP_REGNUM_MASK) == 0;
        }
        at += size_t(length) + 1;
    }
    return false;
}

class Capture {
    static constexpr unsigned NoDomain = 4;
    static constexpr unsigned MaxPrograms = 8;

    struct Draw {
        coverage::DrawArgs args;
        RECT scissor{};
        DWORD scissorEnabled = FALSE;
        Ref<IDirect3DStateBlock9> state;
        Ref<IDirect3DPixelShader9> shader;
        UINT constant = 0;
        D3DCMPFUNC depthCompare = D3DCMP_EQUAL;
        float heat = 0.f;
    };
    // Only immutable resource facts are reused. Bindings, offsets, stride
    // and frequency are checked on each draw. Release all pins with the view.
    struct Geometry {
        Ref<IDirect3DVertexDeclaration9> declaration;
        Ref<IDirect3DIndexBuffer9> index;
        Ref<IDirect3DVertexBuffer9> vertex0;
        unsigned streams=0;
        UINT size0=0;
        void clear() noexcept {
            declaration.reset();index.reset();vertex0.reset();streams=0;size0=0;
        }
    };
    struct Domain {
        Geometry geometry;
        Ref<IDirect3DSurface9> color, depth;
        D3DVIEWPORT9 viewport{};
        // Keep one native submission order per view. Storage is reused, but
        // clearing it releases every captured D3D reference for this frame.
        std::vector<Draw> draws;
        unsigned lastDraw = 0;
        bool failed = false, allocationLimited = false;
        void clear() noexcept {
            draws.clear();geometry.clear();
            color.reset(); depth.reset(); lastDraw = 0;
            failed = allocationLimited = false;
        }
    };
    struct Program {
        Ref<IDirect3DPixelShader9> original, shader;
        UINT constant = 0;
        bool preserveAlpha = false, legacy = false;
        void clear() noexcept { original.reset(); shader.reset(); constant = 0; preserveAlpha = legacy = false; }
    };
    struct Output {
        Ref<IDirect3DTexture9> texture;
        Ref<IDirect3DSurface9> surface, msaa;
        UINT width = 0, height = 0;
        D3DMULTISAMPLE_TYPE samples = D3DMULTISAMPLE_NONE;
        DWORD quality = 0;
        IDirect3DSurface9* render_surface() const noexcept { return msaa.p ? msaa.p : surface.p; }
        void clear() noexcept { msaa.reset(); surface.reset(); texture.reset(); }
        HRESULT prepare(IDirect3DDevice9* device, const D3DSURFACE_DESC& source) noexcept {
            if (texture.p && width == source.Width && height == source.Height &&
                samples == source.MultiSampleType && quality == source.MultiSampleQuality) return S_OK;
            clear();
            width = source.Width; height = source.Height;
            samples = source.MultiSampleType; quality = source.MultiSampleQuality;
            HRESULT h = device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET,
                D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, texture.out(), nullptr);
            if (SUCCEEDED(h)) h = texture.p->GetSurfaceLevel(0, surface.out());
            if (SUCCEEDED(h) && samples != D3DMULTISAMPLE_NONE)
                h = device->CreateRenderTarget(width, height, D3DFMT_A8R8G8B8, samples, quality,
                                               FALSE, msaa.out(), nullptr);
            if (FAILED(h)) clear();
            return h;
        }
    };

    std::array<Domain, NoDomain> domains_{};
    std::array<Program, MaxPrograms> programs_{};
    unsigned nextProgram_ = 0, drawOrder_ = 0;
    Ref<IDirect3DPixelShader9> constantShader_;
    Output output_;
    Ref<IDirect3DTexture9> neutral_;
    Ref<IDirect3DSurface9> fireColor_, fireDepth_;
    D3DVIEWPORT9 fireViewport_{};
    Ref<IDirect3DSurface9> publishedColor_;
    D3DVIEWPORT9 publishedViewport_{};
    IDirect3DDevice9* device_ = nullptr; // Owning proxy lifetime; no AddRef cycle.
    bool open_ = true;

    void clear_fire() noexcept { fireColor_.reset(); fireDepth_.reset(); }
    bool matches_fire(IDirect3DSurface9* color,IDirect3DSurface9* depth,
                      const D3DVIEWPORT9& viewport) const noexcept {
        return fireColor_.p == color && fireDepth_.p == depth && same_viewport(fireViewport_, viewport);
    }
    bool prepare_output(IDirect3DDevice9* device,IDirect3DSurface9* color,IDirect3DSurface9* depth,
                        const D3DVIEWPORT9& viewport,D3DSURFACE_DESC& colorDesc,Result& result) noexcept {
        auto check = [&](HRESULT h,const char* stage) {
            if (SUCCEEDED(h)) return true;
            result.hr = h; result.stage = stage; return false;
        };
        D3DSURFACE_DESC depthDesc{};
        D3DCAPS9 caps{};
        if (!check(color->GetDesc(&colorDesc), "world_heat_color_desc") ||
            !check(depth->GetDesc(&depthDesc), "world_heat_depth_desc") ||
            !check(device->GetDeviceCaps(&caps), "world_heat_caps")) return false;
        if ((colorDesc.Format != D3DFMT_A8R8G8B8 && colorDesc.Format != D3DFMT_X8R8G8B8) ||
            !colorDesc.Width || !colorDesc.Height || uint64_t(colorDesc.Width) * colorDesc.Height > 4194304u ||
            !viewport.Width || !viewport.Height || uint64_t(viewport.X) + viewport.Width > colorDesc.Width ||
            uint64_t(viewport.Y) + viewport.Height > colorDesc.Height ||
            colorDesc.Width != depthDesc.Width || colorDesc.Height != depthDesc.Height ||
            colorDesc.MultiSampleType != depthDesc.MultiSampleType ||
            colorDesc.MultiSampleQuality != depthDesc.MultiSampleQuality) {
            result.stage = "world_heat_depth_format_or_size"; return false;
        }
        // A private heat target must not modify any of the native MRTs.
        for (UINT slot = 1; slot < caps.NumSimultaneousRTs && slot < 4; ++slot) {
            Ref<IDirect3DSurface9> mrt;
            const HRESULT h = device->GetRenderTarget(slot, mrt.out());
            if (h == D3DERR_NOTFOUND) continue;
            if (!check(h, "world_heat_get_mrt")) return false;
            if (mrt.p) { result.stage = "world_heat_boundary_mrt"; return false; }
        }
        Ref<IDirect3D9> api;
        D3DDEVICE_CREATION_PARAMETERS creation{};
        D3DDISPLAYMODE display{};
        return check(device->GetDirect3D(api.out()), "world_heat_get_api") && api.p &&
            check(device->GetCreationParameters(&creation), "world_heat_get_creation") &&
            check(device->GetDisplayMode(0, &display), "world_heat_display_mode") &&
            check(api.p->CheckDepthStencilMatch(creation.AdapterOrdinal, creation.DeviceType, display.Format,
                D3DFMT_A8R8G8B8, depthDesc.Format), "world_heat_depth_match") &&
            check(output_.prepare(device, colorDesc), "world_heat_output_target");
    }

    void clear_queue() noexcept {
        for (auto& domain : domains_) domain.clear();
        drawOrder_ = 0;
    }
    unsigned retire_oldest_domain() noexcept {
        // Native offscreen passes may finish before the primary view. Give the
        // most recent draw a slot without changing the exact boundary match.
        unsigned oldest = NoDomain;
        for (unsigned i = 0; i < domains_.size(); ++i) {
            if (!domains_[i].color.p) continue;
            if (oldest == NoDomain || domains_[i].lastDraw < domains_[oldest].lastDraw) oldest = i;
        }
        if (oldest != NoDomain) domains_[oldest].clear();
        return oldest;
    }
    unsigned find_domain(IDirect3DSurface9* color, IDirect3DSurface9* depth,
                         const D3DVIEWPORT9& viewport) const noexcept {
        for (unsigned i = 0; i < domains_.size(); ++i) {
            const auto& domain = domains_[i];
            if (domain.color.p == color && domain.depth.p == depth &&
                same_viewport(domain.viewport, viewport)) return i;
        }
        return NoDomain;
    }
    unsigned register_domain(Ref<IDirect3DSurface9>& color, Ref<IDirect3DSurface9>& depth,
                             const D3DVIEWPORT9& viewport,unsigned index) noexcept {
        if (index == NoDomain) {
            for (unsigned i = 0; i < domains_.size(); ++i) if (!domains_[i].color.p) { index = i; break; }
            if (index == NoDomain) index = retire_oldest_domain();
            if (index == NoDomain) return NoDomain;
            auto& domain = domains_[index];
            domain.color.p = color.p; color.p = nullptr;
            domain.depth.p = depth.p; depth.p = nullptr;
            domain.viewport = viewport;
        }
        domains_[index].lastDraw = ++drawOrder_;
        return index;
    }

    struct HeatPass {
        D3DCMPFUNC depthCompare = D3DCMP_EQUAL;
        bool alphaTest = false;
        const char* queuedStage = "world_heat_draw_queued";
    };
    static bool heat_pass(IDirect3DDevice9* device, Source source, HeatPass& pass) noexcept {
        DWORD z = 0, write = 0, function = 0, blend = 0, alpha = 0, color = 0;
        if (FAILED(device->GetRenderState(D3DRS_ZENABLE, &z)) || z!=D3DZB_TRUE ||
            FAILED(device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend)) || blend ||
            FAILED(device->GetRenderState(D3DRS_ZWRITEENABLE, &write)) ||
            FAILED(device->GetRenderState(D3DRS_ZFUNC, &function)) ||
            FAILED(device->GetRenderState(D3DRS_ALPHATESTENABLE, &alpha)) ||
            FAILED(device->GetRenderState(D3DRS_COLORWRITEENABLE, &color))) return false;
        constexpr DWORD rgb = D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE;
        pass.alphaTest = alpha != FALSE;
        const bool ordinaryDepth = function == D3DCMP_LESS || function == D3DCMP_LESSEQUAL;
        const bool writesRgb = (color & rgb) == rgb;
        if (write && ordinaryDepth && writesRgb) return true;
        if (source == Source::Vehicle) return false;
        // Confirmed world skin geometry can split depth and opaque color.
        // Soldier split passes must still match the exact final Z sample.
        const bool worn = source == Source::WornGear;
        if (write && ordinaryDepth && color == 0) {
            pass.queuedStage = worn ? "world_heat_worn_depth_queued" : "world_heat_soldier_depth_queued";
            return true;
        }
        if (!write && writesRgb && (function == D3DCMP_EQUAL || function == D3DCMP_LESSEQUAL)) {
            if (worn) pass.depthCompare = static_cast<D3DCMPFUNC>(function);
            pass.queuedStage = worn ? "world_heat_worn_color_queued" : "world_heat_soldier_final_depth_queued";
            return true;
        }
        return false;
    }

    // A deferred draw cannot trust DISCARD/NOOVERWRITE buffers or stream-frequency
    // instances. Require the authored shader/declaration and all its streams.
    static bool stable_geometry(IDirect3DDevice9* device,Geometry& facts) noexcept {
        Ref<IDirect3DVertexShader9> vertexShader;
        Ref<IDirect3DVertexDeclaration9> declaration;
        Ref<IDirect3DIndexBuffer9> index;
        if (FAILED(device->GetVertexShader(vertexShader.out())) || !vertexShader.p ||
            FAILED(device->GetVertexDeclaration(declaration.out())) || !declaration.p ||
            FAILED(device->GetIndices(index.out())) || !index.p) return false;
        if(index.p!=facts.index.p){
            D3DINDEXBUFFER_DESC desc{};
            if(FAILED(index.p->GetDesc(&desc))||(desc.Usage&D3DUSAGE_DYNAMIC))return false;
            std::swap(facts.index.p,index.p);
        }
        if(declaration.p!=facts.declaration.p){
            D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH+1];
            UINT length=MAXD3DDECLLENGTH+1;
            if(FAILED(declaration.p->GetDeclaration(elements,&length))||length<2||
               length>MAXD3DDECLLENGTH+1||elements[length-1].Stream!=0xff)return false;
            unsigned streams=0;
            for(UINT i=0;i+1<length;++i){
                if(elements[i].Stream>=16)return false;
                streams|=1u<<elements[i].Stream;
            }
            facts.streams=streams;
            std::swap(facts.declaration.p,declaration.p);
        }
        unsigned streams=facts.streams;
        for(unsigned stream=0;streams;++stream,streams>>=1){
            if(!(streams&1u))continue;
            Ref<IDirect3DVertexBuffer9> vertex;
            UINT offset=0,stride=0,frequency=0;
            if(FAILED(device->GetStreamSourceFreq(stream,&frequency))||frequency!=1||
               FAILED(device->GetStreamSource(stream,vertex.out(),&offset,&stride))||!vertex.p||!stride)return false;
            if(!stream&&vertex.p==facts.vertex0.p){
                if(offset>=facts.size0)return false;
                continue;
            }
            D3DVERTEXBUFFER_DESC desc{};
            if(FAILED(vertex.p->GetDesc(&desc))||offset>=desc.Size||(desc.Usage&D3DUSAGE_DYNAMIC))return false;
            if(!stream){facts.size0=desc.Size;std::swap(facts.vertex0.p,vertex.p);}
        }
        return facts.streams!=0;
    }

    Program* program(IDirect3DDevice9* device,bool preserveAlpha) noexcept {
        Ref<IDirect3DPixelShader9> original;
        if (FAILED(device->GetPixelShader(original.out())) || !original.p) return nullptr;
        for (auto& entry : programs_) if (entry.original.p == original.p && entry.preserveAlpha==preserveAlpha) return &entry;
        auto& entry = programs_[nextProgram_++ % MaxPrograms];
        entry.clear(); entry.original.p = original.p; original.p = nullptr;
        entry.preserveAlpha=preserveAlpha;
        try {
            UINT bytes = 0;
            if (FAILED(entry.original.p->GetFunction(nullptr, &bytes)) || bytes < 8 ||
                bytes % sizeof(DWORD) || bytes > 1048576) return &entry;
            std::vector<DWORD> code(bytes / sizeof(DWORD));
            if (FAILED(entry.original.p->GetFunction(code.data(), &bytes)) || bytes != code.size() * sizeof(DWORD))
                return &entry;
            if (!preserveAlpha && constant_output_safe(code.data(), code.size(), entry.legacy)) {
                if (!constantShader_.p && FAILED(device->CreatePixelShader(
                    reinterpret_cast<const DWORD*>(CoverageIDPS), constantShader_.out()))) return &entry;
                constantShader_.p->AddRef(); entry.shader.p = constantShader_.p;
                return &entry;
            }
            D3DCAPS9 caps{};
            if (FAILED(device->GetDeviceCaps(&caps))) return &entry;
            const UINT limit = code[0] == D3DPS_VERSION(3, 0) ? caps.MaxPixelShader30InstructionSlots
                                                            : UINT(caps.PS20Caps.NumInstructionSlots);
            const auto rewrite = bf2oe_ps_id::rewrite(code.data(), code.size(), limit, preserveAlpha);
            if (rewrite.eligible && SUCCEEDED(device->CreatePixelShader(rewrite.code.data(), entry.shader.out())))
                entry.constant = rewrite.constant;
        } catch (const std::bad_alloc&) {
            entry.shader.reset();
        }
        return &entry;
    }

public:
    bool pending() const noexcept { return open_; }
    void begin_frame() noexcept {
        clear_queue(); clear_fire(); publishedColor_.reset(); open_ = true;
    }
    void discard_frame() noexcept { begin_frame(); open_ = false; }
    void reset() noexcept {
        discard_frame(); output_.clear(); neutral_.reset(); constantShader_.reset();
        for (auto& entry : programs_) entry.clear();
        nextProgram_ = 0; device_ = nullptr;
    }
    void other_depth_clear(IDirect3DDevice9* device) noexcept {
        if (!device || !open_) return;
        Ref<IDirect3DSurface9> depth;
        if (FAILED(device->GetDepthStencilSurface(depth.out())) || !depth.p) {
            clear_queue(); clear_fire(); return;
        }
        if (fireDepth_.p == depth.p) clear_fire();
        for (auto& domain : domains_) if (domain.depth.p == depth.p) domain.clear();
    }
    bool other_color_clear(IDirect3DDevice9* device) noexcept {
        if (!device || (!open_ && !publishedColor_.p)) return false;
        const bool hadMask = publishedColor_.p != nullptr;
        Ref<IDirect3DSurface9> color;
        if (FAILED(device->GetRenderTarget(0, color.out())) || !color.p) {
            clear_queue(); clear_fire(); publishedColor_.reset(); return hadMask;
        }
        if (fireColor_.p == color.p) clear_fire();
        if (publishedColor_.p == color.p) publishedColor_.reset();
        for (auto& domain : domains_) if (domain.color.p == color.p) domain.clear();
        return hadMask && !publishedColor_.p;
    }

    Result record(IDirect3DDevice9* device, const coverage::DrawArgs& args, Source source) noexcept {
        if (!open_ || !device || !args.vertices || !args.primitives || args.type != D3DPT_TRIANGLELIST)
            return {true, S_FALSE, "world_heat_record_unavailable"};
        if (device_ && device_ != device) { discard_frame(); return {true, S_FALSE, "world_heat_device_changed"}; }
        device_ = device;
        HeatPass pass;
        if (!heat_pass(device, source, pass)) return {true, S_FALSE, "world_heat_not_opaque_depth_draw"};
        Ref<IDirect3DSurface9> color, depth;
        D3DVIEWPORT9 viewport{}; D3DSURFACE_DESC desc{};
        if (FAILED(device->GetRenderTarget(0, color.out())) || !color.p ||
            FAILED(device->GetDepthStencilSurface(depth.out())) || !depth.p ||
            FAILED(device->GetViewport(&viewport)))
            return {true, S_FALSE, "world_heat_color_domain_unavailable"};
        const auto existing=find_domain(color.p,depth.p,viewport);
        if(existing==NoDomain&&(FAILED(color.p->GetDesc(&desc))||
           (desc.Format!=D3DFMT_A8R8G8B8&&desc.Format!=D3DFMT_X8R8G8B8)))
            return {true,S_FALSE,"world_heat_color_domain_unavailable"};
        Geometry first;
        if(!stable_geometry(device,existing==NoDomain?first:domains_[existing].geometry))
            return {true,S_FALSE,"world_heat_geometry_unstable"};
        Program* prepared = program(device,pass.alphaTest);
        if (!prepared || !prepared->shader.p || (prepared->legacy && source != Source::Soldier))
            return {true, S_FALSE, "world_heat_depth_shader_unproven"};
        const unsigned domain = register_domain(color, depth, viewport, existing);
        if (domain == NoDomain)
            return {true, S_FALSE, "world_heat_domain_capacity"};
        auto& view = domains_[domain];
        if(existing==NoDomain){
            std::swap(view.geometry.declaration.p,first.declaration.p);
            std::swap(view.geometry.index.p,first.index.p);
            std::swap(view.geometry.vertex0.p,first.vertex0.p);
            view.geometry.streams=first.streams;view.geometry.size0=first.size0;
        }
        if (view.failed)
            return {true, S_FALSE, "world_heat_domain_state_failed"};
        if (view.allocationLimited)
            return {true, S_FALSE, "world_heat_draw_allocation_limited"};
        try {
            view.draws.emplace_back();
        } catch (const std::bad_alloc&) {
            view.allocationLimited = true;
            return {true, E_OUTOFMEMORY, "world_heat_draw_allocation_limited"};
        }
        auto& draw = view.draws.back();
        HRESULT h = device->GetRenderState(D3DRS_SCISSORTESTENABLE, &draw.scissorEnabled);
        if (SUCCEEDED(h)&&draw.scissorEnabled) h = device->GetScissorRect(&draw.scissor);
        // CreateStateBlock captures current state when the block is created.
        if (SUCCEEDED(h)) h = device->CreateStateBlock(D3DSBT_ALL, draw.state.out());
        if (FAILED(h)) {
            view.draws.pop_back();
            if (h == E_OUTOFMEMORY || h == D3DERR_OUTOFVIDEOMEMORY) {
                view.allocationLimited = true;
                return {true, h, "world_heat_draw_allocation_limited"};
            }
            view.failed = true;
            return {true, h, "world_heat_record_state"};
        }
        draw.args = args; draw.constant = prepared->constant;
        draw.depthCompare = pass.depthCompare;
        draw.heat = source == Source::Soldier ? .77f : (source == Source::WornGear ? .64f : .73f);
        prepared->shader.p->AddRef(); draw.shader.p = prepared->shader.p;
        return {true, S_OK, pass.queuedStage};
    }

    // The scene can still be graded even when the current view has no
    // publishable world heat. This texture carries no previous frame data.
    IDirect3DTexture9* neutral_texture(IDirect3DDevice9* device) noexcept {
        if (!device || (device_ && device_ != device)) return nullptr;
        if (neutral_.p) return neutral_.p;
        Ref<IDirect3DSurface9> surface;
        if (FAILED(device->CreateTexture(1, 1, 1, D3DUSAGE_RENDERTARGET,
                D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, neutral_.out(), nullptr)) ||
            FAILED(neutral_.p->GetSurfaceLevel(0, surface.out())) ||
            FAILED(device->ColorFill(surface.p, nullptr, 0))) {
            neutral_.reset();
        }
        if (neutral_.p) device_ = device;
        return neutral_.p;
    }
    Result paint_fire(IDirect3DDevice9* device,D3DPRIMITIVETYPE type,UINT first,UINT count) noexcept;
    Result before_world_clear(IDirect3DDevice9* device) noexcept;
    IDirect3DTexture9* texture(IDirect3DSurface9* currentTarget, const D3DVIEWPORT9& viewport,
                               const char*& failure) const noexcept {
        // The producer has already resolved visibility against final world Z.
        // The 1P pass may use a different depth surface and viewport Z range.
        if (!publishedColor_.p) failure = "world_heat_no_published_frame";
        else if (publishedColor_.p != currentTarget) failure = "world_heat_lens_color_target_changed";
        else if (!same_screen_area(publishedViewport_, viewport)) failure = "world_heat_lens_screen_area_changed";
        else { failure = nullptr; return output_.texture.p; }
        return nullptr;
    }
};

inline Result Capture::paint_fire(IDirect3DDevice9* device,D3DPRIMITIVETYPE type,UINT first,UINT count) noexcept {
    if (!open_ || !device || !count || type != D3DPT_TRIANGLELIST ||
        (device_ && device_ != device)) return {true, S_FALSE, "world_heat_fire_unavailable"};
    device_ = device;

    Result result{true, S_FALSE, "world_heat_fire_domain_unavailable"};
    auto check = [&](HRESULT h,const char* stage) {
        if (SUCCEEDED(h)) return true;
        result.hr = h; result.stage = stage; return false;
    };
    constexpr DWORD states[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ZFUNC,D3DRS_ALPHABLENDENABLE,
        D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_BLENDOP,D3DRS_COLORWRITEENABLE};
    DWORD values[sizeof(states)/sizeof(states[0])]{};
    for (unsigned i=0;i<sizeof(states)/sizeof(states[0]);++i)
        if (!check(device->GetRenderState(static_cast<D3DRENDERSTATETYPE>(states[i]), &values[i]),
                   "world_heat_fire_get_state")) return result;
    constexpr DWORD rgb=D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE;
    if (values[0]!=D3DZB_TRUE || values[1] ||
        (values[2]!=D3DCMP_LESS && values[2]!=D3DCMP_LESSEQUAL && values[2]!=D3DCMP_EQUAL) ||
        !values[3] || values[4]!=D3DBLEND_SRCALPHA ||
        (values[5]!=D3DBLEND_ONE && values[5]!=D3DBLEND_INVSRCALPHA) ||
        values[6]!=D3DBLENDOP_ADD || (values[7]&rgb)!=rgb)
        return {true, S_FALSE, "world_heat_fire_state_unproved"};
    Program* shader = program(device,true);
    if (!shader || !shader->shader.p)
        return {true, S_FALSE, "world_heat_fire_alpha_shader_unproved"};

    Ref<IDirect3DSurface9> color,depth;
    D3DVIEWPORT9 viewport{};
    if (!check(device->GetRenderTarget(0,color.out()),"world_heat_fire_get_color") || !color.p ||
        !check(device->GetDepthStencilSurface(depth.out()),"world_heat_fire_get_depth") || !depth.p ||
        !check(device->GetViewport(&viewport),"world_heat_fire_get_viewport")) return result;
    const bool reuse = matches_fire(color.p,depth.p,viewport);
    D3DSURFACE_DESC colorDesc{};
    // A failed prepare may have replaced the private color allocation.
    if (!prepare_output(device,color.p,depth.p,viewport,colorDesc,result)) { clear_fire(); return result; }

    Ref<IDirect3DStateBlock9> original;
    RECT scissor{};
    DWORD scissorEnabled=FALSE;
    float constant[4]{};
    if (!check(device->CreateStateBlock(D3DSBT_ALL,original.out()),"world_heat_fire_create_state") ||
        !check(device->GetScissorRect(&scissor),"world_heat_fire_get_scissor") ||
        !check(device->GetRenderState(D3DRS_SCISSORTESTENABLE,&scissorEnabled),"world_heat_fire_get_scissor_enabled") ||
        !check(device->GetPixelShaderConstantF(shader->constant,constant,1),"world_heat_fire_get_constant"))
        return result;

    // Keep the native world DS bound. Replay this live particle stream before
    // the renderer reuses it; the native Z test and alpha coverage stay active.
    clear_fire();
    const D3DVIEWPORT9 full{0,0,colorDesc.Width,colorDesc.Height,0.f,1.f};
    // Preserve fire in G until the same final-depth pass writes solid heat
    // in R. The lens shader takes their maximum from one texture sample.
    const float hot[4]{0.f,.96f,0.f,1.f};
    bool ready=check(device->SetRenderTarget(0,output_.render_surface()),"world_heat_fire_set_target");
    if (ready && !reuse) ready=
        check(device->SetViewport(&full),"world_heat_fire_clear_viewport") &&
        check(device->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE),"world_heat_fire_clear_scissor") &&
        check(device->Clear(0,nullptr,D3DCLEAR_TARGET,0,1.f,0),"world_heat_fire_clear_color");
    ready=ready &&
        check(device->SetViewport(&viewport),"world_heat_fire_set_viewport") &&
        check(device->SetScissorRect(&scissor),"world_heat_fire_set_scissor") &&
        check(device->SetRenderState(D3DRS_SCISSORTESTENABLE,scissorEnabled),"world_heat_fire_set_scissor_enabled") &&
        check(device->SetPixelShader(shader->shader.p),"world_heat_fire_set_shader") &&
        check(device->SetPixelShaderConstantF(shader->constant,hot,1),"world_heat_fire_set_hot") &&
        check(device->SetRenderState(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_GREEN),"world_heat_fire_green_only") &&
        check(device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE),"world_heat_fire_no_depth_write") &&
        check(device->SetRenderState(D3DRS_STENCILWRITEMASK,0),"world_heat_fire_no_stencil_write") &&
        check(device->SetRenderState(D3DRS_FOGENABLE,FALSE),"world_heat_fire_no_fixed_fog") &&
        check(device->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE),"world_heat_fire_linear_write") &&
        check(device->SetRenderState(D3DRS_DITHERENABLE,FALSE),"world_heat_fire_no_dither") &&
        // Blend toward the fire level by native alpha. A later translucent
        // sprite can only increase pixels already painted by another flame.
        check(device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA),"world_heat_fire_blend") &&
        check(device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,FALSE),"world_heat_fire_blend_alpha") &&
        check(device->DrawPrimitive(type,first,count),"world_heat_fire_replay");

    HRESULT restoration=S_OK;
    auto restore=[&](HRESULT h) { if (FAILED(h) && SUCCEEDED(restoration)) restoration=h; };
    restore(device->SetRenderTarget(0,color.p));
    restore(original.p->Apply());
    restore(device->SetPixelShaderConstantF(shader->constant,constant,1));
    restore(device->SetViewport(&viewport));
    restore(device->SetScissorRect(&scissor));
    restore(device->SetRenderState(D3DRS_SCISSORTESTENABLE,scissorEnabled));
    if (FAILED(restoration)) return {false,restoration,"world_heat_fire_restore_failed"};
    if (!ready) return result;

    fireColor_.p=color.p; color.p=nullptr;
    fireDepth_.p=depth.p; depth.p=nullptr;
    fireViewport_=viewport;
    return {true,S_OK,"world_heat_fire_painted"};
}

inline Result Capture::before_world_clear(IDirect3DDevice9* device) noexcept {
    if (!open_) { discard_frame(); return {true, S_FALSE, "world_heat_boundary_duplicate"}; }
    open_ = false;
    struct ReleaseQueue { Capture& capture; ~ReleaseQueue() { capture.clear_queue(); capture.clear_fire(); } } release{*this};
    if (!device || (device_ && device_ != device)) return {};
    device_ = device;

    Result result;
    auto check = [&](HRESULT h, const char* stage) {
        if (SUCCEEDED(h)) return true;
        result.hr = h; result.stage = stage; return false;
    };
    Ref<IDirect3DSurface9> color, depth;
    D3DVIEWPORT9 viewport{};
    if (!check(device->GetRenderTarget(0, color.out()), "world_heat_get_color") || !color.p ||
        !check(device->GetDepthStencilSurface(depth.out()), "world_heat_get_depth") || !depth.p ||
        !check(device->GetViewport(&viewport), "world_heat_get_viewport")) return result;
    const unsigned domain = find_domain(color.p, depth.p, viewport);
    if (domain != NoDomain && domains_[domain].failed)
        return {true, S_FALSE, "world_heat_boundary_domain_state_failed"};

    const bool keepFire=matches_fire(color.p,depth.p,viewport);
    D3DSURFACE_DESC colorDesc{};
    if (!prepare_output(device,color.p,depth.p,viewport,colorDesc,result)) return result;
    auto resolve=[&] {
        return !output_.msaa.p || check(device->StretchRect(output_.msaa.p,nullptr,output_.surface.p,nullptr,
            D3DTEXF_NONE),"world_heat_resolve_msaa");
    };

    if (domain == NoDomain) {
        // A valid world view may show only flame, or no visible heat source.
        if (keepFire ? !resolve() : !check(device->ColorFill(output_.surface.p,nullptr,0),
                                             "world_heat_clear_cold_frame")) return result;
        publishedColor_.p = color.p; color.p = nullptr;
        publishedViewport_ = viewport;
        return {true, S_OK, keepFire?"world_heat_fire_frame_ready":"world_heat_cold_frame_ready", true};
    }

    // RTs aren't captured by state blocks. Leave the native DS attached even
    // during restore; DISCARD depth can be invalidated by rebinding it.
    Ref<IDirect3DStateBlock9> original;
    Ref<IDirect3DVertexDeclaration9> originalDeclaration;
    RECT originalScissor{};
    DWORD originalScissorEnabled = FALSE;
    if (!check(device->GetVertexDeclaration(originalDeclaration.out()), "world_heat_get_original_declaration") ||
        !check(device->CreateStateBlock(D3DSBT_ALL, original.out()), "world_heat_create_original_state") ||
        !check(device->GetScissorRect(&originalScissor), "world_heat_get_scissor") ||
        !check(device->GetRenderState(D3DRS_SCISSORTESTENABLE, &originalScissorEnabled),
            "world_heat_get_scissor_state")) return result;
    struct Constant { bool valid = false; float values[4]{}; };
    std::array<Constant, 224> constants{};
    const auto& view = domains_[domain];
    for (const auto& draw : view.draws) {
        auto& constant = constants[draw.constant];
        if (!constant.valid && !check(device->GetPixelShaderConstantF(draw.constant, constant.values, 1),
            "world_heat_save_ps_constant")) return result;
        constant.valid = true;
    }

    const D3DVIEWPORT9 full{0, 0, colorDesc.Width, colorDesc.Height, 0.f, 1.f};
    bool ready = check(device->SetRenderTarget(0, output_.render_surface()), "world_heat_set_target");
    if (ready && !keepFire) ready =
        check(device->SetViewport(&full), "world_heat_set_clear_viewport") &&
        check(device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE), "world_heat_disable_clear_scissor") &&
        check(device->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0), "world_heat_clear_color_only");
    for (const auto& draw : view.draws) {
        if (!ready) break;
        const float hot[4]{draw.heat, 0.f, 0.f, 1.f};
        ready = check(draw.state.p->Apply(), "world_heat_apply_draw_state") &&
            check(device->SetViewport(&viewport), "world_heat_set_viewport") &&
            (!draw.scissorEnabled||check(device->SetScissorRect(&draw.scissor), "world_heat_set_scissor")) &&
            check(device->SetRenderState(D3DRS_SCISSORTESTENABLE, draw.scissorEnabled), "world_heat_set_scissor_state") &&
            check(device->SetPixelShader(draw.shader.p), "world_heat_set_shader") &&
            check(device->SetPixelShaderConstantF(draw.constant, hot, 1), "world_heat_set_color") &&
            check(device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED), "world_heat_solid_red_only") &&
            check(device->SetRenderState(D3DRS_FOGENABLE, FALSE), "world_heat_disable_fog") &&
            check(device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE), "world_heat_linear_write") &&
            check(device->SetRenderState(D3DRS_DITHERENABLE, FALSE), "world_heat_disable_dither") &&
            check(device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE), "world_heat_no_depth_write") &&
            check(device->SetRenderState(D3DRS_ZFUNC, draw.depthCompare), "world_heat_final_depth_test") &&
            check(device->SetRenderState(D3DRS_STENCILWRITEMASK, 0), "world_heat_no_stencil_write");
        if (ready) ready = check(device->DrawIndexedPrimitive(draw.args.type, draw.args.base, draw.args.minimum,
            draw.args.vertices, draw.args.first, draw.args.primitives), "world_heat_replay");
    }

    HRESULT restoration = S_OK;
    auto restore = [&](HRESULT h) { if (FAILED(h) && SUCCEEDED(restoration)) restoration = h; };
    restore(device->SetRenderTarget(0, color.p));
    restore(original.p->Apply());
    // A state block may leave a replay declaration bound if the original slot was empty.
    if (!originalDeclaration.p) restore(device->SetVertexDeclaration(nullptr));
    for (UINT slot = 0; slot < constants.size(); ++slot) if (constants[slot].valid)
        restore(device->SetPixelShaderConstantF(slot, constants[slot].values, 1));
    restore(device->SetViewport(&viewport));
    restore(device->SetScissorRect(&originalScissor));
    restore(device->SetRenderState(D3DRS_SCISSORTESTENABLE, originalScissorEnabled));
    if (FAILED(restoration)) return {false, restoration, "world_heat_restore_failed"};
    if (!ready) return result;
    if (!resolve()) return result;

    publishedColor_.p = color.p; color.p = nullptr;
    publishedViewport_ = viewport;
    return {true, S_OK, view.allocationLimited ? "world_heat_partial_frame_ready" : "world_heat_same_frame_ready", true};
}
} // namespace bf2oe_world_heat
