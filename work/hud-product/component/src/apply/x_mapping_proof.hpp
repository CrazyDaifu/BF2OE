#pragma once
#include "../p0b/position_authority.hpp"
namespace hudapply {
// A small structural proof, not a shader executor or an intent classifier.
// The draw policy already owns replacement of the projection. Before that
// projection, permit unchanged POSITION with only proportional X scaling.
// Unknown PRE-projection translations, XY mixing and POSITION-controlled
// selection stay native. A uniform projection itself can contain any XY/Z/W
// coefficients: replacing that projection belongs to Admission, not this proof.
namespace xproof {
enum class Shape { Unknown, Uniform, SelectedScalar, X, ScaledX, Y, Z, Projected };
struct Value {
    Shape shape=Shape::Unknown;unsigned id=0,projection=0;bool position=false,literal=false;double number=0;
};
using Vector=std::array<Value,4>;
struct State {std::array<Vector,32> temps{};std::array<Vector,12> outputs{};};
class Proof {
    const std::vector<hudp0::Word>& words_;const hudp0::Program& program_;
    std::array<Vector,256> constants_{};unsigned serial_=1000;
    Value value(Shape shape,bool position=false) {Value v;v.shape=shape;v.position=position;v.id=++serial_;return v;}
    Value literal(double n) {if(!std::isfinite(n))return {};auto v=value(Shape::Uniform);v.literal=true;v.number=n;return v;}
    static bool uniform(Value v){return v.id&&v.shape==Shape::Uniform;}
    static bool scalar(Value v){return uniform(v)||(v.id&&v.shape==Shape::SelectedScalar);}
    static bool x(Value v){return v.id&&(v.shape==Shape::X||v.shape==Shape::ScaledX);}
    static bool zero(Value v){return v.id&&v.literal&&v.number==0;}
    static bool one(Value v){return v.id&&v.literal&&v.number==1;}
    static bool same(Value a,Value b){return a.id==b.id||(a.id&&b.id&&a.literal&&b.literal&&a.number==b.number);}
    Value unknown(Value a,Value b={}){return a.id?value(Shape::Unknown,a.position||b.position):Value{};}
    Value negate(Value a) {
        if(!a.id)return {};if(a.literal)return literal(-a.number);
        if(uniform(a)||a.shape==Shape::SelectedScalar)return value(a.shape);
        if(x(a))return value(Shape::ScaledX,true);
        if(a.shape==Shape::Projected){auto v=value(Shape::Projected,true);v.projection=a.projection;return v;}
        return unknown(a);
    }
    Value add(Value a,Value b) {
        if(!a.id||!b.id)return {};
        if(zero(a))return b;if(zero(b))return a;
        if(uniform(a)&&uniform(b))return a.literal&&b.literal?literal(a.number+b.number):value(Shape::Uniform);
        return unknown(a,b);
    }
    Value multiply(Value a,Value b) {
        if(!a.id||!b.id)return {};
        if(zero(a)||zero(b))return literal(0);if(one(a))return b;if(one(b))return a;
        if(uniform(a)&&uniform(b))return a.literal&&b.literal?literal(a.number*b.number):value(Shape::Uniform);
        if(scalar(a)&&!scalar(b))std::swap(a,b);
        if(scalar(b)&&x(a))return value(Shape::ScaledX,true);
        if(scalar(b)&&a.shape==Shape::Projected){auto v=value(Shape::Projected,true);v.projection=a.projection;return v;}
        return unknown(a,b);
    }
    Value choose(Value a,Value b,bool positionCondition) {
        if(!a.id||!b.id)return {};if(same(a,b))return a;
        if(!positionCondition){
            if(x(a)&&x(b))return value(Shape::ScaledX,true);
            if(a.shape==Shape::Projected&&b.shape==Shape::Projected&&a.projection&&a.projection==b.projection){
                auto v=value(Shape::Projected,true);v.projection=a.projection;return v;
            }
            if(scalar(a)&&scalar(b))return value(Shape::SelectedScalar);
        }
        return value(Shape::Unknown,positionCondition||a.position||b.position);
    }
    Value read(hudp0::Word s,unsigned lane,const State& state) {
        using namespace hudp0;const unsigned t=type(s),n=number(s),c=(s>>(16+2*lane))&3;Value v;
        if(t==0)v=state.temps[n][c];
        else if(t==2)v=constants_[n][c];
        else if(n==unsigned(program_.positionInput)){
            if(c==3)v=literal(1); // Admitted unchanged FLOAT3 supplies w=1.
            else {v=value(c==0?Shape::X:c==1?Shape::Y:Shape::Z,true);v.id=1+c;}
        }else {v=value(Shape::Unknown);v.id=10+n*4+c;}
        const unsigned modifier=(s>>24)&15;
        if(modifier==11||modifier==12){
            if(v.literal)v=literal(std::fabs(v.number));
            else if(uniform(v))v=value(Shape::Uniform);
            else v=unknown(v);
        }
        if(modifier==1||modifier==12)v=negate(v);
        return v;
    }
    Value dot(hudp0::Word left,hudp0::Word right,unsigned n,const State& state) {
        Vector a{},b{};bool allUniform=true,defined=true,pos=false;
        for(unsigned j=0;j<n;++j){a[j]=read(left,j,state);b[j]=read(right,j,state);
            defined&=a[j].id&&b[j].id;allUniform&=uniform(a[j])&&uniform(b[j]);pos|=a[j].position||b[j].position;}
        if(!defined)return {};if(allUniform)return value(Shape::Uniform);
        auto projection=[&](const Vector& p,const Vector& c){
            if(!x(p[0])||p[1].shape!=Shape::Y||p[2].shape!=Shape::Z||(n==4&&!one(p[3])))return false;
            for(unsigned j=0;j<n;++j)if(!uniform(c[j]))return false;
            return true;
        };
        if(projection(a,b)||projection(b,a)){auto v=value(Shape::Projected,true);v.projection=v.id;return v;}
        return value(Shape::Unknown,pos);
    }
    void evaluate(State& state,size_t begin,size_t end) {
        using namespace hudp0;
        for(size_t i=begin;i<end;++i){const auto& ins=program_.instructions[i];const auto code=ins.opcode;const auto at=ins.at;
            if(code==0||code==31||code==81)continue;
            if(code==40||code==41){
                const auto left=code==41?read(words_[at+1],0,state):literal(0);
                const auto right=code==41?read(words_[at+2],0,state):literal(0);
                const bool conditionPosition=code==41&&(!left.id||!right.id||left.position||right.position);
                State a=state,b=state;
                evaluate(a,i+1,ins.alternative?ins.alternative:ins.end);
                if(ins.alternative)evaluate(b,ins.alternative+1,ins.end);
                for(unsigned r=0;r<32;++r)for(unsigned c=0;c<4;++c)state.temps[r][c]=choose(a.temps[r][c],b.temps[r][c],conditionPosition);
                for(unsigned r=0;r<12;++r)for(unsigned c=0;c<4;++c)state.outputs[r][c]=choose(a.outputs[r][c],b.outputs[r][c],conditionPosition);
                i=ins.end;continue;
            }
            if(code==42||code==43)continue;
            const Word destination=words_[at+1];const unsigned mask=(destination>>16)&15;Vector computed{};
            for(unsigned lane=0;lane<4;++lane)if(mask&(1u<<lane)){
                Value v,a,b;
                if(code==8||code==9||matrixOp(code)){
                    const Word rhs=matrixOp(code)?src(2,number(words_[at+3])+lane):words_[at+3];
                    v=dot(words_[at+2],rhs,code==8?3:code==9?4:matrixColumns(code),state);
                }else{
                    const bool scalarSource=code==6||code==7||code==14||code==15;
                    a=read(words_[at+2],scalarSource?0:lane,state);
                    b=ins.args>=3?read(words_[at+3],lane,state):literal(0);
                    if(code==1)v=a;
                    else if(code==2)v=add(a,b);
                    else if(code==3)v=add(a,negate(b));
                    else if(code==4)v=add(multiply(a,b),read(words_[at+4],lane,state));
                    else if(code==5)v=multiply(a,b);
                    else if(code==18){const auto c=read(words_[at+4],lane,state);
                        v=!a.id||!b.id||!c.id?Value{}:zero(a)?c:one(a)?b:choose(b,c,a.position);}
                    else if(code==35){v=a.literal?literal(std::fabs(a.number)):uniform(a)?value(Shape::Uniform):unknown(a);}
                    else v=(a.id&&b.id)?value(uniform(a)&&uniform(b)?Shape::Uniform:Shape::Unknown,a.position||b.position):Value{};
                }
                if(destination&0x00100000u){
                    if(v.literal)v=literal(std::fmax(0.,std::fmin(1.,v.number)));
                    else if(!uniform(v))v=unknown(v);
                }
                computed[lane]=v;
            }
            auto& output=type(destination)==0?state.temps[number(destination)]:state.outputs[outputIndex(program_,destination)];
            for(unsigned lane=0;lane<4;++lane)if(mask&(1u<<lane))output[lane]=computed[lane];
        }
    }
public:
    Proof(const std::vector<hudp0::Word>& words,const hudp0::Program& program):words_(words),program_(program){
        for(auto& vector:constants_)for(auto& v:vector)v=value(Shape::Uniform);
        for(const auto& ins:program_.instructions)if(ins.opcode==81){
            for(unsigned lane=0;lane<4;++lane){float f;std::memcpy(&f,&words_[ins.at+2+lane],4);constants_[hudp0::number(words_[ins.at+1])][lane]=literal(f);}
        }
    }
    bool proven(){State state;evaluate(state,0,program_.instructions.size());
        const auto& position=state.outputs[program_.positionOutput];
        return (x(position[0])||position[0].shape==Shape::Projected)&&position[1].id&&position[2].id&&position[3].id;
    }
};
} // namespace xproof
inline bool proportionalXMapping(const std::vector<hudp0::Word>& words,const hudp0::Program& program) {
    // This proves the pre-projection input shape only. It neither recognizes
    // native matrix bindings nor grants draw/coverage/layout authority.
    return xproof::Proof(words,program).proven();
}
} // namespace hudapply
