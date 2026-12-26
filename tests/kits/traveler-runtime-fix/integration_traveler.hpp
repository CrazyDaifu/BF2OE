// Preparation/loadout randomness and logging are outside this integration seam.
// CommitTraveler itself and its selection/apply/rollback path are extracted intact.
static TravelerStats CustomKitP349TravelerTrace={};
enum{TravelerOkay=0,TravelerPolicyChanged=5,TravelerNoLoadout=7,TravelerReceiveFailed=8,TravelerRetirementUnavailable=30,TravelerSelectionUnavailable=42,TravelerRollbackIncomplete=43};
static bool TravelerIdentityLive(const TravelerSwap&){return identityLive;}
static bool TravelerSwapLive(const TravelerSwap&){return identityLive&&policyLive;}
static U TravelerCarryInterface(U item,U slot){boundaryEntry();boundaryExit("query");return item&&slotOf[item]==slot?item+0x16c:0;}
static TravelerSwap readyPlan;
static TravelerTicket TravelerTickets[16]={},TravelerActive={};
static U TravelerCommittedSequence=0,TravelerIncoming=0,TravelerClass=0;
static bool TravelerCommitting=false,ReceiveBusy=false,TravelerLogArmed=false;
struct Choice{char name[64];};static Choice TravelerChoices[4]={};
struct{U kits[14];}CustomKitP349ExternalTrace={};
struct TravelerLogObject{U address;};
struct TravelerLogSnapshot{U ticket,epoch,destinationClass;TravelerLogObject actor,oldKit,oldAux;char kitName[64],primaryName[64],secondaryName[64];};
static TravelerLogSnapshot TravelerLastLog={};
static TravelerLogObject TravelerObserve(U object){return {object};}
static TravelerLogObject TravelerObserveAux(U object){return {object};}
static void TravelerLogPhase(const char*,U,U){}
static bool TravelerLive(const TravelerTicket&){return identityLive&&policyLive;}
static bool TravelerSelectLoadout(const TravelerTicket&){return true;}
static bool TravelerPrepareSwap(const TravelerTicket&,TravelerSwap& plan){plan=readyPlan;return true;}
static void fillBytes(void* p,int c,U size){std::memset(p,c,size);}
static void nameCopy(char* dst,const char*){dst[0]=0;}

// Random-pool history is outside this transaction/selection seam.
struct {U revision=0;template<class... T> void commit(T...) {}} TravelerHistory;
static U TravelerSelectedTargets[4]={};
