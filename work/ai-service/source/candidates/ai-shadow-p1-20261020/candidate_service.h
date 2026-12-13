#pragma once
#include "spatial_service.h"
#include "spatial_candidates.h"
namespace aip1 {
using aispatial::Mode; using aispatial::Submit; using aispatial::Take;
class CandidateService {
 struct Impl; std::unique_ptr<Impl> impl;
 public:
 CandidateService(); ~CandidateService();
 CandidateService(const CandidateService&)=delete;
 CandidateService& operator=(const CandidateService&)=delete;
 void init(Mode,const std::wstring& executable=L"",uint32_t fixtureDelayMs=0);
 void shutdown();
 uint64_t session() const;
 Submit try_submit(const aispatial::Snapshot&);
 Take try_take(aicandidates::CandidateSet&,aicandidates::Stats&,uint32_t expectedEpoch);
 void terminate_child_for_test();
};
int worker_main(const std::wstring&);
}
