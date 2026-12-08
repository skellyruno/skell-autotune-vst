#pragma once
#include <cstdint>

namespace skellytune::classic {
// Selected once during detector preparation, never on the audio thread.
// Returns the first unprocessed lag; caller handles remaining lags as before.
using RefineKernel = int (*)(const float*,uint64_t,int64_t,int,int,int,bool,double*) noexcept;
RefineKernel selectRefinementKernel() noexcept;
} // namespace skellytune::classic
