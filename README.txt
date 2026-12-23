КАК ПОЛУЧИТЬ .vst3

Вариант 1 (без установки программ)
1. Заведи репозиторий на github.com и залей туда всё содержимое папки AnimeVox
   (папка .github обязательна, она скрытая).
2. Вкладка Actions -> build -> дождись зелёной галочки.
3. Внизу запуска скачай AnimeVox-VST3.

Вариант 2 (на своём ПК)
1. Поставь Visual Studio 2022 Community (галочка "Разработка классических приложений на C++"), CMake и Git.
2. В папке проекта:
   cmake -B build -A x64
   cmake --build build --config Release

УСТАНОВКА
Папку AnimeVox.vst3 скопируй в C:\Program Files\Common Files\VST3
FL Studio: Options -> Manage plugins -> Find installed plugins, потом поставь на канал вокала.

СОВЕТЫ
- На входе нужен сухой вокал без реверба и минуса, только один голос.
- Выбери тональность трека. Мужской голос: пресет "Из мужского".
