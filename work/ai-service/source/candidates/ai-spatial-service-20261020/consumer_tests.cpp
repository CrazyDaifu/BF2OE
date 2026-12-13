#include "shadow_consumer.h"
#include "spatial_algorithm.h"
#include <memory>
#include <stdexcept>
#include <limits>
#include <iostream>
namespace aispatial {
static void require_consumer(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
int run_consumer_tests() {
 auto submitted=std::make_unique<Snapshot>(); auto current=std::make_unique<Snapshot>(); auto result=std::make_unique<Result>();
 auto consumer=std::make_unique<ShadowConsumer>(); int cases=0;
 auto reset=[&] {
  *submitted={}; submitted->service_session=7; submitted->epoch=3; submitted->sequence=10; submitted->sceneRevision=8;
  submitted->created=1000; submitted->captureStartNs=100; submitted->captureEndNs=200; submitted->sourceScope=2;
  submitted->entities=3; submitted->bots=1;
  submitted->objects[0]={1,11,1,1,0,0,0}; submitted->objects[1]={2,22,1,1,1,2,0}; submitted->objects[2]={3,33,2,1,0,3,0};
  submitted->actors[0]={1,11,1,1,0,0}; *current=*submitted; current->sequence=11; current->created=1050;
  *result=brute(*submitted); *consumer=ShadowConsumer();
  require_consumer(consumer->remember_submitted(*submitted,7)==Remember::Recorded,"remember fixture");
 };
 auto expect=[&](Decision wanted,int64_t at=1050,int64_t age=100) {
  const auto got=consumer->inspect(*result,*current,7,at,age);
  if(got!=wanted) { std::cerr << "consumer expected " << decision_name(wanted) << " got " << decision_name(got) << "\n"; throw std::runtime_error("consumer decision"); }
  ++cases;
 };
 reset(); expect(Decision::DiagnosticAccepted); expect(Decision::AlreadyConsumed);
 require_consumer(consumer->remember_submitted(*submitted,7)==Remember::ReusedBatch,"duplicate submission rejected"); ++cases;
 reset(); expect(Decision::Expired,1101); expect(Decision::AlreadyConsumed);
 reset(); expect(Decision::Future,999);
 reset(); expect(Decision::Future,1050,-1);
 reset(); current->entities=2; expect(Decision::Membership);
 reset(); current->objects[1].observation_token=23; expect(Decision::Membership); // disappeared/reappeared product observation
 reset(); current->objects[1].included=0; expect(Decision::Membership);
 reset(); current->objects[1].team=2; expect(Decision::Team);
 reset(); current->actors[0].team=2; expect(Decision::Team);
 reset(); current->objects[1].x=4; expect(Decision::Position);
 reset(); current->actors[0].z=4; expect(Decision::Position);
 reset(); current->objects[1].candidate_flag=0; expect(Decision::Attributes);
 reset(); current->sceneRevision=9; expect(Decision::SceneRevision);
 reset(); current->epoch=4; expect(Decision::Epoch);
 reset(); current->sequence=9; expect(Decision::Sequence);
 reset(); result->service_session=6; expect(Decision::Session); require_consumer(consumer->has_pending(),"wrong session retains pending"); result->service_session=7; expect(Decision::DiagnosticAccepted);
 reset(); result->sequence=9; expect(Decision::Sequence); require_consumer(consumer->has_pending(),"wrong seq retains pending"); result->sequence=10; expect(Decision::DiagnosticAccepted);
 reset(); result->epoch=2; expect(Decision::Epoch); require_consumer(consumer->has_pending(),"wrong epoch retains pending"); result->epoch=3; expect(Decision::DiagnosticAccepted);
 reset(); require_consumer(consumer->inspect(*result,*current,8,1050,100)==Decision::Session,"service restart rejects old pending"); ++cases;
 consumer->cancel_pending(); require_consumer(consumer->remember_submitted(*submitted,8)==Remember::Recorded,"new session record"); result->service_session=8; require_consumer(consumer->inspect(*result,*current,8,1050,100)==Decision::DiagnosticAccepted,"new session accepted"); ++cases;
 reset(); result->captureEndNs=201; expect(Decision::Metadata);
 reset(); result->created=999; expect(Decision::Metadata);
 reset(); result->valid=0; expect(Decision::InvalidResult);
 reset(); result->bots=2; expect(Decision::InvalidResult);
 reset(); result->neighbors[0].observation_token=99; expect(Decision::QueryIdentity);
 reset(); result->neighbors[0].team=2; expect(Decision::QueryIdentity);
 reset(); result->neighbors[0].friendTarget.index=9; expect(Decision::TargetIdentity);
 reset(); result->neighbors[0].friendTarget.observation_token=99; expect(Decision::TargetIdentity);
 reset(); result->neighbors[0].friendTarget={1,11,0,0}; expect(Decision::TargetIdentity);
 reset(); result->neighbors[0].enemyTarget={0,1,0,0}; expect(Decision::TargetIdentity);
 reset(); result->neighbors[0].enemyTarget.distanceSquared=std::numeric_limits<double>::quiet_NaN(); expect(Decision::TargetIdentity);
 reset(); result->neighbors[0].friendly=99; expect(Decision::Counts);
 reset(); result->neighbors[0].candidates=2; expect(Decision::Counts);
 reset(); current->objects[1].x=std::numeric_limits<float>::infinity(); expect(Decision::InvalidSnapshot);
 reset(); require_consumer(consumer->remember_submitted(*submitted,7)==Remember::Busy,"busy consumer retains pending"); ++cases;
 consumer->cancel_pending(); expect(Decision::NoPending);
 std::cout << "{\"scope\":\"OFFLINE_SHADOW_CONSUMER\",\"passed\":" << cases << ",\"engine_apply\":false,\"native_lifetime_proven\":false}\n";
 return cases;
}
}
