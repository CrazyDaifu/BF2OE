// Generated exact SDK delegate signatures; edit generate.py or proxy.cpp.
struct Factory final : IDirect3D9Ex {
Factory(IDirect3D9*); ~Factory(); std::atomic<ULONG> refs{1}; IDirect3D9* real; IDirect3D9Ex* ext=nullptr;
HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void** ppvObj) override;
ULONG STDMETHODCALLTYPE AddRef() override;
ULONG STDMETHODCALLTYPE Release() override;
HRESULT STDMETHODCALLTYPE RegisterSoftwareDevice(void* pInitializeFunction) override { return real->RegisterSoftwareDevice(pInitializeFunction); }
UINT STDMETHODCALLTYPE GetAdapterCount() override { return real->GetAdapterCount(); }
HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT Adapter,DWORD Flags,D3DADAPTER_IDENTIFIER9* pIdentifier) override { return real->GetAdapterIdentifier(Adapter,Flags,pIdentifier); }
UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT Adapter,D3DFORMAT Format) override { return real->GetAdapterModeCount(Adapter,Format); }
HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT Adapter,D3DFORMAT Format,UINT Mode,D3DDISPLAYMODE* pMode) override { return real->EnumAdapterModes(Adapter,Format,Mode,pMode); }
HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT Adapter,D3DDISPLAYMODE* pMode) override { return real->GetAdapterDisplayMode(Adapter,pMode); }
HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT Adapter,D3DDEVTYPE DevType,D3DFORMAT AdapterFormat,D3DFORMAT BackBufferFormat,BOOL bWindowed) override { return real->CheckDeviceType(Adapter,DevType,AdapterFormat,BackBufferFormat,bWindowed); }
HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT AdapterFormat,DWORD Usage,D3DRESOURCETYPE RType,D3DFORMAT CheckFormat) override { return real->CheckDeviceFormat(Adapter,DeviceType,AdapterFormat,Usage,RType,CheckFormat); }
HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT SurfaceFormat,BOOL Windowed,D3DMULTISAMPLE_TYPE MultiSampleType,DWORD* pQualityLevels) override { return real->CheckDeviceMultiSampleType(Adapter,DeviceType,SurfaceFormat,Windowed,MultiSampleType,pQualityLevels); }
HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT AdapterFormat,D3DFORMAT RenderTargetFormat,D3DFORMAT DepthStencilFormat) override { return real->CheckDepthStencilMatch(Adapter,DeviceType,AdapterFormat,RenderTargetFormat,DepthStencilFormat); }
HRESULT STDMETHODCALLTYPE CheckDeviceFormatConversion(UINT Adapter,D3DDEVTYPE DeviceType,D3DFORMAT SourceFormat,D3DFORMAT TargetFormat) override { return real->CheckDeviceFormatConversion(Adapter,DeviceType,SourceFormat,TargetFormat); }
HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT Adapter,D3DDEVTYPE DeviceType,D3DCAPS9* pCaps) override { return real->GetDeviceCaps(Adapter,DeviceType,pCaps); }
HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT Adapter) override { return real->GetAdapterMonitor(Adapter); }
HRESULT STDMETHODCALLTYPE CreateDevice(UINT Adapter,D3DDEVTYPE DeviceType,HWND hFocusWindow,DWORD BehaviorFlags,D3DPRESENT_PARAMETERS* pPresentationParameters,IDirect3DDevice9** ppReturnedDeviceInterface) override;
UINT STDMETHODCALLTYPE GetAdapterModeCountEx(UINT Adapter,CONST D3DDISPLAYMODEFILTER* pFilter) override { if(!ext) return 0; return ext->GetAdapterModeCountEx(Adapter,pFilter); }
HRESULT STDMETHODCALLTYPE EnumAdapterModesEx(UINT Adapter,CONST D3DDISPLAYMODEFILTER* pFilter,UINT Mode,D3DDISPLAYMODEEX* pMode) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->EnumAdapterModesEx(Adapter,pFilter,Mode,pMode); }
HRESULT STDMETHODCALLTYPE GetAdapterDisplayModeEx(UINT Adapter,D3DDISPLAYMODEEX* pMode,D3DDISPLAYROTATION* pRotation) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->GetAdapterDisplayModeEx(Adapter,pMode,pRotation); }
HRESULT STDMETHODCALLTYPE CreateDeviceEx(UINT Adapter,D3DDEVTYPE DeviceType,HWND hFocusWindow,DWORD BehaviorFlags,D3DPRESENT_PARAMETERS* pPresentationParameters,D3DDISPLAYMODEEX* pFullscreenDisplayMode,IDirect3DDevice9Ex** ppReturnedDeviceInterface) override;
HRESULT STDMETHODCALLTYPE GetAdapterLUID(UINT Adapter,LUID * pLUID) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->GetAdapterLUID(Adapter,pLUID); }
};
enum class LensMode { Off, Normal, Force };
struct Device final : IDirect3DDevice9Ex {
bf2oe_fov_probe::Sample probe;bool probeRead=false;
Device(IDirect3DDevice9*,Factory*); ~Device();
std::atomic<ULONG> refs{1}; IDirect3DDevice9* real; IDirect3DDevice9Ex* ext=nullptr;
IDirect3DDevice9* auxiliary=nullptr;bool auxiliaryNative=false;
Factory* owner; std::recursive_mutex mutex; std::unordered_map<IDirect3DSwapChain9*,Swap*> swaps;
bf2oe_manual_capture::Capture manualCapture;
bf2oe_perf::Capture performance;
bf2oe_motion_schedule::Capture motionSchedule;
bf2oe_mark_overlay::Context markerOverlay;bool gameSceneBegun=false;
bf2oe_underwater::Context underwater;
std::uint64_t swimEntryFrame=~std::uint64_t(0);
bool swimDrawReported=false,swimDropsReported=false,swimDrawErrorReported=false;
void draw_swim_postprocess();
bf2oe_region::Bounds cachedOriginalExtent{};unsigned maximumExtentPercent=80;bool extentResetPending=false,extentResetAcknowledged=false;
unsigned displayDivisor=bf2oe_display_mask::DefaultDivisor,spatialTransitionPercent=bf2oe_lens_display::DefaultPercent;
bf2oe_radial::Shape cachedRadial;
masked_zoom::MaskCache cachedMask;gpu_summary::Context summary;
struct ProvenDraw {std::vector<IUnknown*> objects;uint32_t level=0,hudSight=0;bool legacyRows=false,newRoute=false,originalClipDepth=true,proofRequiresMarker=false;r6bridge::MaterialSnapshot material{};};
bf2oe_static_facts::Context staticFacts;
bf2oe_texture_marker::Priority textureMarkers;bf2oe_texture_marker::Recovery markerRecovery;
bf2oe_texture_marker::Result currentTextureMarker;
std::array<uint32_t,37> selectedMarkedKey{};
bool selectedMarked=false;
std::array<uint32_t,4> mk47PaneOwner{},scarPaneOwner{};
int scarPaneSight=0;
bf2oe_mcx_lens::Selection mcxOpticSelection;
bf2oe_mcx_lens::NearPane mcxNearPane;
std::array<uint32_t,4> mcxQueryOwner{};
uint64_t mcxQueryFrame=~uint64_t(0);
bf2oe_mcx_optic::State mcxQueryState=bf2oe_mcx_optic::Unknown;
bf2oe_mcx_optic::State current_mcx_optic(const bf2oe_fov_probe::Sample&);
bf2oe_mcx_lens::CoverageCadence mcxCoverageCadence;
bf2oe_current_bounds::Context mcxCurrentBounds;
bf2oe_texture_marker::Result read_texture_marker(const r6bridge::Token*,bool manual=false,bool verifyOptic=false);
bf2oe_proven_identity::Registry provenIdentities;ProvenDraw provenDraws[4];
// Cross-ADS scheduling hints only: never consumed by restore_proven_identity.
bf2oe_proven_identity::Registry historicalHints;ProvenDraw historicalDraws[4];
bf2oe_region::Bounds historicalK1Footprint[4]{};
gpu_summary::ApertureSize centeredK1[4]{};
struct WaitingGlassHint {bf2oe_candidate_schedule::Key key{};gpu_summary::ApertureSize size{};};
std::array<WaitingGlassHint,2> waitingHints{};
uint64_t waitingDrawFrame=0;
bool glassWarmupPending=true;
uint64_t historicalFirstFrame=0;bool historicalOpportunity=false;
unsigned preparationIndex=0;
void clear_historical_hints();
void remember_historical_hint(const std::array<uint32_t,37>&,bool,const r6bridge::MaterialSnapshot&,bool proofRequiresMarker=false);
bool historical_hint_matches(const std::array<uint32_t,37>&,bool,const r6bridge::MaterialSnapshot&);
void release_lens_view();void clear_active_lock(bool keepReference=false);void clear_proven_identities();void remember_proven_identity(bool legacyRows=false,unsigned hudSight=0);
bool restore_proven_identity(const std::array<uint32_t,37>&,bool,const r6bridge::MaterialSnapshot&,unsigned);
void check_proven_owner(const std::array<uint32_t,4>&);
bf2oe_ads_lock::State adsLock;std::vector<IUnknown*> adsObjects;coverage::Ref<IDirect3DVertexDeclaration9> adsDeclaration;
bf2oe_xm4_sort::History xm4SortHistory;
live_mask_capture::Context liveCapture;live_mask_bounds::Context liveBounds;gpu_seed_runs::Context seedRuns;gpu_initial_proof::Context initialProof;
bool adsClipOnly=false,adsLockNew=false,adsOriginalClipDepth=true,adsProofRequiresMarker=false,adsPending=false,adsPendingRows=false;DWORD adsPendingSince=0;r6bridge::MaterialSnapshot adsMaterial{};
const char* seedProofReason="not_evaluated";
void clear_ads_lock();void hold_ads_lock(const std::array<uint32_t,37>&,bool newRoute=false,const r6bridge::MaterialSnapshot* material=nullptr,bool originalClipDepth=true,bool proofRequiresMarker=false);
bool replacementValidationUsed=false;
bool initialGpuBlocked=false,liveFollowBlocked=false,currentLiveMask=false;uint64_t currentLiveFrame=0;
bool cacheValid=false,cacheProofRequiresMarker=false;uint64_t cacheFrame=0,frameSerial=0;
std::array<uint32_t,37> cacheKey{};std::array<uint32_t,4> cacheOwner{};
coverage::Context mask; visible_coverage::Context observation,rawObservation; masked_zoom::Context zoom;
bf2oe_reticle_clip::Context reticleClip;
bf2oe_mcx_scene::Context mcxWorld;
void observe_mcx_world(bool boundary);
masked_zoom::Replay thermalPostReplay;
bf2oe_reticle_clip::Copy thermalPostColor;
bool thermalPostColorReady=false;
IDirect3DSurface9* thermal_post_target() const;
bool save_thermal_post_color(IDirect3DSurface9*);
void restore_thermal_post_color(uint64_t,IDirect3DSurface9* output=nullptr);
HRESULT draw_thermal_post(D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);
bf2oe_world_heat::Capture worldHeat;
coverage::Ref<IDirect3DSurface9> sceneColor;
D3DVIEWPORT9 sceneViewport{};
bool worldBoundarySeen=false,nearViewActive=false,worldHeatAdsKnown=false,worldHeatAds=false;
unsigned worldMaskEffect=0,worldEnemyTeam=0;
bool worldEnemyDrawn=false;
bool world_heat_requested();
bf2oe_ps_id::Context retainedObservation;
bf2oe_probe_budget::Budget newProbeBudget;
bf2oe_candidate_schedule::Failures legacyFailures;
bf2oe_candidate_schedule::ZoomReturn zoomReturn;
bool legacyPreferred=false,frameLegacySelected=false;unsigned legacyMisses=0;
std::array<uint32_t,4> legacyOwner{};
std::unordered_map<std::string,unsigned long long> gates;
DWORD started=0; bool captureDisabled=false,keyDown=false,forceKeyDown=false,replacing=false;
LensMode mode=LensMode::Normal,resetResumeMode=LensMode::Normal;
bool resetPending=false;
bool hadAds=false,searchStarted=false,searchTimedOut=false,acceptedEver=false;
bool idleDrawProbeCleared=false;
bool frameEligible=false,frameComposited=false,effectArmed=false;
std::uint32_t effectPlayer=0,effectActor=0,effectWeapon=0,pairedZoom=0,pairedLevel=0;
uint64_t pairedFrame=0;DWORD pairedTick=0;
unsigned reports=0,rejectReports=0,adsSkipReports=0,adsErrorReports=0;
unsigned long long candidates=0,selected=0,replacements=0,adsSkipped=0,adsErrors=0,detailRedraws=0;
HRESULT lastError=S_OK;
void tick(); void finish_frame(); void clear_gpu(); void clear_probe(bool preserveHistory=false); void clear_effect(); bool current_tail(float* =nullptr);
void draw_marker(IDirect3DSurface9*);
void set_mode(LensMode); void report_mode(const char*,HRESULT=S_OK);
void gate(const char*,HRESULT=S_OK); void report_gates();
HRESULT try_lens(const coverage::DrawArgs&,masked_zoom::Replay* =nullptr,const r6bridge::MaterialSnapshot& ={},const r6bridge::Token* =nullptr,bool noMaterialScope=false); HRESULT wrapSwap(HRESULT,IDirect3DSwapChain9*,IDirect3DSwapChain9**);
HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void** ppvObj) override;
ULONG STDMETHODCALLTYPE AddRef() override;
ULONG STDMETHODCALLTYPE Release() override;
HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override { return real->TestCooperativeLevel(); }
UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return real->GetAvailableTextureMem(); }
HRESULT STDMETHODCALLTYPE EvictManagedResources() override { return real->EvictManagedResources(); }
HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9** ppD3D9) override;
HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9* pCaps) override { return real->GetDeviceCaps(pCaps); }
HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT iSwapChain,D3DDISPLAYMODE* pMode) override { return real->GetDisplayMode(iSwapChain,pMode); }
HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *pParameters) override { return real->GetCreationParameters(pParameters); }
HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT XHotSpot,UINT YHotSpot,IDirect3DSurface9* pCursorBitmap) override { return real->SetCursorProperties(XHotSpot,YHotSpot,pCursorBitmap); }
void STDMETHODCALLTYPE SetCursorPosition(int X,int Y,DWORD Flags) override { real->SetCursorPosition(X,Y,Flags); }
BOOL STDMETHODCALLTYPE ShowCursor(BOOL bShow) override { return real->ShowCursor(bShow); }
HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS* pPresentationParameters,IDirect3DSwapChain9** pSwapChain) override;
HRESULT STDMETHODCALLTYPE GetSwapChain(UINT iSwapChain,IDirect3DSwapChain9** pSwapChain) override;
UINT STDMETHODCALLTYPE GetNumberOfSwapChains() override { return real->GetNumberOfSwapChains(); }
HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS* pPresentationParameters) override;
HRESULT STDMETHODCALLTYPE Present(CONST RECT* pSourceRect,CONST RECT* pDestRect,HWND hDestWindowOverride,CONST RGNDATA* pDirtyRegion) override;
HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT iSwapChain,UINT iBackBuffer,D3DBACKBUFFER_TYPE Type,IDirect3DSurface9** ppBackBuffer) override { return real->GetBackBuffer(iSwapChain,iBackBuffer,Type,ppBackBuffer); }
HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT iSwapChain,D3DRASTER_STATUS* pRasterStatus) override { return real->GetRasterStatus(iSwapChain,pRasterStatus); }
HRESULT STDMETHODCALLTYPE SetDialogBoxMode(BOOL bEnableDialogs) override { return real->SetDialogBoxMode(bEnableDialogs); }
void STDMETHODCALLTYPE SetGammaRamp(UINT iSwapChain,DWORD Flags,CONST D3DGAMMARAMP* pRamp) override { real->SetGammaRamp(iSwapChain,Flags,pRamp); }
void STDMETHODCALLTYPE GetGammaRamp(UINT iSwapChain,D3DGAMMARAMP* pRamp) override { real->GetGammaRamp(iSwapChain,pRamp); }
HRESULT STDMETHODCALLTYPE CreateTexture(UINT Width,UINT Height,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DTexture9** ppTexture,HANDLE* pSharedHandle) override { return real->CreateTexture(Width,Height,Levels,Usage,Format,Pool,ppTexture,pSharedHandle); }
HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT Width,UINT Height,UINT Depth,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DVolumeTexture9** ppVolumeTexture,HANDLE* pSharedHandle) override { return real->CreateVolumeTexture(Width,Height,Depth,Levels,Usage,Format,Pool,ppVolumeTexture,pSharedHandle); }
HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT EdgeLength,UINT Levels,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DCubeTexture9** ppCubeTexture,HANDLE* pSharedHandle) override { return real->CreateCubeTexture(EdgeLength,Levels,Usage,Format,Pool,ppCubeTexture,pSharedHandle); }
HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT Length,DWORD Usage,DWORD FVF,D3DPOOL Pool,IDirect3DVertexBuffer9** ppVertexBuffer,HANDLE* pSharedHandle) override { return real->CreateVertexBuffer(Length,Usage,FVF,Pool,ppVertexBuffer,pSharedHandle); }
HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT Length,DWORD Usage,D3DFORMAT Format,D3DPOOL Pool,IDirect3DIndexBuffer9** ppIndexBuffer,HANDLE* pSharedHandle) override { return real->CreateIndexBuffer(Length,Usage,Format,Pool,ppIndexBuffer,pSharedHandle); }
HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT Width,UINT Height,D3DFORMAT Format,D3DMULTISAMPLE_TYPE MultiSample,DWORD MultisampleQuality,BOOL Lockable,IDirect3DSurface9** ppSurface,HANDLE* pSharedHandle) override { return real->CreateRenderTarget(Width,Height,Format,MultiSample,MultisampleQuality,Lockable,ppSurface,pSharedHandle); }
HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT Width,UINT Height,D3DFORMAT Format,D3DMULTISAMPLE_TYPE MultiSample,DWORD MultisampleQuality,BOOL Discard,IDirect3DSurface9** ppSurface,HANDLE* pSharedHandle) override { return real->CreateDepthStencilSurface(Width,Height,Format,MultiSample,MultisampleQuality,Discard,ppSurface,pSharedHandle); }
HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9* pSourceSurface,CONST RECT* pSourceRect,IDirect3DSurface9* pDestinationSurface,CONST POINT* pDestPoint) override { return real->UpdateSurface(pSourceSurface,pSourceRect,pDestinationSurface,pDestPoint); }
HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9* pSourceTexture,IDirect3DBaseTexture9* pDestinationTexture) override { return real->UpdateTexture(pSourceTexture,pDestinationTexture); }
HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9* pRenderTarget,IDirect3DSurface9* pDestSurface) override { return real->GetRenderTargetData(pRenderTarget,pDestSurface); }
HRESULT STDMETHODCALLTYPE GetFrontBufferData(UINT iSwapChain,IDirect3DSurface9* pDestSurface) override { return real->GetFrontBufferData(iSwapChain,pDestSurface); }
HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9*,const RECT*,IDirect3DSurface9*,const RECT*,D3DTEXTUREFILTERTYPE) override;
HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9* pSurface,CONST RECT* pRect,D3DCOLOR color) override { return real->ColorFill(pSurface,pRect,color); }
HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT Width,UINT Height,D3DFORMAT Format,D3DPOOL Pool,IDirect3DSurface9** ppSurface,HANDLE* pSharedHandle) override { return real->CreateOffscreenPlainSurface(Width,Height,Format,Pool,ppSurface,pSharedHandle); }
HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD RenderTargetIndex,IDirect3DSurface9* pRenderTarget) override { return real->SetRenderTarget(RenderTargetIndex,pRenderTarget); }
HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD RenderTargetIndex,IDirect3DSurface9** ppRenderTarget) override { return real->GetRenderTarget(RenderTargetIndex,ppRenderTarget); }
HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9* pNewZStencil) override { return real->SetDepthStencilSurface(pNewZStencil); }
HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9** ppZStencilSurface) override { return real->GetDepthStencilSurface(ppZStencilSurface); }
HRESULT STDMETHODCALLTYPE BeginScene() override;
HRESULT STDMETHODCALLTYPE EndScene() override;
HRESULT STDMETHODCALLTYPE Clear(DWORD Count,CONST D3DRECT* pRects,DWORD Flags,D3DCOLOR Color,float Z,DWORD Stencil) override;
HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE State,CONST D3DMATRIX* pMatrix) override { return real->SetTransform(State,pMatrix); }
HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE State,D3DMATRIX* pMatrix) override { return real->GetTransform(State,pMatrix); }
HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE state,CONST D3DMATRIX* matrix) override { return real->MultiplyTransform(state,matrix); }
HRESULT STDMETHODCALLTYPE SetViewport(CONST D3DVIEWPORT9* pViewport) override { return real->SetViewport(pViewport); }
HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9* pViewport) override { return real->GetViewport(pViewport); }
HRESULT STDMETHODCALLTYPE SetMaterial(CONST D3DMATERIAL9* pMaterial) override { return real->SetMaterial(pMaterial); }
HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9* pMaterial) override { return real->GetMaterial(pMaterial); }
HRESULT STDMETHODCALLTYPE SetLight(DWORD Index,CONST D3DLIGHT9* arg1) override { return real->SetLight(Index,arg1); }
HRESULT STDMETHODCALLTYPE GetLight(DWORD Index,D3DLIGHT9* arg1) override { return real->GetLight(Index,arg1); }
HRESULT STDMETHODCALLTYPE LightEnable(DWORD Index,BOOL Enable) override { return real->LightEnable(Index,Enable); }
HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD Index,BOOL* pEnable) override { return real->GetLightEnable(Index,pEnable); }
HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD Index,CONST float* pPlane) override { return real->SetClipPlane(Index,pPlane); }
HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD Index,float* pPlane) override { return real->GetClipPlane(Index,pPlane); }
HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE State,DWORD Value) override { return real->SetRenderState(State,Value); }
HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE State,DWORD* pValue) override { return real->GetRenderState(State,pValue); }
HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE Type,IDirect3DStateBlock9** ppSB) override { return real->CreateStateBlock(Type,ppSB); }
HRESULT STDMETHODCALLTYPE BeginStateBlock() override { return real->BeginStateBlock(); }
HRESULT STDMETHODCALLTYPE EndStateBlock(IDirect3DStateBlock9** ppSB) override { return real->EndStateBlock(ppSB); }
HRESULT STDMETHODCALLTYPE SetClipStatus(CONST D3DCLIPSTATUS9* pClipStatus) override { return real->SetClipStatus(pClipStatus); }
HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS9* pClipStatus) override { return real->GetClipStatus(pClipStatus); }
HRESULT STDMETHODCALLTYPE GetTexture(DWORD Stage,IDirect3DBaseTexture9** ppTexture) override { return real->GetTexture(Stage,ppTexture); }
HRESULT STDMETHODCALLTYPE SetTexture(DWORD Stage,IDirect3DBaseTexture9* pTexture) override { return real->SetTexture(Stage,pTexture); }
HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD Stage,D3DTEXTURESTAGESTATETYPE Type,DWORD* pValue) override { return real->GetTextureStageState(Stage,Type,pValue); }
HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD Stage,D3DTEXTURESTAGESTATETYPE Type,DWORD Value) override { return real->SetTextureStageState(Stage,Type,Value); }
HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD Sampler,D3DSAMPLERSTATETYPE Type,DWORD* pValue) override { return real->GetSamplerState(Sampler,Type,pValue); }
HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD Sampler,D3DSAMPLERSTATETYPE Type,DWORD Value) override { return real->SetSamplerState(Sampler,Type,Value); }
HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD* pNumPasses) override { return real->ValidateDevice(pNumPasses); }
HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT PaletteNumber,CONST PALETTEENTRY* pEntries) override { return real->SetPaletteEntries(PaletteNumber,pEntries); }
HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT PaletteNumber,PALETTEENTRY* pEntries) override { return real->GetPaletteEntries(PaletteNumber,pEntries); }
HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT PaletteNumber) override { return real->SetCurrentTexturePalette(PaletteNumber); }
HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT *PaletteNumber) override { return real->GetCurrentTexturePalette(PaletteNumber); }
HRESULT STDMETHODCALLTYPE SetScissorRect(CONST RECT* pRect) override { return real->SetScissorRect(pRect); }
HRESULT STDMETHODCALLTYPE GetScissorRect(RECT* pRect) override { return real->GetScissorRect(pRect); }
HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(BOOL bSoftware) override { return real->SetSoftwareVertexProcessing(bSoftware); }
BOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing() override { return real->GetSoftwareVertexProcessing(); }
HRESULT STDMETHODCALLTYPE SetNPatchMode(float nSegments) override { return real->SetNPatchMode(nSegments); }
float STDMETHODCALLTYPE GetNPatchMode() override { return real->GetNPatchMode(); }
HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE PrimitiveType,UINT StartVertex,UINT PrimitiveCount) override;
HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE arg0,INT BaseVertexIndex,UINT MinVertexIndex,UINT NumVertices,UINT startIndex,UINT primCount) override;
HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType,UINT PrimitiveCount,CONST void* pVertexStreamZeroData,UINT VertexStreamZeroStride) override { return real->DrawPrimitiveUP(PrimitiveType,PrimitiveCount,pVertexStreamZeroData,VertexStreamZeroStride); }
HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE PrimitiveType,UINT MinVertexIndex,UINT NumVertices,UINT PrimitiveCount,CONST void* pIndexData,D3DFORMAT IndexDataFormat,CONST void* pVertexStreamZeroData,UINT VertexStreamZeroStride) override { return real->DrawIndexedPrimitiveUP(PrimitiveType,MinVertexIndex,NumVertices,PrimitiveCount,pIndexData,IndexDataFormat,pVertexStreamZeroData,VertexStreamZeroStride); }
HRESULT STDMETHODCALLTYPE ProcessVertices(UINT SrcStartIndex,UINT DestIndex,UINT VertexCount,IDirect3DVertexBuffer9* pDestBuffer,IDirect3DVertexDeclaration9* pVertexDecl,DWORD Flags) override { return real->ProcessVertices(SrcStartIndex,DestIndex,VertexCount,pDestBuffer,pVertexDecl,Flags); }
HRESULT STDMETHODCALLTYPE CreateVertexDeclaration(CONST D3DVERTEXELEMENT9* pVertexElements,IDirect3DVertexDeclaration9** ppDecl) override { return real->CreateVertexDeclaration(pVertexElements,ppDecl); }
HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9* pDecl) override { return real->SetVertexDeclaration(pDecl); }
HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9** ppDecl) override { return real->GetVertexDeclaration(ppDecl); }
HRESULT STDMETHODCALLTYPE SetFVF(DWORD FVF) override { return real->SetFVF(FVF); }
HRESULT STDMETHODCALLTYPE GetFVF(DWORD* pFVF) override { return real->GetFVF(pFVF); }
HRESULT STDMETHODCALLTYPE CreateVertexShader(CONST DWORD* pFunction,IDirect3DVertexShader9** ppShader) override { return real->CreateVertexShader(pFunction,ppShader); }
HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9* pShader) override { return real->SetVertexShader(pShader); }
HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9** ppShader) override { return real->GetVertexShader(ppShader); }
HRESULT STDMETHODCALLTYPE SetVertexShaderConstantF(UINT StartRegister,CONST float* pConstantData,UINT Vector4fCount) override { return real->SetVertexShaderConstantF(StartRegister,pConstantData,Vector4fCount); }
HRESULT STDMETHODCALLTYPE GetVertexShaderConstantF(UINT StartRegister,float* pConstantData,UINT Vector4fCount) override { return real->GetVertexShaderConstantF(StartRegister,pConstantData,Vector4fCount); }
HRESULT STDMETHODCALLTYPE SetVertexShaderConstantI(UINT StartRegister,CONST int* pConstantData,UINT Vector4iCount) override { return real->SetVertexShaderConstantI(StartRegister,pConstantData,Vector4iCount); }
HRESULT STDMETHODCALLTYPE GetVertexShaderConstantI(UINT StartRegister,int* pConstantData,UINT Vector4iCount) override { return real->GetVertexShaderConstantI(StartRegister,pConstantData,Vector4iCount); }
HRESULT STDMETHODCALLTYPE SetVertexShaderConstantB(UINT StartRegister,CONST BOOL* pConstantData,UINT BoolCount) override { return real->SetVertexShaderConstantB(StartRegister,pConstantData,BoolCount); }
HRESULT STDMETHODCALLTYPE GetVertexShaderConstantB(UINT StartRegister,BOOL* pConstantData,UINT BoolCount) override { return real->GetVertexShaderConstantB(StartRegister,pConstantData,BoolCount); }
HRESULT STDMETHODCALLTYPE SetStreamSource(UINT StreamNumber,IDirect3DVertexBuffer9* pStreamData,UINT OffsetInBytes,UINT Stride) override { return real->SetStreamSource(StreamNumber,pStreamData,OffsetInBytes,Stride); }
HRESULT STDMETHODCALLTYPE GetStreamSource(UINT StreamNumber,IDirect3DVertexBuffer9** ppStreamData,UINT* pOffsetInBytes,UINT* pStride) override { return real->GetStreamSource(StreamNumber,ppStreamData,pOffsetInBytes,pStride); }
HRESULT STDMETHODCALLTYPE SetStreamSourceFreq(UINT StreamNumber,UINT Setting) override { return real->SetStreamSourceFreq(StreamNumber,Setting); }
HRESULT STDMETHODCALLTYPE GetStreamSourceFreq(UINT StreamNumber,UINT* pSetting) override { return real->GetStreamSourceFreq(StreamNumber,pSetting); }
HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9* pIndexData) override { return real->SetIndices(pIndexData); }
HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9** ppIndexData) override { return real->GetIndices(ppIndexData); }
HRESULT STDMETHODCALLTYPE CreatePixelShader(CONST DWORD* pFunction,IDirect3DPixelShader9** ppShader) override { return real->CreatePixelShader(pFunction,ppShader); }
HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9* pShader) override { return real->SetPixelShader(pShader); }
HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9** ppShader) override { return real->GetPixelShader(ppShader); }
HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT StartRegister,CONST float* pConstantData,UINT Vector4fCount) override { return real->SetPixelShaderConstantF(StartRegister,pConstantData,Vector4fCount); }
HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT StartRegister,float* pConstantData,UINT Vector4fCount) override { return real->GetPixelShaderConstantF(StartRegister,pConstantData,Vector4fCount); }
HRESULT STDMETHODCALLTYPE SetPixelShaderConstantI(UINT StartRegister,CONST int* pConstantData,UINT Vector4iCount) override { return real->SetPixelShaderConstantI(StartRegister,pConstantData,Vector4iCount); }
HRESULT STDMETHODCALLTYPE GetPixelShaderConstantI(UINT StartRegister,int* pConstantData,UINT Vector4iCount) override { return real->GetPixelShaderConstantI(StartRegister,pConstantData,Vector4iCount); }
HRESULT STDMETHODCALLTYPE SetPixelShaderConstantB(UINT StartRegister,CONST BOOL* pConstantData,UINT BoolCount) override { return real->SetPixelShaderConstantB(StartRegister,pConstantData,BoolCount); }
HRESULT STDMETHODCALLTYPE GetPixelShaderConstantB(UINT StartRegister,BOOL* pConstantData,UINT BoolCount) override { return real->GetPixelShaderConstantB(StartRegister,pConstantData,BoolCount); }
HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT Handle,CONST float* pNumSegs,CONST D3DRECTPATCH_INFO* pRectPatchInfo) override { return real->DrawRectPatch(Handle,pNumSegs,pRectPatchInfo); }
HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT Handle,CONST float* pNumSegs,CONST D3DTRIPATCH_INFO* pTriPatchInfo) override { return real->DrawTriPatch(Handle,pNumSegs,pTriPatchInfo); }
HRESULT STDMETHODCALLTYPE DeletePatch(UINT Handle) override { return real->DeletePatch(Handle); }
HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE Type,IDirect3DQuery9** ppQuery) override { return real->CreateQuery(Type,ppQuery); }
HRESULT STDMETHODCALLTYPE SetConvolutionMonoKernel(UINT width,UINT height,float* rows,float* columns) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->SetConvolutionMonoKernel(width,height,rows,columns); }
HRESULT STDMETHODCALLTYPE ComposeRects(IDirect3DSurface9* pSrc,IDirect3DSurface9* pDst,IDirect3DVertexBuffer9* pSrcRectDescs,UINT NumRects,IDirect3DVertexBuffer9* pDstRectDescs,D3DCOMPOSERECTSOP Operation,int Xoffset,int Yoffset) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->ComposeRects(pSrc,pDst,pSrcRectDescs,NumRects,pDstRectDescs,Operation,Xoffset,Yoffset); }
HRESULT STDMETHODCALLTYPE PresentEx(CONST RECT* pSourceRect,CONST RECT* pDestRect,HWND hDestWindowOverride,CONST RGNDATA* pDirtyRegion,DWORD dwFlags) override;
HRESULT STDMETHODCALLTYPE GetGPUThreadPriority(INT* pPriority) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->GetGPUThreadPriority(pPriority); }
HRESULT STDMETHODCALLTYPE SetGPUThreadPriority(INT Priority) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->SetGPUThreadPriority(Priority); }
HRESULT STDMETHODCALLTYPE WaitForVBlank(UINT iSwapChain) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->WaitForVBlank(iSwapChain); }
HRESULT STDMETHODCALLTYPE CheckResourceResidency(IDirect3DResource9** pResourceArray,UINT32 NumResources) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->CheckResourceResidency(pResourceArray,NumResources); }
HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT MaxLatency) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->SetMaximumFrameLatency(MaxLatency); }
HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT* pMaxLatency) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->GetMaximumFrameLatency(pMaxLatency); }
HRESULT STDMETHODCALLTYPE CheckDeviceState(HWND hDestinationWindow) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->CheckDeviceState(hDestinationWindow); }
HRESULT STDMETHODCALLTYPE CreateRenderTargetEx(UINT Width,UINT Height,D3DFORMAT Format,D3DMULTISAMPLE_TYPE MultiSample,DWORD MultisampleQuality,BOOL Lockable,IDirect3DSurface9** ppSurface,HANDLE* pSharedHandle,DWORD Usage) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->CreateRenderTargetEx(Width,Height,Format,MultiSample,MultisampleQuality,Lockable,ppSurface,pSharedHandle,Usage); }
HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurfaceEx(UINT Width,UINT Height,D3DFORMAT Format,D3DPOOL Pool,IDirect3DSurface9** ppSurface,HANDLE* pSharedHandle,DWORD Usage) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->CreateOffscreenPlainSurfaceEx(Width,Height,Format,Pool,ppSurface,pSharedHandle,Usage); }
HRESULT STDMETHODCALLTYPE CreateDepthStencilSurfaceEx(UINT Width,UINT Height,D3DFORMAT Format,D3DMULTISAMPLE_TYPE MultiSample,DWORD MultisampleQuality,BOOL Discard,IDirect3DSurface9** ppSurface,HANDLE* pSharedHandle,DWORD Usage) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->CreateDepthStencilSurfaceEx(Width,Height,Format,MultiSample,MultisampleQuality,Discard,ppSurface,pSharedHandle,Usage); }
HRESULT STDMETHODCALLTYPE ResetEx(D3DPRESENT_PARAMETERS* pPresentationParameters,D3DDISPLAYMODEEX *pFullscreenDisplayMode) override;
HRESULT STDMETHODCALLTYPE GetDisplayModeEx(UINT iSwapChain,D3DDISPLAYMODEEX* pMode,D3DDISPLAYROTATION* pRotation) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->GetDisplayModeEx(iSwapChain,pMode,pRotation); }
private:
    void begin_reset(const char* stage);
    void finish_reset(HRESULT hr,const char* stage);
};
struct Swap final : IDirect3DSwapChain9Ex {
Swap(IDirect3DSwapChain9*,Device*); ~Swap(); std::atomic<ULONG> refs{1}; IDirect3DSwapChain9* real; IDirect3DSwapChain9Ex* ext=nullptr; Device* owner;
HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void** ppvObj) override;
ULONG STDMETHODCALLTYPE AddRef() override;
ULONG STDMETHODCALLTYPE Release() override;
HRESULT STDMETHODCALLTYPE Present(CONST RECT* pSourceRect,CONST RECT* pDestRect,HWND hDestWindowOverride,CONST RGNDATA* pDirtyRegion,DWORD dwFlags) override;
HRESULT STDMETHODCALLTYPE GetFrontBufferData(IDirect3DSurface9* pDestSurface) override { return real->GetFrontBufferData(pDestSurface); }
HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT iBackBuffer,D3DBACKBUFFER_TYPE Type,IDirect3DSurface9** ppBackBuffer) override { return real->GetBackBuffer(iBackBuffer,Type,ppBackBuffer); }
HRESULT STDMETHODCALLTYPE GetRasterStatus(D3DRASTER_STATUS* pRasterStatus) override { return real->GetRasterStatus(pRasterStatus); }
HRESULT STDMETHODCALLTYPE GetDisplayMode(D3DDISPLAYMODE* pMode) override { return real->GetDisplayMode(pMode); }
HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** ppDevice) override;
HRESULT STDMETHODCALLTYPE GetPresentParameters(D3DPRESENT_PARAMETERS* pPresentationParameters) override { return real->GetPresentParameters(pPresentationParameters); }
HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT* pLastPresentCount) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->GetLastPresentCount(pLastPresentCount); }
HRESULT STDMETHODCALLTYPE GetPresentStats(D3DPRESENTSTATS* pPresentationStatistics) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->GetPresentStats(pPresentationStatistics); }
HRESULT STDMETHODCALLTYPE GetDisplayModeEx(D3DDISPLAYMODEEX* pMode,D3DDISPLAYROTATION* pRotation) override { if(!ext) return D3DERR_NOTAVAILABLE; return ext->GetDisplayModeEx(pMode,pRotation); }
};
