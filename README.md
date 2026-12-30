# viametric

Просмотр записей штатных видеорегистраторов Nissan DJ4-D и DJ4-S.

## Выбор карты памяти

Подключите карту памяти и выберите её в списке «Карта памяти» рядом с меню
«Файл». В Windows ориентируйтесь на букву диска и метку тома, в Linux и macOS —
на путь подключения. Список обновляется автоматически каждые две секунды.
Если извлечь выбранную карту, приложение сбросит выбор.

Выбор накопителя действует в течение сеанса. Загрузка видеозаписей с карты
ещё не реализована.

## Настройки видеорегистратора

Выберите карту и откройте «Настройки» → «Настройки видеорегистратора».
Редактор откроется в отдельном модальном окне. Его можно перемещать.
Главное окно снова станет доступно после закрытия редактора.
В папке `SYSTEM` редактор сначала ищет `settings.bin`. Если его нет, читает
`settings.old` с параметрами регистратора. Оба файла имеют формат SETD (256 байт).
Если нет обоих файлов, редактор открывает начальные настройки с качеством SP.
При отмене карта остаётся без изменений.

- «Парковочная запись» — длительность записи, задержки после выхода и перед
  посадкой, перезапись и чувствительность к ударам.
- «Видеозапись» — качество и звук, перезапись ручных записей и событий,
  чувствительность датчика событий.
- «Система» — громкость уведомлений и воспроизведения. Значение 0 отключает звук.
  Здесь же отображается версия ПО регистратора из файла. Если версия отсутствует
  или её не удаётся распознать, редактор показывает «Неизвестно».

«Сохранить» записывает изменения сразу на карту. «Отмена», клавиша Esc и крестик
закрывают окно без записи. Если карта сменилась или другая программа изменила
файл, откройте настройки заново. При ошибке формата или контрольной суммы
редактор оставляет файл без изменений.

Если редактор открыл `settings.old`, кнопка «Сохранить» создаёт `settings.bin`
даже без правок. Приложение перечитывает и проверяет новый файл и только затем
удаляет исходный `settings.old`, если тот не изменился. Если при открытии
на карте уже были оба файла, редактор работает только с `settings.bin`.
При отсутствии обоих файлов «Сохранить» создаёт `settings.bin` и при необходимости
папку `SYSTEM`.

При записи Viametric обновляет местное время в байтах `0x07–0x0C`, параметры
в `0x10–0x1B` и их XOR в `0x0F`. Только при чтении `settings.old` в поле XOR
также допускается `0xFF`. Версия ПО начинается с `0x80`. При записи программа
обнуляет область `0x80–0xFF` с версией и служебными данными регистратора.
Остальные байты сохраняются из исходного файла. Существующий `settings.bin`
заменяется через временный файл в том же каталоге только при изменении параметров.

## Сборка

Понадобятся Git, CMake 3.26+, Ninja и компилятор с поддержкой C++20.
Перед первой сборкой и после смены версий подмодулей выполните из корня проекта

```sh
git submodule update --init --recursive
```

Команда `cmake --workflow --preset <профиль>` настраивает проект и собирает
`viametric` в каталоге `out/build/<профиль>`. На Windows запускайте её
в **x64 Native Tools Command Prompt for VS**.

| Система | Debug | Release |
| --- | --- | --- |
| Windows x64 | `cmake --workflow --preset windows-debug` | `cmake --workflow --preset windows-release` |
| Linux | `cmake --workflow --preset linux-debug` | `cmake --workflow --preset linux-release` |
| macOS | `cmake --workflow --preset macos-debug` | `cmake --workflow --preset macos-release` |

