# Meteor art

Whole meteor meshes are in Content/Astrosol/Terrain/Meteors. There are 24: basalt, breccia, and graphite, each with small, medium, large, and extra large, shapes A and B. Authored diameters are 3.5 m, 6.5 m, 11 m, and 18 m. Scale a nearby mesh so the meteor is 20 percent of the crater radius.

Pickup meshes and icons are in Content/Astrosol/Items/Drops.

## Placement and slicing

- Place the whole mesh until a piece is mined.
- Scale and slice in code. Keep every piece in the meteor space so M_MoonRock does not seam the cuts.
- A meteor 5 m or smaller is cut into about 1 m pieces. Those pieces stay in place.
- A larger meteor is cut into about 2 m chunks. A chunk breaks into two 1 m halves.
- Put an attachment point on each shared cut face. Mining releases that piece.
- A meteor can be partly buried. Keep meteors off cave entrances, and include them in the rock shadow and dust maps.
- Show a meteor only on built terrain. Decide the placement in the shared world layout before the terrain LODs are built.

## Drops

A broken 1 m piece drops 2 to 6 pickups. A pickup gives the meteor own material. Gold, diamond, iron, copper, or graphite can be the extra drop. About 15 percent of broken boulders drop 1 sphalerite.
