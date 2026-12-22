# Arcadia library assets

The interface icons, Arcadia arch, and two default artwork images are part of Arcadia. The Xbox emblem comes from [Simple Icons 11.15.0](https://github.com/simple-icons/simple-icons/blob/11.15.0/icons/xbox.svg), distributed under [CC0](https://github.com/simple-icons/simple-icons/blob/11.15.0/LICENSE.md). The [PlayStation emblem](https://github.com/simple-icons/simple-icons/blob/11.15.0/icons/playstation.svg) is from the same CC0 collection. The ringed planet and block N identify Saturn and Nintendo 64. The Dreamcast spiral identifies Sega's console. Console and game names belong to their respective owners.

The game catalog contains English and multilingual title labels, aliases, release years, credits, genres, play modes and short descriptions from Wikidata. The snapshot is distributed under CC0. It is packaged with Arcadia for use offline. [Wikidata snapshot and source notes](https://github.com/focalnull/focalnull-data/tree/7505b4449e315a99e3b3682c20a5bc616782a2ed/sources/wikidata-details)

The PlayStation 2, PlayStation 3 and Wii U entries use the [20 December import snapshot](https://github.com/focalnull/focalnull-data/tree/48823a992034edc1907def8e9f58339213935cba/sources/wikidata-details). The earlier eight systems retain their existing records.

Arcadia adds platform-specific credits, regional title matches and original summaries in `tools/catalog-notes.json`. Sources include [Kemco's launch announcement](https://www.nintendoworldreport.com/pr/8407/batman-dark-tomorrow-released), [Activision's console credits and play modes](https://investor.activision.com/node/16811), [Revolution Software](https://store.steampowered.com/developer/Revolution) and the games' original manuals and credits.

From the repository root, run `python tools/import_catalog.py <snapshot>/sources/wikidata-details` to rebuild the catalog and `python tools/render_icons.py` to render the interface sheet and Windows icon. The icon tool uses Pillow and resvg-py. Windows releases include the generated files.

The separate PlayStation supplement in `game-catalog-ps1.json` adapts selected title, credit, genre and release fields from [GameDB-PSX by Niema Moshiri](https://github.com/niemasd/GameDB-PSX/tree/7493c8baae67e4ac4ad5b29070d7b567f73bd72f). Arcadia converted the fields to editable JSON, removed disc tags, omitted uncertain dates and added short descriptions. This supplement is distributed under [GPLv3](GameDB-LICENSE.txt). It fills unmatched titles only, so new matches from the primary catalog take precedence.
