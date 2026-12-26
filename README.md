# webifc
This filter reads building models of IFC (ISO 16739) and gives them as binary glTF files, that the meshgltf filter reads and mesh3d draws.

## How to use it

Name the three filters: `with="webifc_1;meshgltf_1;mesh3d_1"`. In an image the model is drawn from a
fixed point of view; in an interactive canvas it is a scene that is turned by hand,
which takes a full solver and mesh3d 1.7.0 or later.

## What is read

| | Read | Not read |
|---|---|---|
| Versions | IFC2x3, IFC4 and IFC4x3, as STEP files (`.ifc`) | IFC-XML (`.ifcxml`), zipped files (`.ifczip`) |
| Products | everything that has a shape: walls, slabs, roofs, beams, doors, windows, pipes, furniture, terrains, bridges, rails | spaces and openings, which are volumes of air; axes, grids and annotations, which are lines |
| Shapes | extruded, revolved and swept solids, faces and tessellations, boolean operations, mapped shapes | |
| Appearance | the colour and the transparency of each shape; grey without one | textures |

Openings are cut out of the walls. The properties of the products (names, materials,
quantities) are not shown. Circles are cut in 24 sides. The model is brought near the
origin, in metres, with its vertical axis up. A product whose shape cannot be made is
left out, and the log says how many are.

## Checks

- 26 models (25 of [buildingSMART](https://github.com/buildingSMART/Sample-Test-Files)
  and one of our own, with extrusions, openings and cuts) were compared with what
  [IfcOpenShell](https://ifcopenshell.org) 0.9.0 makes of them: the same products, the
  same box to 0.1 mm, the same areas and volumes to 1 in 10,000.
- 9 000 damaged files, run natively with the address and undefined behaviour sanitizers
  of clang and the checks of libc++: none crashes or runs forever.
- The largest of these models, 2.3 MB, is read in 0.02 second natively.

## Licence

The filter is under LGPL-2.1-or-later, web-ifc under MPL-2.0 and manifold under
Apache-2.0: see [LICENCE](LICENCE).

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute webifc_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
