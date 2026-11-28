# Qué hemos añadido al framework original

El framework de los labs ya sabía lanzar rayos desde una cámara, chocar con esferas y planos,
y calcular luz rebotando entre superficies (path tracing del Lab 2). Lo que **no** sabía era
qué pasa cuando la luz atraviesa algo que no es una superficie: niebla, humo, nubes. Eso es
lo que hemos añadido.

---

## 1. La niebla (el "medio")

**Qué es:** una caja invisible llena de niebla. Los rayos la atraviesan sin desviarse al
entrar, pero dentro pueden chocar con las partículas de niebla.

**Qué pasa cuando la luz cruza la niebla:**
- **Absorción** (`μa`): parte de la luz se pierde.
- **Scattering** (`μs`): parte de la luz cambia de dirección. Por eso la niebla "brilla" cuando
  le da el sol.
- **Transmitancia:** cuánta luz consigue cruzar. Cuanta más niebla, menos luz pasa:
  `T = exp(−espesor óptico)` (Beer-Lambert, como en el Lab 3).

**Dos tipos de niebla:**
- **Homogénea:** la misma densidad en toda la caja.
- **Heterogénea:** la densidad cambia de un punto a otro según el ruido (`snoise`) del lab.
  Queda más densa abajo y se va desvaneciendo al subir.

📁 `src/media/`

---

## 2. Cómo encuentra el rayo un choque con la niebla

En el Lab 3/4 recorríamos la caja a **pasos fijos** y en cada paso sumábamos un poco de luz.

Aquí usamos **el mismo bucle de pasos**, pero con un truco: al empezar se elige al azar
"cuánta niebla puede atravesar este rayo", y el rayo avanza paso a paso hasta gastarla.
Donde se acaba, **ahí choca**. Si sale de la caja antes, no ha chocado.

¿Por qué al azar? Porque repitiendo esto muchas veces por píxel (las "spp") y promediando, se
obtiene la imagen correcta. Eso es Monte Carlo, la base del path tracing.

---

## 3. Qué hace el rayo cuando choca con la niebla

1. **Mira al sol** (shadow ray): ¿llega luz del sol hasta este punto? ¿Cuánta niebla hay por
   el camino? Se calcula con el mismo `lightTransmittance()` del lab.
2. **Función de fase (Henyey-Greenstein):** decide hacia dónde rebota la luz. Con `g > 0` la
   niebla rebota la luz sobre todo **hacia delante**. Por eso a contraluz se ve tan brillante.
3. **Sigue rebotando:** el rayo sale en otra dirección y puede volver a chocar con la niebla,
   con el suelo o con un árbol. Eso es la **dispersión múltiple**. En el lab solo había un
   rebote.

---

## 4. Cuándo se para un camino: la ruleta rusa

Un rayo podría rebotar para siempre. Para evitarlo, a partir del 3.er rebote se tira una
"moneda": si el camino ya aporta poca luz, es más probable que se pare. Si sobrevive, su
aportación se multiplica para compensar. Así no se pierde energía y no se calculan caminos
inútiles.

📁 `src/shaders/volpathintegrator.cpp`

---

## 5. El sol

Una luz **direccional**: todos sus rayos llegan paralelos, como los del sol de verdad. El
framework solo tenía luces de área (cuadrados que brillan), así que la hemos añadido aparte.

📁 `src/lightsources/directionallight.h`

---

## 6. El cielo

Antes, si un rayo no chocaba con nada, devolvía negro. Ahora devuelve el **color del cielo**:
azul arriba, más claro en el horizonte, con un halo alrededor del sol. El cielo también
ilumina la escena y la niebla.

---

## 7. La escena del bosque

El framework solo tenía esferas, planos y cuadrados. Hemos añadido:

- **Cilindros:** para el tronco y las ramas.
- **Árboles generados por código:** el tronco se divide en ramas, las ramas en más ramas…, y
  en las puntas se ponen racimos de hojas. Cada hoja es una esfera aplastada.
- **Hojas translúcidas:** dejan pasar un poco de luz, como las de verdad a contraluz.
- **Suelo con textura:** manchas de hierba, hierba seca y tierra hechas con el ruido del lab.
- **Grupos con caja envolvente:** con miles de hojas, probar cada rayo contra todas sería
  lentísimo. Se agrupan en cajas (árbol → racimo → hojas) y solo se miran las hojas de las
  cajas que el rayo atraviesa.

📁 `src/shapes/cylinder.*`, `src/shapes/shapegroup.*`, `src/materials/`, `src/scenes/`

---

## 8. Funciones que vienen del lab

Portadas de GLSL a C++ casi línea a línea:

- `intersectAABB`: dónde entra y sale un rayo de una caja.
- `snoise` / `snoiseFractal`: el ruido para la densidad de la niebla y la textura del suelo.
- `henyeyGreenstein`: la función de fase. Hemos corregido el signo del ángulo para que
  `g > 0` signifique "hacia delante".
- `lightTransmittance`: la luz del sol que atraviesa la niebla, a pasos fijos.

---

## 9. Más rápido: varios núcleos (OpenMP)

La imagen se reparte por filas entre todos los núcleos del ordenador. Con 16 hilos va unas
**8 veces más rápido**, y la imagen sale **exactamente igual** que con uno solo.

---

## 10. Tests para comprobar que está bien

| Test | Qué comprueba | Resultado |
|---|---|---|
| Transmitancia | Una niebla que solo absorbe atenúa el fondo según Beer-Lambert | ✅ error 0.03 % |
| White furnace | Una niebla que no absorbe nada, dentro de un cielo blanco, no puede crear ni perder luz: todo debe dar 1 | ✅ 0.9994 y 1.00001 |
| Simple vs. múltiple | Con más rebotes la niebla se aclara | ✅ |
| Convergencia | Con 4 veces más muestras, el ruido se reduce a la mitad | ✅ |

---

## 11. Otros cambios pequeños

- **`main.cpp`:** un selector simple (`SCENE`, `STAGE`, `CAMERA_VIEW`, `FINAL_RENDER`) para
  elegir qué renderizar.
- **Imágenes con nombre:** se guardan en `renders/` (y los tests en `test_renders/`), en EXR y
  en PNG, en vez de sobrescribir siempre `output.exr`.
- **Limpieza:** se han quitado los shaders y las escenas de los Labs 1 y 2 que ya no se usaban.
