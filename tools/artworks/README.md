# Artworks

Python scripts that draw the SVG artwork of the project. They need only the
Python standard library. Run them from the root of the repository.

| Script | Draws |
| ------ | ----- |
| `blueprint.py` | `data/artwork/blueprint.svg`: the flat as a blueprint, with each kind of detail in its own Inkscape layer |
| `document.py` | `data/icons/house-document.svg`: the icon for `.house` files |
| `dollhouse_big.py` | `data/icons/dollhouse-big.svg`: the app icon for 16 to 48 px, showing only the blueprint, seen from above |
| `model.py` | `data/icons/dollhouse.svg`: the app icon, the walls of the flat in isometric view, standing on the blueprint |
| `social_card.py` | `data/artwork/social-card.svg`: the social preview of the repository, 1280 x 640 as the GitHub template, with the name in the safe area and the plan of the blueprint around it |

```sh
python tools/artworks/blueprint.py data/artwork/blueprint.svg
python tools/artworks/document.py data/icons/house-document.svg
python tools/artworks/dollhouse_big.py data/icons/dollhouse-big.svg
python tools/artworks/model.py data/artwork/blueprint.svg data/icons/dollhouse.svg holes 30
python tools/artworks/social_card.py data/artwork/blueprint.svg data/artwork/social-card.svg
```

`social_card.py` reuses the layers of `blueprint.svg`, so run it again after
changing the blueprint. GitHub takes the social preview as a picture, not an
SVG: `data/assets/social-card.png` is rendered from the card with ImageMagick,
`magick -density 96 data/artwork/social-card.svg -strip data/assets/social-card.png`,
and uploaded by hand in the settings of the repository.

The first four scripts use the same plan: the walls, doors and windows of the flat,
in centimeters along the centerlines of the walls. If you change the plan in
one script, change it in the others too.

`model.py` takes the blueprint, the output file, a mode, and optionally the
turn and the wall height:

- **mode**: `holes` leaves the doors and windows as empty openings; `open` adds glass to the windows and opens the doors the way the blueprint swings them.
- **turn**: how many degrees the plan is turned (45 by default). At 0 the entrance wall faces you.
- **height**: the height of the walls in centimeters (320 by default).

It reuses some layers of `blueprint.svg` as the floor: the axes, dimensions,
furniture, fixtures and openings, with the text taken out.

After changing an icon in `data/icons/`, run the Icons step (`./flow run -s Icons`)
to rebuild the `.ico` and `.png` files in `data/assets/`.
