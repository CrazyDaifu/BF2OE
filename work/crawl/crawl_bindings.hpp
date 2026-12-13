static const unsigned char CrawlIdentity[56]={66,70,50,78,77,82,80,49,1,0,0,0,1,0,0,0,24,0,0,0,19,0,0,0,183,46,123,29,137,128,36,104,224,61,140,123,133,37,224,3,45,183,127,185,111,243,4,82,165,55,224,181,120,172,123,175};
struct ClipBinding {const char* original;const char* privatePath;unsigned int bytes,fnv;};
static const ClipBinding Clips[]={
 {"Objects/Weapons/Handheld/bf4_m249/Animations/1p/1p_m249_run_prone.baf",0,18487u,2366422329u},
 {"Objects/Weapons/Handheld/ushgr_m67/Animations/1p/1p_m67_run.baf",0,4293u,245100500u},
 {"Objects/Weapons/Handheld/ushgr_m67/Animations/1p/1p_m67_run_loaded.baf",0,2751u,27475939u},
};
static const ClipBinding ProfileDirections[3][4]={
 {
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m249_scar_left_a1.baf",9659u,1140006453u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m249_scar_right_a1.baf",9611u,3407398174u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m249_scar_backward_a1.baf",9679u,3279225636u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m249_scar_arms_a1.baf",11265u,814722656u},
 },
 {
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m67_normal_left_a1.baf",22537u,1718058693u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m67_normal_right_a1.baf",22385u,1437024188u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m67_normal_backward_a1.baf",22573u,2214524451u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m67_normal_forward_a1.baf",23983u,790304509u},
 },
 {
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m67_loaded_left_a1.baf",22537u,22376342u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m67_loaded_right_a1.baf",22385u,4205008703u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m67_loaded_backward_a1.baf",22573u,1984468196u},
  {0,"bf2nm_resources/common/animations/crawl/1p/bf2nm_crawl_m67_loaded_forward_a1.baf",23991u,3033107430u},
 },
};
static const ClipBinding* Directions=ProfileDirections[0];
static const u32 OriginalProneBytes=18487u,OriginalProneFNV=2366422329u;
