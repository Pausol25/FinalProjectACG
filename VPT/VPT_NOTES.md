# Volumetric Path Tracing — notas del proyecto final (ACG 2026–27)

Path tracer volumétrico en CPU (C++, OpenMP) construido sobre el ray tracer de los labs.
Escena: un bosque con niebla, iluminado por un sol bajo a contraluz, donde se ven los haces
de luz (god rays) que atraviesan las copas y se dispersan en la niebla.

## Cómo ejecutarlo

```
cmake -S . -B build
cmake --build build --config Release
./build/Release/ACG.exe            # desde la carpeta RayTracing/
```

Todo se elige con las constantes de arriba de `src/main.cpp`:

| Constante | Valores |
|---|---|
| `SCENE` | `ForestFog`, `TransmittanceTest`, `FurnaceTest`, `FurnaceTestHetero` |
| `STAGE` | 1 sin niebla · 2 niebla homogénea, dispersión simple · 3 dispersión múltiple · 4 estudio de parámetros · 5 niebla heterogénea · 7 test de convergencia |
| `CAMERA_VIEW` | 0 frontal · 1 lateral · 2 bajo el árbol · 3 plano general |
| `FINAL_RENDER` | `false` vista previa 320×228, 64 spp · `true` 720×512, 512 spp |

Los renders se guardan en `renders/<nombre>_<spp>spp.{exr,png}` (EXR lineal; PNG con
tonemapping ACES y sRGB) y los de los tests en `test_renders/`.

## Qué se ha implementado

| Pieza | Archivo | Origen |
|---|---|---|
| `intersectAABB` (slabs) | `src/media/aabb.h` | función de clase (Lab 3/4) |
| `random3`, `snoise`, `snoiseFractal(m, octaves)`, `sampleDensity` | `src/media/noise.h` | shader del Lab 3/4 |
| Modelo del medio: `absorption = μa·density`, `scattering = μs·density`, `extinction = a + s`, `T = exp(−opticalThickness)` | `src/media/medium.h` | Lab 3/4 |
| Medio homogéneo: Beer-Lambert cerrado + free-flight sampling `s = −ln(1−ξ)/μt` | `src/media/homogeneous.*` | Lab 3 (Task 1) + Monte Carlo |
| Medio heterogéneo: densidad del lab (`clamp(snoiseFractal)`) × `exp(−y/H)` opcional | `src/media/functionmedium.*` | Lab 3/4 (+ caída con la altura) |
| Choques del camino: el bucle de ray marching del lab (`step_length`, punto medio) hasta alcanzar un espesor óptico aleatorio `−ln(1−ξ)`; alternativa: delta tracking | `src/media/functionmedium.cpp` | Lab 3/4 adaptado a Monte Carlo |
| Transmitancia de los shadow rays: `lightTransmittance()` del lab (32 pasos) | `src/media/functionmedium.cpp` | Lab 4 |
| `henyeyGreenstein(cosTheta)` + muestreo exacto de HG | `src/media/phase.h` | Lab 4 (fórmula) |
| Integrador VPT: NEE al sol y a luces de área con transmitancia, fase HG en el medio, dispersión múltiple, ruleta rusa por throughput, cielo | `src/shaders/volpathintegrator.*` | nuevo |
| Sol direccional (luz delta, fuera de `LightSourceList`) | `src/lightsources/directionallight.h` | nuevo |
| Árboles por ramificación recursiva (cilindros + hojas elipsoidales), BVH simple por cajas anidadas | `src/shapes/cylinder.*`, `shapegroup.*`, `src/scenes/scenes.cpp` | nuevo |
| Hojas translúcidas y suelo procedural (con `snoise`) | `src/materials/leaf.h`, `proceduralground.h` | nuevo |
| Render en paralelo con OpenMP, RNG por hilo, semilla por píxel | `src/main.cpp`, `src/media/rng.h` | nuevo |

### Convención de Henyey-Greenstein

Se usa la fórmula del lab, `(1 − g²) / (4π (1 + g² − 2g·cosθ)^1.5)`, pero con
`cosθ = dot(rayDir, dirToLight)`, el ángulo entre las direcciones de propagación.
El shader del lab usaba `dot(−ray_dir, dirToLight)`, con lo que g > 0 dispersaba hacia
atrás. Con la convención corregida, g > 0 dispersa hacia delante y la niebla brilla a
contraluz.

### Relación con el ray marching del lab

