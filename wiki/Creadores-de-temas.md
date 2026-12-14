# Guía para creadores de temas

[Inicio](Inicio.md) · [English](Theme-Creators.md)

## Primeros pasos
Un tema utiliza vistas, elementos y propiedades. `theme.xml` define la estructura visual; `theme.ini` opcional define opciones y variables configurables. La búsqueda de temas prioriza la carpeta del sistema, luego el tema de usuario en `~/.emulationstation/themes` y después el tema global en `/etc/emulationstation/themes`. Parte de un tema funcional y agrega una característica cada vez.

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

Este XML es un ejemplo mínimo, no un diseño completo. El motor admite temas clásicos y extensiones ES-X; no existe compatibilidad universal directa con temas sin adaptar de Batocera/ES-DE.

## Carrusel de juegos
Inserta este fragmento en una vista de gamelist compatible de un tema funcional. La geometría controla la tarjeta y el ajuste de imagen controla su arte.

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

Ajustes de imagen: contain, cover, stretch. Consulta las fuentes de imágenes y alternativas en la referencia. Usa la opción `carouselShowFallbackName` junto a `carouselFallbackImage` para mostrar nombres cuando falta arte.

## Opciones y referencia avanzada
- [Referencia XML completa](https://github.com/Renetrox/EmulationStation-X/blob/main/THEMES.md): variables, zIndex, arte, efectos de texto, propiedades de carrusel, reloj, sonidos, ejemplos y funciones experimentales.
- [Opciones de tema](https://github.com/Renetrox/EmulationStation-X/blob/main/ThemeOptions.md): diseños frente a configuración por variables.
- [Cuadrícula de sistemas](https://github.com/Renetrox/EmulationStation-X/blob/main/docs/SYSTEM-GRID.md): diseño opcional imagegrid/gridtile.
- [Pantalla de carga](https://github.com/Renetrox/EmulationStation-X/blob/main/docs/STATIC_SPLASH.md): splash.xml opcional y alternativa clásica.
- [Arte de géneros](https://github.com/Renetrox/EmulationStation-X/blob/main/docs/GENRE_COLLECTIONS.md).

Para verificar las propiedades admitidas consulta [ThemeData.cpp](https://github.com/Renetrox/EmulationStation-X/blob/main/es-core/src/ThemeData.cpp). Prueba en la resolución objetivo, sin arte y sin vídeos.
