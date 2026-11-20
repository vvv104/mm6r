# 07. Арт-пак и замена графики

## Принцип

Каждый визуальный ресурс имеет **стабильный ключ**, выведенный из оригинальных данных. `assets::Resolver` ищет ключ в арт-паке; если не нашёл — берёт оригинал из данных игрока. Поэтому игра работает на любом этапе готовности арта, а прогресс замены измерим.

## Ключи

| Тип | Ключ | Пример |
| --- | --- | --- |
| Текстура мира | `tex/<имя из bitmaps.lod>` | `tex/wtrtyl` |
| Иконка/интерфейс | `ui/<имя из icons.lod>` | `ui/footer` |
| Портрет | `portrait/<имя>` | `portrait/pc01-01` |
| Предмет | `item/<имя иконки>` | `item/sword01` |
| Монстр | `monster/<id из dmonlist.bin>` | `monster/goblin_a` |
| Декорация | `decor/<id из ddeclist.bin>` | `decor/tree07` |
| Объект/снаряд | `object/<id из dobjlist.bin>` | `object/fireball` |
| Спрайт (фолбэк) | `sprite/<имя из sprites.lod>` | — |

Ключи (кроме примеров) в репозиторий не попадают, их генерирует `mm6tool inventory` локально.

## Структура арт-пака

```
artpack/
  manifest.json
  textures/tex/wtrtyl/albedo.ktx2  normal.ktx2  orm.ktx2
  ui/footer.png  (9-slice в manifest)
  models/monster/goblin_a/model.glb
  fonts/main.ttf
```

`manifest.json`:

```json
{
  "name": "mm6r-hd", "version": "0.3.0", "license": "CC-BY-SA-4.0",
  "entries": {
    "tex/wtrtyl": { "albedo": "textures/tex/wtrtyl/albedo.ktx2",
                    "normal": "textures/tex/wtrtyl/normal.ktx2",
                    "orm": "textures/tex/wtrtyl/orm.ktx2", "scale": 1.0 },
    "ui/footer":  { "image": "ui/footer.png", "slice": [24, 24, 24, 24] },
    "monster/goblin_a": { "model": "models/monster/goblin_a/model.glb",
                          "clips": { "idle": "Idle", "walk": "Walk", "attack": "Attack",
                                     "hit": "Hit", "die": "Die", "dead": "Dead" },
                          "scale": 1.0, "collisionRadius": 60 }
  }
}
```

Несколько паков подключаются по приоритету (последний выигрывает) — так можно делать частичные паки.

## Форматы

- Текстуры: KTX2 + Basis Universal (BC7 на десктопе); исходники — PNG 16 бит в отдельном репозитории художников.
- Модели: glTF 2.0 бинарный (`.glb`), метры, Z вверх (экспорт из Blender с поворотом), до 4 костей на вершину, до 64 костей на модель, PBR metal/rough.
- Интерфейс: PNG RGBA, эталон под высоту 1080, 9-slice для рамок.
- Шрифты: TTF → MSDF-атлас при сборке.

## Инструменты (`mm6tool`)

| Команда | Что делает |
| --- | --- |
| `mm6tool inventory <data>` | Перечень всех ключей с размерами, количеством кадров, категориями → `inventory.json` + CSV |
| `mm6tool extract <data> <out>` | Выгрузка оригиналов в PNG/JSON для референса художникам (локально!) |
| `mm6tool coverage <data> <artpack>` | Процент замены по категориям, список недостающих ключей |
| `mm6tool upscale <data> <out> --model <onnx>` | Пакетный ИИ-апскейл текстур как черновик (Real-ESRGAN через ONNX Runtime, опционально) |
| `mm6tool validate-pack <artpack>` | Проверка манифеста, форматов, размеров, наличия клипов |

## Порядок производства арта

1. Текстуры мира (апскейл-черновик → ручная доводка → PBR-карты). Даёт самый быстрый видимый результат.
2. Интерфейс и шрифты.
3. Иконки предметов и заклинаний, портреты.
4. Декорации и деревья (3D, инстансинг).
5. Монстры и NPC (3D + анимации) — самое дорогое, по приоритету частоты встречаемости.

## Референсы для художников

Выгружаются локально `mm6tool extract`; художники получают их приватно от владельца проекта, в репозиторий арта референсы не кладутся.
