cmake_minimum_required(VERSION 3.21)

# Default GPU target: RTX 3060 (compute capability 8.6). Override via preset.
if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
  set(CMAKE_CUDA_ARCHITECTURES 86)
endif()

project(ParticlesPlayground2 LANGUAGES CXX CUDA)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CUDA_STANDARD 17)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)

# Compiler warnings for C++ code (CUDA files are not covered).
option(PPG_WARNINGS_AS_ERRORS "Treat C++ compiler warnings as errors" ON)
if(MSVC)
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/external:W0>")
  if(PPG_WARNINGS_AS_ERRORS)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/WX>")
  endif()
endif()

# Debug builds: device debug info for cuda-gdb / Nsight.
add_compile_options("$<$<AND:$<CONFIG:Debug>,$<COMPILE_LANGUAGE:CUDA>>:-G>")

# Dependencies are declared in vcpkg.json and found here.
option(PPG_SINGLE_PRECISION "Use float instead of double for Real / Real3" OFF)

find_package(CUDAToolkit REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(Catch2 3 CONFIG REQUIRED)
# HDF5 with its C++ API: the particles files (outputs/output<n>.h5), as in the original
find_package(hdf5 CONFIG REQUIRED)
if(TARGET hdf5::hdf5_cpp-shared)
  set(PPG_HDF5_CPP hdf5::hdf5_cpp-shared)
else()
  set(PPG_HDF5_CPP hdf5::hdf5_cpp-static)
endif()
find_package(Qt6 CONFIG REQUIRED COMPONENTS Widgets OpenGLWidgets)
find_package(VTK CONFIG REQUIRED COMPONENTS
  CommonCore
  CommonDataModel
  RenderingCore
  RenderingOpenGL2
  RenderingUI
  InteractionStyle
  IOImage
  GUISupportQt
  RenderingFreeType # text in the 3D view (ruler labels)
  RenderingAnnotation # the color bar of the particles
  FiltersSources    # the sphere of the point marker and of the particles
)

# Every executable that links VTK must call this, so VTK registers its OpenGL render window
# and interactor classes (without it vtkRenderWindow cannot be created).
function(ppg_enable_vtk target)
  vtk_module_autoinit(TARGETS ${target} MODULES ${VTK_LIBRARIES})
endfunction()

# Toolchain smoke test: runs a tiny kernel on the GPU.
add_executable(gpu_check src/gpu_check.cu)

add_subdirectory(src/configuration)
add_subdirectory(src/kernels)
add_subdirectory(src/solver)
add_subdirectory(src/postprocessor)
add_subdirectory(src/gui)

enable_testing()
add_subdirectory(tests)
