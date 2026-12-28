# Credits

## Модель оружия

| Файл | Автор | Лицензия | Источник |
|---|---|---|---|
| `assets/fonts/DejaVuSans-Bold.ttf` (интерфейс Windows и Linux) | DejaVu Fonts, Bitstream | [Условия использования](assets/fonts/DejaVu-LICENSE.txt) | https://dejavu-fonts.github.io/ |
| `assets/models/ak47.obj` (вьюмодель «АК-47» по умолчанию) | Lamoot | CC0 1.0 (public domain) | https://opengameart.org/content/high-poly-ak-47 |
| `assets/sounds/shot.wav`, `reload.wav`, `click.wav` | LeMudCrab, serøutōnin--deprivəd, Jaszunio15 | CC0 1.0 | https://github.com/Deases/GunLib (записи Freesound, конвертированы из OGG) |
| `assets/models/tree/bark.tga` (кора стволов) | Rakshi Games | CC-BY 3.0 (указание авторства обязательно) | https://opengameart.org/content/free-realistic-tree-10 |
| `assets/models/tree/leaf.tga` (листва веток) | Rakshi Games | CC-BY 3.0 (указание авторства обязательно) | https://opengameart.org/content/free-realistic-tree-10 |
| `assets/skins/sky.tga` (панорама неба с облаками) | Poly Haven | CC0 1.0 | https://polyhaven.com/a/wasteland_clouds_puresky |
| `assets/skins/terrain.tga` (лесная подстилка), `dirt.tga` (грязь), `brick.tga`, `concrete.tga`, `wood.tga`, `rust.tga`, `metal.tga` (фототекстуры) | Poly Haven | CC0 1.0 | polyhaven.com: forest_floor, brown_mud_02, brick_wall_001, concrete_wall_004, brown_planks_03, rusty_corrugated_iron, rusty_metal_02 |
| `assets/skins/plaster.tga`, `damaged_plaster.tga` (фасады домов) | Amal Kumar / Poly Haven | CC0 1.0 | https://polyhaven.com/a/painted_plaster_wall, https://polyhaven.com/a/damaged_plaster |
| `assets/skins/roof_sheet.tga` (серая кровля домов) | Amal Kumar / Poly Haven | CC0 1.0 | https://polyhaven.com/a/asbestos_sheet_02 |
| `assets/skins/blue_wood.tga` (выцветшая краска на рамах и двери) | Rob Tuytel / Poly Haven | CC0 1.0 | https://polyhaven.com/a/blue_painted_planks |

Карты `assets/skins/*_pbr.tga` собраны из карт нормалей OpenGL (`nor_gl`) и
карт AO и шероховатости (`arm`) тех же материалов Poly Haven (CC0 1.0).
Для `blue_wood` и `roof_sheet` карты и векторы нормалей повёрнуты вместе с цветовой текстурой.

CC0 не требует указания авторства — указано по доброй воле.

## Свои работы проекта

| Что | Примечание |
|---|---|
| `assets/models/pistol.obj` | сгенерирован `tools/make_pistol_obj.py`, свободен для любого использования |
| `src/character.hpp` (модель персонажа, руки и экипировка) | оригинальная процедурная геометрия проекта |
| `src/tank.hpp` | оригинальная процедурная модель танка |
| `src/launcher.hpp` | оригинальная процедурная модель ракетной установки |
| `assets/sounds/rocket.wav`, `explosion.wav` | обработка звука `cannon.wav` на основе записи LeMudCrab (CC0) |
| `assets/sounds/cannon.wav` | обработка `shot.wav` (LeMudCrab, CC0) с изменением высоты и добавлением эха |
| Процедурные текстуры (трава, бетон, кирпич, металл, доски, ржавчина, gunmetal) | генерируются кодом в `src/texture.hpp` при каждом запуске |

## Замена модели оружия на стороннюю

Кладя свои OBJ в `assets/models/`, проверяйте лицензию источника
(CC0 — можно свободно, CC-BY — нужно указание автора в этом файле).
