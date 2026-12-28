# OpenSK: Skyrim — благодарности и лицензии

## OpenSK

OpenSK и OpenSK-Vita распространяются по лицензии MIT. Полный текст:
корневой файл `LICENSE` репозитория (копируется в этот каталог при упаковке).

Участники OpenSK-Vita и OpenSK: см. историю репозитория и файлы лицензий
сторонних компонентов.

## Объёмный HOME Menu баннер

Модель дракона основана на работе **saliam**:

- «Skyrim logo»: https://sketchfab.com/3d-models/skyrim-logo-ba0828255db145a395cb170ef7d5378e
- Автор: https://sketchfab.com/saliam0899
- Лицензия: Creative Commons Attribution 4.0
  https://creativecommons.org/licenses/by/4.0/

Изменения: геометрия GLB сконвертирована в CGFX, уменьшена и развёрнута
влево, запечено стальное освещение; добавлена объёмная надпись OpenSK;
фоновая плоскость удалена. Встроенный BCWAV — тихая заглушка без музыки.

## Сторонние компоненты

- **meshoptimizer** — MIT, см. `third_party/meshoptimizer/LICENSE.md` и
  `licenses/meshoptimizer.md` внутри архива конвертера.
- **FFmpeg** — для Windows см. `licenses/ffmpeg.txt`. В Linux и macOS встроен отдельный декодер XWMA на FFmpeg 7.1.2 (LGPL 2.1+); исходники, лицензия и скрипты сборки находятся в `licenses/` (на Mac внутри `Contents/Resources`).
- **Citro3D**, **libctru**, **[OpenDSP](https://github.com/Cellenseres/OpenDSP)** и другие библиотеки распространяются
  на условиях своих лицензий; исходные тексты и уведомления находятся в
  репозитории OpenSK и в комплекте инструментов.

## The Elder Scrolls V: Skyrim

The Elder Scrolls V: Skyrim и все связанные названия и ресурсы принадлежат
Bethesda Softworks и ZeniMax Media. OpenSK не содержит игровых данных и
требует лицензионной копии игры для конвертации.
