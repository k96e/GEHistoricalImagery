# Graphical User Interface

[简体中文](./gui.zh-CN.md)

The graphical user interface brings the commands of the command line program to a map: choose a region, see all dates with imagery, preview and compare them, and export the ones you want.

![Preview of one date](assets/gui-preview.jpg)

## Install

Download the file with `-gui-` in its name for your operating system, unpack it, and start `GEHistoricalImagery-GUI`. It includes the command line program.

On Linux, the X11 libraries of your desktop are required. If the program doesn't start, install `libxcb-cursor0` (Debian and Ubuntu) or `xcb-util-cursor` (Fedora and Arch).

## Export Imagery

1. **Find the location.** Move the map, or enter a place name, coordinates (`39.63, -104.84` or `39°37'52"N 104°50'25"W`), or a link from Google Maps or OpenStreetMap in the search field.
2. **Mark the region.** Draw a rectangle or polygon, use the visible area, or open a KML or KMZ file (or drop it on the window). Drag the corners to change it.
3. **Choose a date.** Available dates appear on their own for regions of up to 3,000 tiles. The bar shows how much of the region is covered. Click a date in the list or on the timeline to preview it, or go through them with the left and right arrow keys.
4. **Export.** Check the dates you want and click **Export**. If none is checked, the previewed date is exported.

The preview uses the same rules as the export. Tiles from another date have a label with that date, and hatched areas have no imagery.

### Zoom level

The zoom level sets the resolution of the exported image. For the first region, it's set to the highest level with up to 1,500 tiles. Below the slider, you see the resolution, image size, and number of tiles before you download anything. Available dates are different for each level.

### Gaps

Imagery of one date often covers only a part of the region. **Gaps** sets what happens to the rest:

|Option|Command line|
|-|-|
|Use the closest date|`--date-match Closest`|
|Use the closest earlier date|`--date-match ClosestBefore`|
|Use the closest later date|`--date-match ClosestAfter`|
|Leave empty|`--date-match Exact`|

### Several dates

With more than one date checked, you get one file for each date. **Merge into one** creates a single image instead, which uses the imagery closest to any of the dates for each tile.

### Esri Wayback

Wayback has a release of the whole world every few weeks, but most releases don't change the imagery in your region. All releases are listed immediately. **Find releases with changes** reduces the list to those that differ, and shows when their imagery was captured. This needs one slow request for each release and can take several minutes. You can use the results as they arrive.

Exports use the imagery of one release. To combine tiles of several releases by their capture date instead, use the [download](./download.md) command without `--layer-date`.

![Capture dates of a Wayback release](assets/gui-wayback.jpg)

## Compare Two Dates

Press <kbd>C</kbd>, choose the dates above the map, and drag the divider.

![Comparison of two dates](assets/gui-compare.jpg)

## More

- **Imagery at one location:** right-click the map and choose *Which imagery is available here?* This is the [info](./info.md) command.
- **Folder of tiles:** exports individual tiles, like the [dump](./dump.md) command. File names, world files, and the SQLite database are under *Advanced*.
- **Projection:** choose a coordinate system under *Advanced*. The UTM zone of your region is suggested.
- **Command line:** the button next to **Export** copies the equivalent command, for example to use it in a script.
- **Covered areas:** save them as GeoJSON from the menu next to *Dates*. This is the output of the [availability](./availability.md) command.
- **Proxy, cache, theme, and language** are in the settings.

|Key|Action|
|-|-|
|<kbd>←</kbd> <kbd>→</kbd>|Previous or next date|
|<kbd>R</kbd>, <kbd>P</kbd>|Draw a rectangle or polygon|
|<kbd>W</kbd>|Use the visible area as region|
|<kbd>F</kbd>|Show the whole region|
|<kbd>C</kbd>|Compare two dates|
|<kbd>O</kbd>|Outline covered areas|
|<kbd>+</kbd> <kbd>−</kbd>|Zoom|
|<kbd>Esc</kbd>|Stop drawing|
|<kbd>Ctrl</kbd>+<kbd>F</kbd>|Search|
|<kbd>Ctrl</kbd>+<kbd>O</kbd>, <kbd>Ctrl</kbd>+<kbd>S</kbd>|Open or save a region|
|<kbd>Ctrl</kbd>+<kbd>E</kbd>|Export|

## Privacy

The basemap comes from Esri or OpenStreetMap, and place names are looked up with OpenStreetMap's Nominatim when you press Enter. These services receive the visible area and the search text. You can use your own basemap in the settings.

## Build from Source

Requirements: the .NET 10 SDK, CMake 3.21, a C++17 compiler, and Qt 6.4 or later with the SVG module and Linguist tools. On Ubuntu 24.04:

```console
sudo apt install cmake g++ qt6-base-dev qt6-svg-dev qt6-tools-dev qt6-l10n-tools qt6-tools-dev-tools
```

Build the command line program first. The user interface finds it in the source tree.

```console
dotnet build src/GEHistoricalImagery -c Release -p:DefineConstants=LINUX
cmake -S src/GEHistoricalImagery.Gui -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/GEHistoricalImageryGui
```

Omit `-p:DefineConstants=LINUX` on Windows. The environment variable `GEHI_BACKEND` selects a different command line program.

The user interface runs the command line program in the background, and communicates with it as described in [JSON mode](./json.md).

************************
<p align="center"><i>Updated 2026/12/24</i></p>
