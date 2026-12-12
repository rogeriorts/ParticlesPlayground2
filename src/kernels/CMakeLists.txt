# The steps of the simulation that run on every particle, for the CPU and for the GPU from one
# implementation (see for_each_particle.cuh). Compiled by nvcc.
add_library(ppg_kernels STATIC
  data_bag.h
  for_each_particle.cuh
  neighbor_search.cu
  neighbor_search.h
  particle_motion.cu
  particle_motion.h
  sph_density.cu
  sph_density.h
  sph_kernel_function.h
)

# Allows #include <kernels/...>; ppg_configuration brings #include <data/...>, Real3 and the
# single precision switch, so the kernels and the rest agree on Real.
target_include_directories(ppg_kernels PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(ppg_kernels PUBLIC ppg_configuration CUDA::cudart_static)
# The constexpr helpers of data/quantities.h (index_of) are called from device code
target_compile_options(ppg_kernels PRIVATE $<$<COMPILE_LANGUAGE:CUDA>:--expt-relaxed-constexpr>)
