#pragma once
#include "bbstd.h"
namespace juce{
template<class T> constexpr BBI T jlimit(T l,T h,T v){return v<l?l:(h<v?h:v);} template<class T> constexpr BBI T jmin(T a,T b){return b<a?b:a;} template<class T> constexpr BBI T jmax(T a,T b){return a<b?b:a;}
template<class T> struct MathConstants{static constexpr T pi=3.14159265f,twoPi=6.28318531f,halfPi=1.57079633f;};
BBI bool approximatelyEqual(float a,float b){float d=std::abs(a-b);return d<=1.17549435e-38f||d<=1.1920929e-7f*std::max(std::abs(a),std::abs(b));}
template<class T> struct AudioBuffer{std::vector<float> c[2];int getNumChannels()const{return 2;}int getNumSamples()const{return (int)c[0].size();}
 void setSize(int,int n,bool=false,bool=false,bool=false){for(auto&x:c)x.assign((size_t)n,0.f);} void clear(){for(auto&x:c)std::fill(x.begin(),x.end(),0.f);}
 auto getWritePointer(int i){return c[i].begin();}
 BBI void setSample(int ch,int i,float v){c[ch][(size_t)i]=v;} BBI float getSample(int ch,int i)const{return c[ch][(size_t)i];}};
template<class F> class SmoothedValue{F cur=0,target=0,step=0;int countdown=0,steps=0;public:
 bool isSmoothing()const{return countdown>0;} F getCurrentValue()const{return cur;} F getTargetValue()const{return target;}
 void setCurrentAndTargetValue(F v){target=cur=v;countdown=0;}
 void reset(double sr,double s){steps=(int)(s*sr+.001f);setCurrentAndTargetValue(target);}
 void setTargetValue(F v){if(approximatelyEqual(v,target))return;if(steps<=0){setCurrentAndTargetValue(v);return;}target=v;countdown=steps;step=(target-cur)/(F)countdown;}
 F getNextValue(){if(!isSmoothing())return target;--countdown;if(isSmoothing())cur+=step;else cur=target;return cur;}
};BBI bool exactlyEqual(float a,float b){return a==b;}
class Random{uint64_t seed=1;public:Random(){}explicit Random(int64_t s):seed((uint64_t)s){}void setSeed(int64_t s){seed=(uint64_t)s;}
 int nextInt(){seed=(seed*0x5deece66dULL+11)&0xffffffffffffULL;return (int)(seed>>16);}
 float nextFloat(){return (float)((uint32_t)nextInt()>>8)*(1.f/16777216.f);}};
}
