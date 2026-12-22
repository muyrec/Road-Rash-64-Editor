#!/bin/bash
# Builds the Windows program with MinGW-w64 (Ubuntu, or WSL on Windows).
#   ./build_windows.sh win64   -> out/win64/RR64 Editor.exe
#   ./build_windows.sh win32   -> out/win32/RR64 Editor.exe
set -euo pipefail
cd "$(dirname "$0")"; T=${1:-win64}; [ $T = win64 ] && P=x86_64-w64-mingw32 || P=i686-w64-mingw32; O=out/$T/obj; mkdir -p "$O"; IM=third_party/imgui
F="-O2 -I$IM -I$IM/backends -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -DUNICODE -Wno-misleading-indentation"; [ $T = win32 ] && F="$F -march=i686 -msse2 -mfpmath=sse"
SRC="src/core.cpp src/app.cpp src/gfx_gl1.cpp src/main_win.cpp $IM/imgui.cpp $IM/imgui_draw.cpp $IM/imgui_tables.cpp $IM/imgui_widgets.cpp $IM/backends/imgui_impl_opengl2.cpp $IM/backends/imgui_impl_win32.cpp third_party/miniz.c"
for f in $SRC; do o=$O/$(basename "${f%.*}").o; [ $o -nt $f ] && [ $o -nt src/app.h ] && [ $o -nt src/core.h ] && [ $o -nt src/gfx.h ] && continue; [ "${f##*.}" = c ] && echo "$P-gcc $F -w -c $f -o $o" || echo "$P-g++ -std=c++17 $F -c $f -o $o"; done | xargs -r -P"$(nproc)" -I{} sh -c '{}'
(cd res && $P-windres app.rc -O coff -o "../$O/res.o")
$P-g++ -o "out/$T/RR64 Editor.exe" $O/*.o -static -static-libgcc -static-libstdc++ -mwindows $([ $T = win32 ] && echo -Wl,--large-address-aware) -lopengl32 -lgdi32 -luser32 -lcomdlg32 -lshell32 -limm32 -ldwmapi -lole32 -luuid -ladvapi32
$P-strip "out/$T/RR64 Editor.exe"; ls -l "out/$T/RR64 Editor.exe"
