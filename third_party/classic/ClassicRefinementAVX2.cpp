#include <immintrin.h>
#include <cstdint>
#include "ClassicRefinementDispatch.h"
#include <cstddef>
#include <algorithm>
namespace skellytune::classic {
// Return the first unprocessed lag. Every lag retains its original double
// accumulation order; separate ring chunks avoid masked indexing per sample.
int refineAvx(const float* mono,uint64_t mask,int64_t n,int lo,int hi,int w,bool yin,double* out) noexcept {
 int L=lo;
 for(;L+15<=hi;L+=16){
  __m256d ac0=_mm256_setzero_pd(),ac1=ac0,ac2=ac0,ac3=ac0,m0=ac0,m1=ac0,m2=ac0,m3=ac0;
  const auto step=[&](double av,__m128 x0,__m128 x1,__m128 x2,__m128 x3){
   const auto b0=_mm256_cvtps_pd(x0),b1=_mm256_cvtps_pd(x1),b2=_mm256_cvtps_pd(x2),b3=_mm256_cvtps_pd(x3);
   const auto va=_mm256_set1_pd(av),aa=_mm256_set1_pd(av*av);
   ac0=_mm256_add_pd(ac0,_mm256_mul_pd(va,b0));ac1=_mm256_add_pd(ac1,_mm256_mul_pd(va,b1));ac2=_mm256_add_pd(ac2,_mm256_mul_pd(va,b2));ac3=_mm256_add_pd(ac3,_mm256_mul_pd(va,b3));
   m0=_mm256_add_pd(m0,_mm256_add_pd(aa,_mm256_mul_pd(b0,b0)));m1=_mm256_add_pd(m1,_mm256_add_pd(aa,_mm256_mul_pd(b1,b1)));m2=_mm256_add_pd(m2,_mm256_add_pd(aa,_mm256_mul_pd(b2,b2)));m3=_mm256_add_pd(m3,_mm256_add_pd(aa,_mm256_mul_pd(b3,b3)));
  };
  int offset=0;
  while(offset<w){
   const auto head=(uint64_t(n)-uint64_t(offset))&mask,tail=(uint64_t(n)-uint64_t(offset)-uint64_t(L+15))&mask;
   if(tail+15>mask){
    const auto b=[&](int j){return mono[(tail+uint64_t(j))&mask];};
    step(mono[head],_mm_set_ps(b(3),b(2),b(1),b(0)),_mm_set_ps(b(7),b(6),b(5),b(4)),_mm_set_ps(b(11),b(10),b(9),b(8)),_mm_set_ps(b(15),b(14),b(13),b(12)));++offset;continue;
   }
   const int chunk=int(std::min<uint64_t>(uint64_t(w-offset),std::min(head+1,tail+1)));
   const float* a=mono+head;const float* b=mono+tail;
   for(int i=0;i<chunk;++i)step(a[-i],_mm_loadu_ps(b-i),_mm_loadu_ps(b-i+4),_mm_loadu_ps(b-i+8),_mm_loadu_ps(b-i+12));
   offset+=chunk;
  }
  alignas(32) double ac[16],m[16];_mm256_store_pd(ac,ac0);_mm256_store_pd(ac+4,ac1);_mm256_store_pd(ac+8,ac2);_mm256_store_pd(ac+12,ac3);_mm256_store_pd(m,m0);_mm256_store_pd(m+4,m1);_mm256_store_pd(m+8,m2);_mm256_store_pd(m+12,m3);
  for(int k=0;k<16;++k){int j=15-k;out[L+k-lo]=yin?-(m[j]-2.*ac[j]):(m[j]>1e-12?2.*ac[j]/m[j]:0.);}
 }
 for(;L+7<=hi;L+=8){
  __m256d ac0=_mm256_setzero_pd(),ac1=ac0,m0=ac0,m1=ac0;
  const auto step=[&](double av,__m128 x0,__m128 x1){
   const auto b0=_mm256_cvtps_pd(x0),b1=_mm256_cvtps_pd(x1);
   const auto va=_mm256_set1_pd(av),aa=_mm256_set1_pd(av*av);
   ac0=_mm256_add_pd(ac0,_mm256_mul_pd(va,b0));ac1=_mm256_add_pd(ac1,_mm256_mul_pd(va,b1));
   m0=_mm256_add_pd(m0,_mm256_add_pd(aa,_mm256_mul_pd(b0,b0)));m1=_mm256_add_pd(m1,_mm256_add_pd(aa,_mm256_mul_pd(b1,b1)));
  };
  int offset=0;
  while(offset<w){
   const auto head=(uint64_t(n)-uint64_t(offset))&mask,tail=(uint64_t(n)-uint64_t(offset)-uint64_t(L+7))&mask;
   if(tail+7>mask){
    const auto b=[&](int j){return mono[(tail+uint64_t(j))&mask];};
    step(mono[head],_mm_set_ps(b(3),b(2),b(1),b(0)),_mm_set_ps(b(7),b(6),b(5),b(4)));++offset;continue;
   }
   const int chunk=int(std::min<uint64_t>(uint64_t(w-offset),std::min(head+1,tail+1)));
   const float* a=mono+head;const float* b=mono+tail;
   for(int i=0;i<chunk;++i)step(a[-i],_mm_loadu_ps(b-i),_mm_loadu_ps(b-i+4));
   offset+=chunk;
  }
  alignas(32) double ac[8],m[8];_mm256_store_pd(ac,ac0);_mm256_store_pd(ac+4,ac1);_mm256_store_pd(m,m0);_mm256_store_pd(m+4,m1);
  for(int k=0;k<8;++k){int j=7-k;out[L+k-lo]=yin?-(m[j]-2.*ac[j]):(m[j]>1e-12?2.*ac[j]/m[j]:0.);}
 }
 return L;
}
} // namespace skellytune::classic