Чтобы посмотреть доступные профили, выполните `cmake --list-presets=all`.
У конфигурации и сборки одинаковые имена. Их можно запускать отдельно,
например при смене компилятора или параметров CMake.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug
./out/build/linux-debug/viametric
```

### Windows

Установите Visual Studio или Build Tools с инструментами разработки на C++,
Windows SDK и CMake Tools. В терминале MSYS2 выполните `pacman -S make`.
В Visual Studio откройте папку проекта и выберите `windows-debug` или
`windows-release` рядом с `Local Machine`. Для сборки из командной строки
откройте **x64 Native Tools Command Prompt for VS** в корне проекта.
В этом терминале уже настроено окружение MSVC x64.

```bat
cmake --workflow --preset windows-release
.\out\build\windows-release\viametric.exe
```

CMake ищет Bash и GNU Make в `C:/msys64/usr/bin` и в `PATH`.
Если MSYS2 находится в другом каталоге, один раз укажите пути в x64 Native Tools
Command Prompt для выбранного профиля

```bat
cmake --preset windows-debug -DFFMPEG_BASH=D:/msys64/usr/bin/bash.exe -DFFMPEG_MAKE=D:/msys64/usr/bin/make.exe
```

Также поддерживается Bash из Git for Windows с совместимым MSYS2
`make.exe` в `out/tools/usr/bin`. Этот каталог не хранится в Git.

### Linux

Для Ubuntu 24.04 с X11, Wayland и ALSA установите инструменты сборки,
OpenSSL и библиотеки разработки SDL

```sh
sudo apt install build-essential git cmake ninja-build pkg-config libssl-dev \
  libasound2-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
  libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev \
  libwayland-dev wayland-protocols libgl-dev libegl-dev
cmake --workflow --preset linux-release
./out/build/linux-release/viametric
```

Для других дистрибутивов см. [зависимости SDL](vendor/SDL/docs/README-linux.md).
Используйте нативный клон с окончаниями строк LF и путём без пробелов для скриптов FFmpeg.

### macOS

Профили рассчитаны на нативную сборку Apple Clang для архитектуры текущего
Mac. Установите Xcode Command Line Tools (`xcode-select --install`), затем
установите зависимости через Homebrew и укажите расположение OpenSSL для curl.

```sh
brew install cmake ninja make pkgconf openssl@3
export OPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"
cmake --workflow --preset macos-release
./out/build/macos-release/viametric
```

Как и на Linux, выберите путь без пробелов. Результат сборки — исполняемый
файл в каталоге профиля. Упаковка в `.app` не настроена.

## Локализация

Тексты интерфейса хранятся в [resources/locales](resources/locales) в формате
JSON с кодировкой UTF-8. При запуске приложение выбирает первый доступный
язык из списка предпочтений SDL. Например, для `ru_RU` используется `ru.json`.
Недостающие строки берутся из `en.json`. Если ключа нет и там, отображается сам ключ.

Для нового языка скопируйте `en.json` в файл с кодом языка в нижнем регистре,
например `de.json`. Переведите значения, сохранив ключи. Для новой надписи
добавьте ключ в `en.json` и используйте его в представлении, например
`strings_.Get("menu.file")`. Для новых алфавитов проверьте поддержку символов шрифтом.

При сборке CMake копирует ресурсы в каталог приложения. Изменения в JSON рядом
с исполняемым файлом видны после перезапуска. Для постоянных изменений редактируйте
исходники в `resources/locales`.

Для проверки языка задайте переменную окружения `SDL_PREFERRED_LOCALES`
перед запуском, например в PowerShell

```powershell
$env:SDL_PREFERRED_LOCALES = "ru"
.\out\build\windows-debug\viametric.exe
```

## Зависимости

- SDL3, Dear ImGui, libcurl и SQLite собираются статически.
  Для ImGui включены бэкенды `imgui_impl_sdl3` и `imgui_impl_sdlrenderer3`.
  HTTPS в Windows использует Schannel.
- nlohmann/json и stb подключены как заголовочные библиотеки. Для нужного
  модуля stb определите его макрос реализации в одном файле исходного кода.
- SQLite генерирует `sqlite3.c` и `sqlite3.h` в каталоге сборки с помощью
  встроенного Jim Tcl.
- FFmpeg собирается из подмодуля для чтения локальных MOV/MP4 с H.264 и
  PCM S16LE/S16BE. На Windows пять DLL копируются рядом с `viametric.exe`.
  При первой сборке этот этап может занять несколько минут. На Windows
  сборка использует копию исходников из индекса Git с окончаниями строк LF.
  NASM опционален и включает ассемблерные оптимизации для x64.
