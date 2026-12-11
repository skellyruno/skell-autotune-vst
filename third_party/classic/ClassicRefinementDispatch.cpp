#include "ClassicRefinementDispatch.h"
#if defined(SKELLYTUNE_HAS_AVX2_KERNEL) && defined(_MSC_VER)
#include <intrin.h>
#endif

namespace skellytune::classic {
#if defined(SKELLYTUNE_HAS_AVX2_KERNEL)
int refineAvx(const float*,uint64_t,int64_t,int,int,int,bool,double*) noexcept;
#endif
RefineKernel selectRefinementKernel() noexcept {
#if defined(SKELLYTUNE_HAS_AVX2_KERNEL)
#if defined(_MSC_VER)
    int regs[4]{};
    __cpuid(regs,0);
    if(regs[0]<7)return nullptr;
    __cpuidex(regs,1,0);
    constexpr int osxsave=1<<27,avx=1<<28;
    if((regs[2]&(osxsave|avx))!=(osxsave|avx))return nullptr;
    if((_xgetbv(0)&6)!=6)return nullptr; // OS must save XMM and YMM state.
    __cpuidex(regs,7,0);
    return (regs[1]&(1<<5))?&refineAvx:nullptr;
#elif defined(__GNUC__) || defined(__clang__)
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx2")?&refineAvx:nullptr;
#endif
#endif
    return nullptr;
}
} // namespace skellytune::classic
