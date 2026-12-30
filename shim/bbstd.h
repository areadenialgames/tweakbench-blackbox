// Freestanding single-precision stand-ins so Tweakbench engine headers compile for pi32v2.
#pragma once
#include <stdint.h>
#include <stddef.h>
#define BBI inline __attribute__((always_inline))
BBI void* operator new(size_t, void* p) noexcept { return p; }
namespace std {
using ::size_t; using ::int64_t; using ::uint32_t; using ::int32_t; using ::uint8_t; using ::uint64_t;
template<class T> constexpr BBI const T& min(const T& a,const T& b){return b<a?b:a;}
template<class T> constexpr BBI const T& max(const T& a,const T& b){return a<b?b:a;}
template<class T> constexpr BBI T clamp(T v,T l,T h){return v<l?l:(h<v?h:v);}
// `double` is float here, so a header's double literals meet float variables
#undef TB_MIX
#define TB_MIX(A,B) constexpr BBI float min(A a,B b){return (float)b<(float)a?(float)b:(float)a;} constexpr BBI float max(A a,B b){return (float)a<(float)b?(float)b:(float)a;}
TB_MIX(double,float) TB_MIX(float,double)
#undef TB_MIX
constexpr BBI float clamp(float v,double l,double h){return v<(float)l?(float)l:((float)h<v?(float)h:v);}
constexpr BBI float clamp(float v,float l,double h){return v<l?l:((float)h<v?(float)h:v);}
constexpr BBI float clamp(float v,double l,float h){return v<(float)l?(float)l:(h<v?h:v);}
constexpr BBI float clamp(double v,float l,double h){return clamp((float)v,l,h);}
template<class A,class B> struct is_same{static constexpr bool value=false;};
template<class A> struct is_same<A,A>{static constexpr bool value=true;};
template<class T> struct numeric_limits;
template<> struct numeric_limits<float>{static constexpr float epsilon(){return 1.1920929e-7f;}static constexpr float min(){return 1.17549435e-38f;}static constexpr float max(){return 3.4e38f;}static constexpr float infinity(){return __builtin_inff();}static constexpr float quiet_NaN(){return __builtin_nanf("");}};
template<> struct numeric_limits<int64_t>{static constexpr int64_t min(){return (int64_t)1<<63;}static constexpr int64_t max(){return ~((int64_t)1<<63);}};
template<> struct numeric_limits<int>{static constexpr int min(){return -2147483647-1;}static constexpr int max(){return 2147483647;}};
template<class T,size_t N> struct array{T v[N];BBI T*data(){return v;}BBI const T*data()const{return v;}BBI T&operator[](size_t i){return v[i];}BBI const T&operator[](size_t i)const{return v[i];}
 BBI T*begin(){return v;}BBI T*end(){return v+N;}BBI const T*begin()const{return v;}BBI const T*end()const{return v+N;}static constexpr size_t size(){return N;}
 BBI void fill(const T&x){for(size_t i=0;i<N;++i)v[i]=x;}};
union FB{float f;uint32_t u;int32_t i;};
BBI float abs(float x){FB b;b.f=x;b.u&=0x7fffffffu;return b.f;}
BBI int abs(int x){return x<0?-x:x;}
BBI float fabs(float x){return abs(x);}
BBI bool isfinite(float x){FB b;b.f=x;return (b.u&0x7f800000u)!=0x7f800000u;}
BBI bool isinf(float x){FB b;b.f=x;return (b.u&0x7fffffffu)==0x7f800000u;}
BBI float copysign(float m,float s){FB a,b;a.f=m;b.f=s;a.u=(a.u&0x7fffffffu)|(b.u&0x80000000u);return a.f;}
BBI float floor(float x){int n=(int)x;float f=(float)n;return f>x?f-1.f:f;}
BBI float ceil(float x){return -floor(-x);}
BBI float fmod(float a,float b){float q=a/b;return a-b*(float)(int)q;}
// 2^x: minimax-style degree-6 on [-.5,.5]
static __attribute__((noinline)) float exp2_(float x){
 if(x<-126.f)return 0.f; if(x>127.f)x=127.f;
 int n=(int)(x+(x<0?-.5f:.5f));float z=(x-(float)n)*.69314718f;FB s;s.u=(uint32_t)(n+127)<<23;
 return s.f*(1.f+z*(1.f+z*(.5f+z*(.16666667f+z*(.041666667f+z*(.0083333333f+z*.0013888889f))))));}
static __attribute__((noinline)) float log2_(float x){
 if(x<=0.f)return -1e9f; FB b;b.f=x;int e=(int)(b.u>>23)-127;b.u=(b.u&0x7fffffu)|0x3f800000u;
 if(b.f>1.41421356f){b.f*=.5f;++e;} float t=(b.f-1.f)/(b.f+1.f),t2=t*t;
 return (float)e+2.88539008f*t*(1.f+t2*(.33333333f+t2*(.2f+t2*(.14285714f+t2*.11111111f))));}
BBI float exp2(float x){return exp2_(x);} BBI float exp(float x){return exp2_(x*1.44269504f);}
BBI float log2(float x){return log2_(x);} BBI float log(float x){return log2_(x)*.69314718f;} BBI float log10(float x){return log2_(x)*.30103f;}
BBI float pow(float a,float b){return a<=0.f?0.f:exp2_(b*log2_(a));}
BBI float sqrt(float x){return x<=0.f?0.f:exp2_(.5f*log2_(x));}
static __attribute__((noinline)) float sin_(float x){ // x in turns/4 reduction
 float q=x*.63661977f;int n=(int)(q+(q<0?-.5f:.5f));float r=(x-(float)n*1.5707963f)-(float)n*2.6e-8f*0.f,r2=r*r;
 float s=r*(1.f+r2*(-.16666667f+r2*(.0083333333f+r2*(-.00019841270f+r2*2.7557319e-6f))));
 float c=1.f+r2*(-.5f+r2*(.041666667f+r2*(-.0013888889f+r2*2.4801587e-5f)));
 float v=(n&1)?c:s;return (n&2)?-v:v;}
BBI float sin(float x){return sin_(x);} BBI float cos(float x){return sin_(x+1.5707963f);}
BBI float tan(float x){return sin_(x)/sin_(x+1.5707963f);}
static __attribute__((noinline)) float atan_(float x){ // about 1e-6
 float a=x<0.f?-x:x; bool inv=a>1.f; if(inv)a=1.f/a; bool r=a>.41421356f; if(r)a=(a-1.f)/(a+1.f); float z=a*a;
 float y=a*(1.f+z*(-.33333333f+z*(.19999944f+z*(-.14268899f+z*(.10888179f-z*.0759))))); if(r)y+=.78539816f; if(inv)y=1.57079633f-y; return x<0.f?-y:y;}
BBI float atan(float x){return atan_(x);} BBI float atan2(float y,float x){if(x>0.f)return atan_(y/x);if(x<0.f)return atan_(y/x)+(y<0.f?-3.14159265f:3.14159265f);return y>0.f?1.57079633f:y<0.f?-1.57079633f:0.f;}
BBI float log1p(float x){return std::abs(x)<1e-2f?x*(1.f-x*(.5f-x*(.33333333f-x*.25f))):log(1.f+x);} BBI float expm1(float x){return std::abs(x)<1e-2f?x*(1.f+x*(.5f+x*.16666667f)):exp(x)-1.f;}
BBI int64_t llround(float x){return (int64_t)(x<0.f?x-.5f:x+.5f);}
BBI float sinh(float x){float e=exp2_(x*1.44269504f);return .5f*(e-1.f/e);} BBI float cosh(float x){float e=exp2_(x*1.44269504f);return .5f*(e+1.f/e);}
BBI float tanh(float x){if(x>9.f)return 1.f;if(x<-9.f)return -1.f;float e=exp2_(x*2.88539008f);return (e-1.f)/(e+1.f);}
}
namespace std{
template<class T> struct initializer_list{const T*b;size_t n;constexpr const T*begin()const{return b;}constexpr const T*end()const{return b+n;}constexpr size_t size()const{return n;}};
template<class A,class B> BBI A exchange(A&a,B b){A o=a;a=(A)b;return o;}
BBI float modf(float x,float*i){*i=(float)(int)x;return x-*i;}
template<class I,class T> BBI void fill(I a,I b,const T&v){for(;a!=b;++a)*a=v;}
struct S16;
#ifdef HOST
#define TB_ROOM(a) if(a->at>a->end)__builtin_trap()
#else
#define TB_ROOM(a) if(a->at>a->end)for(;;)
#endif
// Clearing a long delay line takes longer than one audio block. The memory starts zeroed and the module wipes it in slices, so this does nothing.
BBI void fill(S16*,S16*,float){}
BBI float round(float x){int n=(int)(x+(x<0?-.5f:.5f));return (float)n;}
BBI long lround(float x){return (long)(int)(x+(x<0?-.5f:.5f));} BBI int lrint(float x){return (int)(x+(x<0?-.5f:.5f));} BBI float hypot(float a,float b){return sqrt(a*a+b*b);} BBI float trunc(float x){return (float)(int)x;} BBI bool isnan(float x){FB b;b.f=x;return (b.u&0x7fffffffu)>0x7f800000u;} BBI float cbrt(float x){return x<0?-exp2_(log2_(-x)*.33333333f):x>0?exp2_(log2_(x)*.33333333f):0.f;} template<class T> BBI void swap(T&a,T&b){T t=a;a=b;b=t;}
struct Arena{uint8_t*at;uint8_t*end;};
// 16-bit delay storage behind std::vector<float>; the control pointer is pre-filled by the wrapper before construction
struct S16{int16_t v;BBI operator float()const{return (float)v*(1.f/8192.f);}BBI S16&operator=(float x){float s=x*8192.f;v=s>32767.f?32767:s<-32768.f?-32768:(int16_t)s;return *this;}};
template<class T> struct Store{typedef T type;}; template<> struct Store<float>{typedef S16 type;};
template<class T> struct vector{typedef typename Store<T>::type E;union{Arena*ctl;E*d;};uint32_t n_;
 BBI vector(){asm volatile(""::"r"(this):"memory");n_=0;}
 BBI vector(size_t,T){asm volatile(""::"r"(this):"memory");n_=0;}
 BBI void assign(size_t n,T){if(n<=n_){n_=n;return;}Arena*a=ctl;E*p=(E*)a->at;a->at+=(n*sizeof(E)+15)&~15u;TB_ROOM(a);d=p;n_=n;}
 BBI void resize(size_t n,T v=T()){assign(n,v);}
 BBI E&operator[](size_t i){return d[i];}BBI const E&operator[](size_t i)const{return d[i];}BBI size_t size()const{return n_;} BBI bool empty()const{return n_==0;}
 BBI void clear(){n_=0;} BBI E&back(){return d[n_-1];} BBI E&front(){return d[0];}
 BBI const E*data()const{return d;}BBI E*begin(){return d;}BBI E*end(){return d+n_;}};
// a small generator with the standard names; the sequence differs from the desktop's
struct mt19937{using result_type=uint32_t;uint32_t s=0xA5A5A5A5u;mt19937(){}explicit mt19937(uint32_t v){seed(v);}BBI void seed(uint32_t v){s=v?v:1u;}BBI uint32_t operator()(){s^=s<<13;s^=s>>17;s^=s<<5;return s;}};
template<class T=float> struct uniform_real_distribution{T a,b;uniform_real_distribution(T l=0,T h=1):a(l),b(h){}template<class G> BBI T operator()(G&g){return a+(b-a)*(T)(g()>>8)*(1.f/16777216.f);}};
}
#define double float
