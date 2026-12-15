cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(NOT DEFINED ENV{VITASDK})
    message(FATAL_ERROR "VITASDK ist nicht gesetzt")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "")
endif()
project(VitaHome C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_TITLEID "VHOM00001")
set(VITA_VERSION "01.35")
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)

add_executable(VitaHome src/main.c src/ui.c src/menu.c src/draw.c src/dash.c src/ha.c
  src/websetup.c src/util.c src/lang.c src/gfx_vita.c src/platform_vita.c)
target_compile_options(VitaHome PRIVATE -O2 -Wall -Wextra)
target_link_libraries(VitaHome
  vita2d freetype png16 jpeg bz2 curl ssl crypto zstd z m pthread
  SceGxm_stub SceDisplay_stub SceCommonDialog_stub SceCtrl_stub SceTouch_stub
  SceNet_stub SceNetCtl_stub SceSysmodule_stub ScePower_stub SceRtc_stub
  SceAppMgr_stub SceAppUtil_stub ScePgf_stub ScePvf_stub
  SceIofilemgr_stub SceProcessmgr_stub SceKernelThreadMgr_stub SceKernelModulemgr_stub
  SceSysmem_stub SceLibKernel_stub SceIme_stub SceKernelDmacMgr_stub)

vita_create_self(eboot.bin VitaHome)
vita_create_vpk(VitaHome.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME "VitaHome"
  FILE fonts/Inter-Regular.ttf fonts/Inter-Regular.ttf
  FILE fonts/Inter-Medium.ttf fonts/Inter-Medium.ttf
  FILE fonts/Inter-Bold.ttf fonts/Inter-Bold.ttf
  FILE fonts/LICENSE-Inter.txt fonts/LICENSE-Inter.txt
  FILE sce_sys/icon0.png sce_sys/icon0.png
  FILE sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
  FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml)
