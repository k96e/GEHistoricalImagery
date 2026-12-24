# JSON Mode

With the `--json` option, the [info](./info.md), [availability](./availability.md), [download](./download.md), and [dump](./dump.md) commands can be used by other programs. The [graphical user interface](./gui.md) is one of them.

```console
GEHistoricalImagery download --lower-left 39.619819,-104.856121 --upper-right 39.638393,-104.824990 -z 17 -d 2020/01/01 -o out.tif --json
```

- Each line written to stdout is a JSON object with an `event` property. Only the help text for invalid options is written to stderr.
- The program never prompts for input. If a region file has more than one region, the first one is used unless you specify `--placemark <N>`.
- Write the line `cancel` to stdin to cancel the command. Incomplete images are deleted. Closing stdin has no effect.
- The exit code is 0 if the command was successful, 1 if there was no imagery or it was cancelled, 2 if the options are invalid, and 3 if it failed.
- Ignore events and properties that you don't know. More may be added.

## Events

|Event|Properties|
|-|-|
|`progress`|`stage`, `value` from 0 to 1, and `text`. The stages are `FindingTiles`, `QueryingLayers`, `QueryingDates`, `LoadingGeometry`, `ProcessingGeometry`, `DownloadingTiles`, `SavingImage`, and `SavingData`.|
|`log`|`message`|
|`infoLevel`|*info* only, for each zoom level: `level`, `column`, `row`, `path` (quadtree path), and `tiles` with `imageryDate`, `layerDate`, `layerName`, `layerId`, `provider`, and `epoch`|
|`availability`|*availability* only: `entries`, and `partial`. If `partial` is true, there will be another event which replaces this one.|
|`result`|`path` of the file or directory. *download* and *dump* add `tilesTotal`, `tilesDownloaded`, `tilesSubstituted` (from another date or zoom level), and `dates` with the `count` of tiles for each imagery `date`.|
|`finished`|Always the last one: `status` (`Ok`, `Empty` if there is no imagery, `Failed`, or `Cancelled`) and `message`|

### Availability entries

|Property|Time Machine|Wayback|
|-|-|-|
|`date`|Capture date|Release date|
|`complete`|The whole region was captured on this date.|The whole region was captured on one date.|
|`coverage`|Covered part of the region, from 0 to 1|Same|
|`rects`|Covered areas as `[west, south, east, north]`|-|
|`layerId`, `layerTitle`|-|The release|
|`captures`|-|`date`, `coverage`, and `polygons` of each capture date|

Only Wayback releases with other capture dates than the release before are listed. `polygons` is a list of polygons, which are lists of rings, which are flat lists of alternating longitudes and latitudes. Longitudes may be greater than 180 if the region crosses the antimeridian.

If you specify `--output`, the covered areas are saved to that file, and all Wayback releases are included in it.

## Service

`GEHistoricalImagery service --json` answers requests until stdin is closed. It keeps connections and indices in memory, so it's much faster than one process for each request. Requests are JSON objects, one per line, and are processed in parallel. Responses have the event `response` and the `id` of the request, and an `error` if it failed.

```console
{"id":1,"method":"tile","provider":"TM","zoom":17,"column":27364,"row":79964,"dates":["2020-01-01"],"dateMatch":"Closest"}
```

|Method|Request|Response|
|-|-|-|
|`hello`||`version`, `cpuCount`, `cacheDirectory`, and `drivers` (GDAL raster formats which can be written)|
|`layers`||`layers`: the Wayback releases with `id`, `title`, and `date`|
|`regionStats`|`provider`, and a region|`areaSquareMeters`, and `levels` with `zoom`, `tiles`, `exact` (false if `tiles` is an estimate), `width`, `height`, and `metersPerPixel`|
|`placemarks`|`path` of a KML or KMZ file|`placemarks` with `index`, `name`, `areaSquareMeters`, and `polygons`|
|`tile`|`provider`, `zoom`, `column`, and `row`. Time Machine: `dates` and `dateMatch`. Wayback: `layerId`|`data` (JPEG as base64, missing if there is no imagery), `date`, `exact` (false if it's from another date), and `level` (lower than requested if there is no imagery at that level)|

Regions are either `region`, a list of `[latitude, longitude]`, or `path` and `placemark` of a KML or KMZ file.

Time Machine and Wayback number their tiles differently. Rows of Time Machine tiles start in the south, and are squares in degrees. Wayback uses the common web mercator tiles with rows starting in the north.

************************
<p align="center"><i>Updated 2026/12/24</i></p>
