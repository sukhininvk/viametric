# viametric

Просмотр записей штатных видеорегистраторов Nissan DJ4-D и DJ4-S.

## Сборка на Windows x64

Понадобятся Git, CMake 3.26 или новее, Ninja и Visual Studio с инструментами
разработки для C++ и Windows SDK. Для сборки FFmpeg нужны Bash и GNU Make
из MSYS2. В терминале MSYS2 установите Make командой `pacman -S make`.
NASM опционален и включает ассемблерные оптимизации FFmpeg для x86 и x64.

Из корня проекта в **x64 Native Tools Command Prompt for VS** выполните

```bat
git submodule update --init --recursive
cmake --preset x64-debug
cmake --build out/build/x64-debug --target viametric
out\build\x64-debug\viametric.exe
```

Для Release замените `x64-debug` на `x64-release`. В Visual Studio можно
открыть папку проекта и выбрать соответствующий пресет.

CMake ищет инструменты в `C:/msys64/usr/bin` и в `PATH`. Если MSYS2 находится
в другом каталоге, задайте пути при конфигурации, например

```bat
cmake --preset x64-debug -DFFMPEG_BASH=D:/msys64/usr/bin/bash.exe -DFFMPEG_MAKE=D:/msys64/usr/bin/make.exe
```

Также поддерживается Bash из Git for Windows с совместимым MSYS2
`make.exe` в `out/tools/usr/bin`. Этот каталог не хранится в Git.

## Зависимости

- SDL3, Dear ImGui, ImPlot, libcurl и SQLite собираются статически.
  Для ImGui включены бэкенды `imgui_impl_sdl3` и `imgui_impl_sdlrenderer3`.
  HTTPS в Windows использует Schannel.
- nlohmann/json и stb подключены как заголовочные библиотеки. Для нужного
  модуля stb определите его макрос реализации в одном файле исходного кода.
- SQLite генерирует `sqlite3.c` и `sqlite3.h` в каталоге сборки с помощью
  встроенного Jim Tcl.
- FFmpeg собирается из подмодуля для чтения локальных MOV/MP4 с H.264 и
  PCM S16LE/S16BE. Пять DLL копируются рядом с `viametric.exe`.
  При первой сборке этот этап может занять несколько минут. На Windows
  сборка использует копию исходников из индекса Git с окончаниями строк LF.
