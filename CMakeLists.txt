cmake_minimum_required(VERSION 3.20)
project(f22native C CXX)

# F-22 Lightning II native rewrite. Uses only the Windows SDK libraries (user32, gdi32, opengl32, winmm, comdlg32, shell32,
# ole32); no external dependencies. One exe: started without options it shows the launcher (src/launcher, src/port/lui.c).
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(ANDROID)
  # Android (NativeActivity, OpenGL ES 3.0, AAudio): a shared library, packaged into an APK by android/build_apk.py.
  set(NDK_GLUE ${CMAKE_ANDROID_NDK}/sources/android/native_app_glue)
  add_library(f22native SHARED
    src/main.cpp src/world.cpp src/res.cpp src/hud.cpp src/gl.cpp src/sim.cpp src/ui.cpp src/menu.cpp src/audio.cpp src/fx.cpp src/kdv.cpp src/aivm.cpp src/aiunit.cpp src/aibridge.cpp src/imgio.cpp src/input.cpp
    src/port/lang.c src/port/osd.cpp
    android/android_main.cpp android/winshim.cpp android/touchui.cpp ${NDK_GLUE}/android_native_app_glue.c)
  target_include_directories(f22native PRIVATE ${NDK_GLUE} third_party)
  target_compile_definitions(f22native PRIVATE NOMINMAX)
  target_compile_options(f22native PRIVATE -O2 -fno-strict-aliasing -Wno-narrowing)
  target_link_options(f22native PRIVATE -u ANativeActivity_onCreate)
  target_link_libraries(f22native PRIVATE GLESv3 EGL android log aaudio)
  return()
endif()

set(F22_ICON "${CMAKE_SOURCE_DIR}/src/launcher/f22.ico" CACHE FILEPATH "the exe's icon (drawn by tools/make_art.py)")
configure_file(src/launcher/f22native.rc.in ${CMAKE_BINARY_DIR}/f22native.rc @ONLY)
add_executable(f22native WIN32
  src/main.cpp src/world.cpp src/res.cpp src/hud.cpp src/gl.cpp src/sim.cpp src/ui.cpp src/menu.cpp src/audio.cpp src/fx.cpp src/kdv.cpp src/aivm.cpp src/aiunit.cpp src/aibridge.cpp src/imgio.cpp src/input.cpp
  src/port/lui.c src/port/lang.c src/port/osd.cpp src/launcher/launcher.cpp src/launcher/f22import.cpp
  ${CMAKE_BINARY_DIR}/f22native.rc src/launcher/launcher.manifest)
target_include_directories(f22native PRIVATE third_party)   # Khronos GL/glext.h, GL/wglext.h (MIT), KHR/khrplatform.h: MSVC's SDK lacks them
target_compile_definitions(f22native PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_link_libraries(f22native PRIVATE opengl32 gdi32 user32 winmm comdlg32 shell32 ole32)

foreach(t f22native)
  if(MSVC)
    target_compile_options(${t} PRIVATE /utf-8 /MP)
    set_property(TARGET ${t} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")   # static CRT: no Visual C++ redistributable needed
  endif()
  if(MINGW)
    target_link_options(${t} PRIVATE -static)   # no MinGW DLLs needed at run time
  endif()
endforeach()
