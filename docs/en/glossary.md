# Glossary

| Term | Meaning |
| --- | --- |
| Original data | The player's MM6 installation files; never stored in the repository |
| LOD | MM6 resource archive (`*.lod`) |
| ODM / DDM | Outdoor map: static data / mutable state |
| BLV / DLV | Indoor map: static data / mutable state |
| EVT / STR | Map event bytecode / its strings |
| Sprite | 2D frame of an object from `sprites.lod`, in 8 directions |
| Skill: level | Number 1…60, raised with skill points |
| Skill: mastery | Basic / Expert / Master (+ Grandmaster in enhanced), bought from a teacher |
| Class line | A class with three promotion tiers (tier 0/1/2) |
| Cap | Maximum skill mastery for a class line at a tier |
| Enhanced | A game with at least one of our features picked at its start; with none it is classic, `mm6` (ADR-0016) |
| Ruleset | Final rules after merging the layers |
| Art pack | Our own graphics with a `manifest.json` |
| Asset key | Stable resource identifier derived from the original data (`tex/…`, `monster/…`) |
| Resolver | Asset lookup by key: art pack → original data |
| Coverage | Share of keys replaced by the art pack |
| Overlay | Interface on top of the fullscreen world |
| Golden test | Comparing calculations against a numeric reference taken from the original |
