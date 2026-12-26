# Skin95 — New 3DS, формат 1

## Стадия Windows

В корне репозитория (PowerShell, MSYS2 UCRT64):

```powershell
powershell -ExecutionPolicy Bypass -File tools/ctr-converter/build_skin95.ps1 -WithCheck
$source = 'build/convert-test93/OpenSK58'
$work = 'build/skin95/fresh'
New-Item -ItemType Directory $work
$names = 'actors.osk','actors_npc.osk','player_skin.osk','bows.osk'
foreach ($n in $names) { Copy-Item "$source/$n" $work }
python -B tools/ctr-converter/skin95.py $work --exe build/skin95/osk-skin95.exe --profile Balanced
if ($LASTEXITCODE) { throw 'skin95 failed' }
foreach ($n in $names) {
    & build/skin95/check-skin95.exe "$source/$n" "$work/$n"
    if ($LASTEXITCODE) { throw $n }
}
```

Источник — четыре исходных OSKP после `stage_motion` и `stage_actors`. Для смены
профиля снова взять оригиналы. Скрипт строит все четыре временных файла, затем
заменяет рабочие копии. Запускать только в одноразовой папке до подсчёта SHA-256.
Отдельный вызов для одного архива: `osk-skin95.exe Balanced input.osk output.osk`
(выход должен отсутствовать). Поддерживаются несжатые OSKM skinned v1 из `osk-skin`.

## Подключение в общий конвертер

1. После native build вызвать `powershell -ExecutionPolicy Bypass -File tools/ctr-converter/build_skin95.ps1 -Bin build/portable93/bin`.
   Добавить `Path(__file__).with_name("skin95.py")` в список скриптов `package93.py`,
   `bin/osk-skin95.exe` в проверку комплекта. Лицензия meshoptimizer уже в пакете.
2. В `portable93.py` добавить `from skin95 import stage_skin95`. В конец `stages`
   перед упаковкой, после остальных потребителей оригинальных моделей, добавить
   `("skin95", lambda: stage_skin95(c, args.profile))`. Используется аргумент
   `--profile` из `options95.py`. Дополнительных файлов в `PACKS` нет.
3. Для `cache95.py`: `VERSIONS["skin95"] = 1`,
   `DEPENDENCIES["skin95"] = ("motion", "actors")`,
   `FORMAT_GROUPS["skin95"] = "player actors"`, в условие добавления
   `options.profile` к `inputs` включить `"skin95"`. Сохранять отдельный
   checkpoint четырёх заменённых файлов, исходные checkpoints оставить базовыми.
   Инвалидировать при смене `osk-skin95.exe` (через `converter.t`) или версии формата.
4. Пересобрать CTR с `dynamic92.h` и `skin95.h`. Настройки в самой игре не нужны.

| Профиль | LOD1 от | LOD2 от | Цель треугольников 1/2 | Один вес при доминирующем весе ≥ (из 255) |
|---|---:|---:|---:|---:|
| Performance | 140 | 540 | 32% / 11% | 206 / 128 |
| Balanced | 215 | 760 | 48% / 18% | 235 / 182 |
| Quality | 340 | 1100 | 68% / 32% | 249 / 224 |

Дистанция в единицах Skyrim до локальной точки (0,0,85), с поправкой на
масштаб и радиус свыше 120. Для FaceGen и разделов головы 30/230 вся модель
сохраняет LOD0 до 420. Вид от первого лица (`fp_first`, `fp_count`) всегда LOD0.
Цели ограничены ошибкой упрощения и топологией. Каждый материал упрощается
внутри своего submesh; мелкие детали могут остаться на исходной сетке.

## Что проверяет host

`check-skin95` вызывает общий с ARM селектор, проверяет переходы, старые данные,
первое лицо, локальные индексы, веса и привязки костей. После обратного сдвига
OSKW сверяет каждый исходный payload побайтно. Вставка перед OSKW сохраняет
чтение хвоста по диапазону в `actor.c`, `player_body.c` и `bow_rig.c`.
Ссылки на исходные вершины учитывают морфы при создании героя. Хранятся компактная
палитра, 6 байт на выбранную вершину и 2 байта на индекс. Ключ кэша учитывает LOD.
Без флага `0x4000` используется исходная геометрия. Входные архивы доверенные:
индексы и веса проверяются офлайн, без повторного обхода на каждом кадре.

Счётчики EXE суммируют по одному проходу всех моделей на фиксированном уровне.
`influences` — ненулевые веса, `matrices` — матрицы, которые CTR умножает на
world при отрисовке; вычисление позы скелета до формирования draw list прежнее.
Проход относится к skinned-экипировке; статические оружие и щиты из
`actors_static.osk` идут по другому пути.