En el lab, cada paso suma `scattering · luz · phase · exp(−opticalThickness) · ds`.
En el path tracer se sortea **un** punto de choque con probabilidad
`extinction · exp(−opticalThickness)`, recorriendo la caja con el mismo bucle hasta un
espesor óptico objetivo. En ese punto el peso queda en `scattering / extinction` (el
albedo) × la luz del sol × la fase. Es la misma integral estimada por Monte Carlo, y desde
ese punto el camino puede seguir rebotando (dispersión múltiple), cosa que el lab no hacía.

## Parámetros de cada imagen

Escena común: suelo en y = 0; árbol principal en (3.2, 0, 12.5), escala 1.3; unos 20 árboles
al fondo (z 21–29); sol con elevación 20°, azimut 20° (detrás del árbol, a la derecha) y
`E_sun` = (8, 6.8, 5.2); cielo con cenit (0.16, 0.30, 0.62) y horizonte (0.65, 0.68, 0.72);
caja de niebla x ∈ [−15, 15], y ∈ [0, 8], z ∈ [0, 30].

| Etapa | Nombre | Niebla | μs | μa | g | Otros |
|---|---|---|---|---|---|---|
| 1 | `01_forest_nofog` | — | — | — | — | maxDepth 12 |
| 2 | `02_fog_single` | homogénea | 0.05 | 0.008 | 0.75 | 1 evento en el medio |
| 3 | `03_fog_multiple` | homogénea | 0.05 | 0.008 | 0.75 | maxDepth 64, ruleta rusa |
| 4 | `04_study_s*_g*` | homogénea | 0.02 / 0.05 / 0.10 | 0.008 | 0 / 0.5 / 0.8 | cuadrícula 3×3 |
| 5 | `05_fog_heterogeneous` | función del lab | 0.6 | 0.06 | 0.8 | noise_scale 0.3, detail 4, H = 2.5, step 0.25, light_steps 32 |

Render final: etapa 5, cámara 3 (plano general), 720×512, 512 spp →
`renders/05_fog_heterogeneous_cam3_512spp.{exr,png}` (1270 s ≈ 21 min con 16 hilos).

Observaciones:
- Etapa 2 → 3: con dispersión múltiple la luz del cielo rellena las sombras de la niebla,
  que se aclara mucho y pierde contraste en los haces.
- Etapa 4: g alto refuerza el halo a contraluz; μs alto blanquea la escena y borra el fondo;
  el ruido crece con g y μs.
- Etapa 5: la densidad del lab (ruido clampado) da bancos de niebla con huecos; con
  `exp(−y/H)` la niebla se concentra a ras de suelo y los haces se recortan contra ella.

## Tests (sección 5)

| Test | Configuración | Esperado | Resultado |
|---|---|---|---|
| Transmitancia | μa = 0.5, grosor 2, fondo B = (0.9, 0.6, 0.3), cámara ortográfica | B·e⁻¹ = 0.3311 | 0.3312 (error 0.03 %) |
| White furnace homogéneo | μs = 2 (espesor óptico 8), albedo 1, g = 0.75, cielo = 1 | 1 | 0.9994 (0.06 %); píxeles 0.92–1.06 |
| White furnace heterogéneo | densidad del lab, μs = 2, albedo 1 | 1 | 1.00001 (0.001 %) |
| Simple vs. múltiple | etapas 2 y 3, misma escena y spp | más brillo en la sombra con múltiple | sí |
| Convergencia | etapa 5, 160×114, 2 renders independientes por N | error ∝ 1/√N (pendiente −0.5) | 16: 0.186 · 64: 0.092 · 256: 0.045 · 1024: 0.023 (pendientes −0.51, −0.51, −0.48) |

Ray marching frente a la integral exacta (20.000 pasos), en tres rayos de unos 30 m por la
niebla de la etapa 5:

| | Rayo 1 | Rayo 2 | Rayo 3 |
|---|---|---|---|
| Referencia exacta | 0.5669 | 0.6020 | 0.8381 |
| Ray marching de cámara (paso 0.25) | 0.5686 | 0.6063 | 0.8366 |
| Delta tracking | 0.5649 | 0.6004 | 0.8378 |
| `lightTransmittance` (32 pasos, lab) | 0.5398 | 0.5829 | 0.8313 |

Con 32 pasos fijos el ray marching del lab subestima la transmitancia hasta un 5 % en rayos
largos (paso de ~1 m). Se reduce subiendo `lightSteps`.

## Rendimiento (OpenMP)

Etapa 5, 320×228, 16 spp:

| Hilos | Tiempo | Speedup |
|---|---|---|
| 1 | 74.2 s | 1.0× |
| 4 | 20.4 s | 3.6× |
| 16 | 8.8 s | 8.4× |

La imagen es idéntica bit a bit con cualquier número de hilos (semilla por píxel).
