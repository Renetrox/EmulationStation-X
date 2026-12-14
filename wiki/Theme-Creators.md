# Theme creator guide

[Home](Home.md) · [Español](Creadores-de-temas.md)

## Start here
A theme uses views, elements and properties. `theme.xml` defines visual structure; optional `theme.ini` defines configurable options and variables. Lookups prioritize the system directory, then the user theme set in `~/.emulationstation/themes`, then the system theme set in `/etc/emulationstation/themes`. Start from a known working theme and add one feature at a time.

```xml
<theme>
  <formatVersion>4</formatVersion>
  <view name="system">
    <text name="example" extra="true">
      <pos>0.05 0.05</pos>
      <text>ES-X</text>
      <color>FFFFFFFF</color>
      <fontSize>0.03</fontSize>
      <zIndex>50</zIndex>
    </text>
  </view>
</theme>
```

This is a minimal illustrative XML, not a complete layout. The engine supports classic-style themes and ES-X extensions; unmodified Batocera/ES-DE themes are not universally compatible.

## Gamelist carousel
Insert this fragment in a supported gamelist view of a working theme. Geometry controls the tile; image fit controls its artwork.

```xml
<textlist name="gamelist">
  <orientation>horizontal</orientation>
  <carouselMode>true</carouselMode>
  <carouselImage>true</carouselImage>
  <carouselImageType>boxart</carouselImageType>
  <carouselImageFit>contain</carouselImageFit>
  <logoSize>0.132 0.733</logoSize>
  <logoScale>1.40</logoScale>
  <logoSpacingX>0.13</logoSpacingX>
</textlist>
```

Image fit: contain, cover, stretch. Supported image sources and fallback options are in the reference. Use opt-in `carouselShowFallbackName` for titles on missing artwork, paired with `carouselFallbackImage`.

## Theme options and advanced reference
- [Full theme XML reference](https://github.com/Renetrox/EmulationStation-X/blob/main/THEMES.md): variables, zIndex, artwork, text effects, carousel properties, clock, navigation sounds, examples and experimental features.
- [Theme Options](https://github.com/Renetrox/EmulationStation-X/blob/main/ThemeOptions.md): layouts versus variable-based design.
- [System grid](https://github.com/Renetrox/EmulationStation-X/blob/main/docs/SYSTEM-GRID.md): opt-in imagegrid/gridtile layout.
- [Startup splash](https://github.com/Renetrox/EmulationStation-X/blob/main/docs/STATIC_SPLASH.md): optional splash.xml and fallback.
- [Genre artwork](https://github.com/Renetrox/EmulationStation-X/blob/main/docs/GENRE_COLLECTIONS.md).

For exact supported properties, consult [ThemeData.cpp](https://github.com/Renetrox/EmulationStation-X/blob/main/es-core/src/ThemeData.cpp). Test on target resolution, with missing artwork and without videos.
