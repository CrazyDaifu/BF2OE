// Offline arithmetic replay of existing HUD position receipts. No D3D, process
// access, Manager, admission or device operation is linked into this program.
#include "../src/p0b/position_authority.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <limits>

namespace {
using Fields=std::map<std::string,std::string>;
struct Receipt {
    std::string session,error;
    uint32_t serial=0;
    Fields header;
    bool haveHeader=false,haveBooleans=false,boolAvailable=false;
    uint32_t boolMask=0;
    std::map<uint32_t,hudp0::Word> words;
    std::map<uint32_t,hudp0::Vec4> constants;
    hudp0::Matrix rows[3]{};
    bool haveRows[3][4]{};
    void fail(const std::string& reason){if(error.empty())error=reason;}
};
uint32_t number(const std::string& text,int base=10) {
    if(text.empty()||text[0]=='+'||text[0]=='-')throw std::runtime_error("invalid-number");
    size_t end=0;const auto value=std::stoull(text,&end,base);
    if(end!=text.size()||value>UINT32_MAX)throw std::runtime_error("number-out-of-range");
    return static_cast<uint32_t>(value);
}
uint32_t field(const Fields& fields,const char* name,int base=10) {
    const auto it=fields.find(name);
    if(it==fields.end())throw std::runtime_error(std::string("missing-field-")+name);
    return number(it->second,base);
}
bool flag(const Fields& fields,const char* name) {
    const auto value=field(fields,name);if(value>1)throw std::runtime_error(std::string("invalid-flag-")+name);
    return value!=0;
}
bool success(const Fields& fields,const char* name) {return (field(fields,name,0)&0x80000000u)==0;}
bool validSession(const std::string& value) {
    const size_t underscore=value.find('_');
    if(value.size()>64||underscore==0||underscore==std::string::npos||underscore+1==value.size())return false;
    for(size_t i=0;i<value.size();++i)if(i!=underscore&&(value[i]<'0'||value[i]>'9'))return false;
    return true;
}
float real(const std::string& token) {
    if(token.size()!=8)throw std::runtime_error("invalid-float-word");
    uint32_t word=number(token,16);float value=0;std::memcpy(&value,&word,4);return value;
}
bool finite(const hudp0::Matrix& rows) {
    for(const auto& row:rows)for(float value:row)if(!std::isfinite(value))return false;
    return true;
}
bool completeRows(const Receipt& r,unsigned matrix) {
    for(bool have:r.haveRows[matrix])if(!have)return false;
    return finite(r.rows[matrix]);
}
bool sameBits(const hudp0::Vec4& a,const hudp0::Vec4& b) {return std::memcmp(a.data(),b.data(),sizeof(a))==0;}
template<class Rows> bool equal(const Rows& original,const hudp0::Matrix& other,unsigned lanes=4) {
    for(unsigned lane=0;lane<lanes;++lane)for(unsigned c=0;c<4;++c)
        if(!std::isfinite(original[lane][c])||!std::isfinite(other[lane][c])||
           std::fabs(double(original[lane][c])-other[lane][c])>1e-6)return false;
    return true;
}
template<class Row> void printRow(const Row& row) {
    std::cout<<'[';for(unsigned i=0;i<4;++i){if(i)std::cout<<',';std::cout<<row[i];}std::cout<<']';
}
void readDetail(Receipt& r,const std::string& kind,const Fields& fields,const std::vector<std::string>& payload) {
    if(kind=="hud_applied_position/v1") {
        if(r.haveHeader){r.fail("duplicate-receipt-header");return;}
        r.header=fields;r.haveHeader=true;
        if(field(fields,"words")>4096||field(fields,"constants")>256)r.fail("capture-limit-exceeded");
    }else if(kind=="hud_position_rows/v1") {
        const auto matrix=fields.find("matrix");
        if(matrix==fields.end())throw std::runtime_error("missing-matrix");
        const unsigned m=matrix->second=="native"?0:matrix->second=="selected"?1:matrix->second=="bound"?2:3;
        const uint32_t row=field(fields,"row");
        if(m>=3||row>=4||payload.size()!=4)throw std::runtime_error("invalid-matrix-row");
        hudp0::Vec4 values{};for(unsigned i=0;i<4;++i)values[i]=real(payload[i]);
        if(r.haveRows[m][row]&&!sameBits(r.rows[m][row],values))r.fail("conflicting-matrix-row");
        r.rows[m][row]=values;r.haveRows[m][row]=true;
    }else if(kind=="hud_shader_words/v1") {
        const uint32_t offset=field(fields,"offset");
        if(payload.empty()||payload.size()>16||offset>=4096||payload.size()>4096-offset)
            throw std::runtime_error("invalid-shader-word-range");
        for(size_t i=0;i<payload.size();++i){
            if(payload[i].size()!=8)throw std::runtime_error("invalid-shader-word");
            const auto value=number(payload[i],16);const uint32_t at=offset+static_cast<uint32_t>(i);
            const auto old=r.words.find(at);
            if(old!=r.words.end()&&old->second!=value)r.fail("conflicting-shader-word");
            r.words[at]=value;
        }
    }else if(kind=="hud_shader_constant/v1") {
        const uint32_t index=field(fields,"register");
        if(index>=256||payload.size()!=4)throw std::runtime_error("invalid-shader-constant");
        hudp0::Vec4 values{};for(unsigned i=0;i<4;++i)values[i]=real(payload[i]);
        const auto old=r.constants.find(index);
        if(old!=r.constants.end()&&!sameBits(old->second,values))r.fail("conflicting-shader-constant");
        r.constants[index]=values;
    }else if(kind=="hud_shader_booleans/v1") {
        const auto mask=field(fields,"mask",0);const bool available=flag(fields,"available");
        if(mask>65535)throw std::runtime_error("invalid-boolean-mask");
        if(r.haveBooleans&&(mask!=r.boolMask||available!=r.boolAvailable))r.fail("conflicting-booleans");
        r.boolMask=mask;r.boolAvailable=available;r.haveBooleans=true;
    }
}
void report(const Receipt& r) {
    std::string reason=r.error,nativeComparison="unknown",selectedComparison="unknown",xyComparison="unknown",boundReadback="unknown";
    std::string boundReason="unavailable";
    std::array<std::array<double,4>,4> original{};bool replayed=false;
    try {
        if(!r.haveHeader)throw std::runtime_error("missing-receipt-header");
        if(completeRows(r,1)&&completeRows(r,2)&&flag(r.header,"boundObserved")&&success(r.header,"boundHr")) {
            const bool values=std::memcmp(r.rows[1].data(),r.rows[2].data(),sizeof(hudp0::Matrix))==0;
            const bool shader=flag(r.header,"shaderMatched"),constants=flag(r.header,"constantsMatched");
            boundReadback=values&&shader&&constants?"match":"mismatch";
            boundReason=values?(shader?(constants?"observed":"constant-flag-mismatch"):"shader-mismatch"):"constant-values-mismatch";
        }
        if(!reason.empty())throw std::runtime_error(reason);
        if(!flag(r.header,"originalCaptured"))throw std::runtime_error("original-capture-unavailable");
        if(!completeRows(r,0)||!completeRows(r,1))throw std::runtime_error("native-or-selected-rows-incomplete-or-nonfinite");
        const uint32_t wordCount=field(r.header,"words"),constantCount=field(r.header,"constants");
        if(wordCount<2||wordCount>4096||constantCount==0||constantCount>256)throw std::runtime_error("invalid-capture-size");
        if(r.words.size()!=wordCount)throw std::runtime_error("shader-words-incomplete");
        std::vector<hudp0::Word> words(wordCount);
        for(uint32_t i=0;i<wordCount;++i){const auto at=r.words.find(i);if(at==r.words.end())throw std::runtime_error("shader-words-incomplete");words[i]=at->second;}
        hudp0::Caps caps;caps.constants=constantCount;caps.slots=32768;
        const auto program=hudp0::inspect(words,caps);
        std::vector<hudp0::Vec4> constants(constantCount);
        for(unsigned i=0;i<256;++i)if(program.constants[i]) {
            const auto found=r.constants.find(i);
            if(found==r.constants.end())throw std::runtime_error("missing-static-constant-c"+std::to_string(i));
            constants[i]=found->second;
        }
        for(const auto& entry:r.constants)if(entry.first>=constantCount)throw std::runtime_error("constant-outside-captured-limit");
        bool needsBooleans=false;for(bool used:program.booleans)needsBooleans=needsBooleans||used;
        const bool booleansAvailable=r.haveBooleans&&r.boolAvailable&&flag(r.header,"booleansCaptured");
        if(needsBooleans&&!booleansAvailable)throw std::runtime_error("required-boolean-snapshot-unavailable");
        std::array<int,16> booleans{};for(unsigned i=0;i<16;++i)booleans[i]=(r.boolMask&(1u<<i))?1:0;
        // These are local evaluator preconditions ONLY. This does not construct
        // a game receipt, install a hook, or authorize a draw. The existing
        // affine engine rejects nonaffine POSITION and native Y/Z/W mismatch.
        hudp0::Contract arithmetic;
        arithmetic.confirmedHudDraw=true;arithmetic.unchangedFloat3Position=true;
        arithmetic.unshiftedCenterRole=true;arithmetic.finalCommitCompleted=true;
        arithmetic.pureDevice=false;arithmetic.target=r.rows[0];
        const auto evaluated=hudp0::rewrite(words,constants,arithmetic,caps,booleansAvailable?&booleans:nullptr);
        original=evaluated.originalPosition;replayed=true;
        nativeComparison=equal(original,r.rows[0])?"equal":"different";
        selectedComparison=equal(original,r.rows[1])?"equal":"different";
        xyComparison=equal(original,r.rows[1],2)?"equal":"different";
        reason="affine-arithmetic-only";
    }catch(const hudp0::Error& e){
        // The affine engine's final semantic checks have no instruction offset;
        // Error defaults it to zero. Do not report that as a failure at token 0.
        reason=std::string(e.what())+(e.offset?"@word"+std::to_string(e.offset):"@word=unavailable");
    }
     catch(const std::exception& e){reason=e.what();}
    std::cout<<"session="<<r.session<<" receipt="<<r.serial;
    const auto kind=r.header.find("kind"),map=r.header.find("mapScope");
    std::cout<<" kind="<<(kind==r.header.end()?"unknown":kind->second)
             <<" mapScope="<<(map==r.header.end()?"unknown":map->second)<<" originalX=";
    if(replayed)printRow(original[0]);else std::cout<<"unknown";
    std::cout<<" selectedX=";if(completeRows(r,1))printRow(r.rows[1][0]);else std::cout<<"unknown";
    std::cout<<" boundX=";if(completeRows(r,2))printRow(r.rows[2][0]);else std::cout<<"unknown";
    std::cout<<" original-vs-native="<<nativeComparison<<" original-vs-selected="<<selectedComparison
             <<" original-xy-vs-selected="<<xyComparison
             <<" boundReadback="<<boundReadback<<" boundReason="<<boundReason<<" reason="<<reason
             <<" positionChange="<<(selectedComparison=="equal"?"none":xyComparison=="equal"?"zw-only":xyComparison=="different"?"xy":"unknown")<<'\n';
}
} // namespace
int main(int argc,char** argv) {
    if(argc!=2){std::cerr<<"Usage: applied_position_replay HUD-product-log\n";return 2;}
    std::ifstream input(argv[1]);if(!input){std::cerr<<"Cannot read input log.\n";return 2;}
    std::map<std::pair<std::string,uint32_t>,Receipt> receipts;size_t orphanErrors=0;
    std::string line;
    while(std::getline(input,line)) {
        std::istringstream in(line);std::string kind,token;in>>kind;
        if(kind!="hud_applied_position/v1"&&kind!="hud_position_rows/v1"&&kind!="hud_shader_words/v1"&&
           kind!="hud_shader_constant/v1"&&kind!="hud_shader_booleans/v1")continue;
        Receipt* current=nullptr;
        try {
            if(line.size()>16384)throw std::runtime_error("oversize-receipt-line");
            Fields fields;std::vector<std::string> payload;
            while(in>>token){const auto at=token.find('=');if(at==std::string::npos)payload.push_back(token);
                else if(!fields.emplace(token.substr(0,at),token.substr(at+1)).second)throw std::runtime_error("duplicate-field");}
            const auto session=fields.find("session");
            if(session==fields.end()||!validSession(session->second))throw std::runtime_error("invalid-session");
            const uint32_t serial=field(fields,"receipt");
            const auto key=std::make_pair(session->second,serial);
            if(receipts.size()>=4096&&receipts.find(key)==receipts.end())throw std::runtime_error("receipt-count-limit");
            auto& r=receipts[key];current=&r;r.session=session->second;r.serial=serial;
            readDetail(r,kind,fields,payload);
        }catch(const std::exception& e){if(current)current->fail(e.what());else ++orphanErrors;}
    }
    if(input.bad()){std::cerr<<"Input read failed.\n";return 2;}
    std::cout<<std::setprecision(9)<<"Offline arithmetic only; no game admission, device calls, or visual acceptance.\n";
    for(const auto& receipt:receipts)report(receipt.second);
    if(orphanErrors)std::cout<<"unassociatedMalformedLines="<<orphanErrors<<" (not attributed to any receipt)\n";
    if(receipts.empty()){std::cerr<<"No attributable position receipts found.\n";return 1;}
    return 0;
}
