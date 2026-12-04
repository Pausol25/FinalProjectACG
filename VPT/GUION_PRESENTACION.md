# Guion de la presentación — Volumetric Path Tracing (bosque con niebla)

> Formato: lo que hay en **"Decir"** es para leer o parafrasear en voz alta. Lo que hay en
> **"Mostrar"** es lo que tienes en pantalla en ese momento. Duración aproximada: 10–12 min.

---

## 0. Introducción (1 min)

**Mostrar:** el render final `renders/05_fog_heterogeneous_cam3_512spp.png`.

**Decir:**
"Nuestro proyecto es un *path tracer volumétrico* en CPU, escrito en C++ sobre el ray tracer de
los labs. La escena es un bosque con niebla, iluminado por un sol bajo a contraluz, y lo que
queremos conseguir son los haces de luz —los *god rays*— que atraviesan las copas y se ven
gracias a que la niebla dispersa la luz.

El framework de los labs ya sabía lanzar rayos, chocar con superficies y hacer path tracing
sobre superficies. Lo que no sabía era qué pasa cuando la luz cruza algo que no es una
superficie: niebla, humo, nubes. Eso es lo que hemos añadido."

---

## 1. Visión general: cómo se genera una imagen (1 min)

**Mostrar:** `src/main.cpp`, función `raytraceVPT`.

**Decir:**
"Para cada píxel lanzamos muchos rayos desde la cámara —las *muestras por píxel* o spp— con
una pequeña posición aleatoria dentro del píxel, y promediamos el color que devuelve cada uno.
Eso es **Monte Carlo**: estimamos una integral muy complicada, toda la luz que llega al píxel,
haciendo la media de muchas muestras aleatorias. Con pocas muestras la imagen tiene ruido; con
muchas, converge a la imagen correcta.

El bucle está paralelizado con **OpenMP**: las filas de la imagen se reparten entre los
núcleos. Cada píxel tiene su propia semilla aleatoria, así que la imagen sale idéntica bit a
bit con 1 hilo o con 16. Con 16 hilos va unas 8 veces más rápido."

Desde `main.cpp` también se elige qué renderizar con cuatro constantes: `SCENE`, `STAGE`,
`CAMERA_VIEW` y `FINAL_RENDER`.

---

## 2. El medio participante: qué es la niebla (1,5 min)

**Mostrar:** `src/media/medium.h`.

**Decir:**
"La niebla es una caja invisible —una AABB— llena de partículas. Los rayos la cruzan sin
desviarse al entrar, pero dentro pueden chocar con las partículas. Usamos el mismo modelo que
en los labs 3 y 4:

- **Absorción** `μa · densidad`: parte de la luz se pierde.
- **Scattering** `μs · densidad`: parte de la luz cambia de dirección. Por eso la niebla
  *brilla* cuando le da el sol.
- **Extinción** = absorción + scattering.
- **Transmitancia** `T = exp(−espesor óptico)`: la ley de Beer-Lambert. Cuanta más niebla
  atraviesa un rayo, menos luz llega.

Y un dato importante: el **albedo** = scattering / extinción. Es la probabilidad de que, cuando
la luz choca, se disperse en vez de absorberse."

**Mostrar:** `src/media/aabb.h`.

**Decir:**
"Para saber dónde entra y sale el rayo de la caja usamos `intersectAABB`, el método de los
*slabs*, portado directamente del shader GLSL del lab."

---

## 3. Dos tipos de niebla (1,5 min)

### 3.1 Niebla homogénea

**Mostrar:** `src/media/homogeneous.cpp`.

**Decir:**
"En la niebla homogénea la densidad es la misma en toda la caja. Aquí todo tiene fórmula
cerrada:

- La transmitancia es directamente `exp(−μt · distancia)`, como en el Lab 3.
- Para decidir dónde choca el rayo usamos **free-flight sampling**: la distancia al siguiente
  choque sigue una distribución exponencial, y la invertimos: `s = −ln(1−ξ) / μt`, con ξ un
  número aleatorio. Si `s` cae fuera de la caja, el rayo la cruza sin chocar."

### 3.2 Niebla heterogénea

**Mostrar:** `src/media/functionmedium.cpp` y `src/media/noise.h`.

**Decir:**
"En la niebla heterogénea la densidad cambia de un punto a otro. La calculamos con la misma
función del lab: ruido simplex fractal (`snoiseFractal`, 4 octavas) recortado a [0, 1]. Donde
el ruido es negativo la densidad es cero, y así salen bancos de niebla con huecos.

Además añadimos una **caída con la altura**: multiplicamos por `exp(−y / H)`. Así la niebla
se concentra a ras de suelo y se desvanece al subir, como una niebla de bosque real."

---

## 4. ¿Dónde choca el rayo en la niebla heterogénea? (2 min)

**Mostrar:** `sampleDistanceRayMarching` en `functionmedium.cpp`.

**Decir:**
"Aquí no hay fórmula cerrada, porque la densidad cambia por el camino. Pero la idea es la
misma que en la homogénea: lo que sigue una distribución exponencial no es la distancia, sino
el **espesor óptico**.

Entonces hacemos esto:
1. Sorteamos un espesor óptico objetivo: `−ln(1−ξ)`. Es como decir *cuánta niebla puede
   atravesar este rayo*.
2. Avanzamos por la caja a **pasos fijos**, exactamente con el bucle de ray marching del lab,
   sumando `extinción × longitud del paso`.
3. En el paso en el que la suma alcanza el objetivo, calculamos el punto exacto y **ahí choca**.
   Si el rayo sale de la caja antes, no ha chocado.

Es free-flight sampling generalizado: si la densidad fuera constante, este bucle daría
exactamente la fórmula de antes."

**Mostrar:** `sampleDistanceDeltaTracking`.

**Decir:**
"También implementamos una alternativa, **delta tracking** o Woodcock tracking. Hace como si
la niebla fuera homogénea con la densidad máxima, da saltos con la fórmula cerrada, y en cada
salto acepta el choque como real con probabilidad `densidad real / densidad máxima`. Si lo
rechaza, es un *choque nulo* y sigue. La ventaja es que no tiene error por el tamaño de paso:
es insesgado."

---

## 5. Qué pasa cuando el rayo choca con la niebla (2 min)

**Mostrar:** `src/shaders/volpathintegrator.cpp`, función `Li`, el bloque del medio.

**Decir:**
"Esta función es el corazón del path tracer. Para cada rayo:

1. Busca la superficie más cercana.
2. Mira si el rayo atraviesa la caja de niebla y sortea si choca **antes** de esa superficie.
3. Si choca con la niebla, en ese punto hace dos cosas:

   - **Luz directa (next event estimation):** lanza un *shadow ray* hacia el sol. Si no lo
     tapa un árbol, calcula cuánta niebla hay por el camino con la transmitancia —esto es el
     `lightTransmittance()` del lab, ray marching con 32 pasos— y lo multiplica por la
     **función de fase**.
   - **Luz indirecta:** elige una nueva dirección con la función de fase y sigue el camino de
     forma recursiva. El rayo puede volver a chocar con la niebla, con el suelo o con un árbol.
     Esto es la **dispersión múltiple**, que en el lab no teníamos: allí solo había un rebote.

4. Todo se multiplica por el albedo. Fijaos que la transmitancia hasta el punto de choque *no
   aparece*: como hemos elegido el punto con exactamente esa probabilidad, se cancela."

### La función de fase (Henyey-Greenstein)

**Mostrar:** `src/media/phase.h`.

**Decir:**
"La función de fase dice hacia dónde rebota la luz. Usamos Henyey-Greenstein con un parámetro
`g`: con `g > 0` la luz rebota sobre todo hacia delante. Por eso la niebla brilla tanto cuando
miras hacia el sol.

Un detalle: en el shader del lab el coseno se calculaba con `−rayDir`, y eso hacía que `g > 0`
dispersara hacia **atrás**. Lo corregimos para que `g > 0` signifique hacia delante. Además, para
elegir la nueva dirección invertimos la CDF de HG, así el peso de Monte Carlo queda en 1."

---

## 6. Cuándo se para un camino: ruleta rusa (0,5 min)

**Mostrar:** `continuePath` en `volpathintegrator.cpp`.

**Decir:**
"Un rayo podría rebotar para siempre. A partir del tercer rebote tiramos una moneda: la
probabilidad de seguir depende de cuánta energía lleva todavía el camino. Si sobrevive, su
contribución se divide por esa probabilidad, así que el resultado sigue siendo correcto en
media, pero no perdemos tiempo en caminos que casi no aportan."

---

## 7. Superficies, sol y cielo (1 min)

**Mostrar:** `directSurface`, `sky()` y `src/lightsources/directionallight.h`.

**Decir:**
"Si el rayo no choca con la niebla, llega a una superficie y la sombreamos como en el Lab 2:
luz directa del sol y de las luces de área —ahora multiplicada por la transmitancia de la
niebla— más un rebote indirecto con muestreo coseno.

- **El sol** es una luz direccional: todos los rayos llegan paralelos. El framework solo tenía
  luces de área, así que la añadimos aparte.
- **El cielo:** antes, si un rayo no chocaba con nada, devolvía negro. Ahora devuelve un
  degradado de azul arriba a más claro en el horizonte, con un halo alrededor del sol. El cielo
  también ilumina la escena y la niebla."

---

## 8. La escena del bosque (1 min)

**Mostrar:** `src/scenes/scenes.cpp` (`TreeBuilder`) y una imagen de la escena.

**Decir:**
"Toda la escena se genera por código:

- **Árboles por ramificación recursiva:** el tronco se divide en 2 o 3 ramas, cada rama en más
  ramas, durante 4 niveles. Las ramas son **cilindros**, que también hemos añadido nosotros.
  En las puntas ponemos racimos de hojas, y cada hoja es una esfera aplastada con orientación
  aleatoria.
- **Hojas translúcidas** (`leaf.h`): reflejan la luz por un lado y dejan pasar una parte por
  el otro. Por eso las copas se iluminan a contraluz.
- **Suelo procedural** (`proceduralground.h`): manchas de hierba, hierba seca y tierra, hechas
  con el mismo ruido del lab.
- **Aceleración con cajas** (`shapegroup.cpp`): hay miles de hojas. Las agrupamos en cajas
  anidadas —árbol, racimo, hojas— y el rayo solo prueba las hojas de las cajas que atraviesa."

---

## 9. Resultados por etapas (1 min)

**Mostrar:** los renders de cada etapa, uno detrás de otro.

**Decir:**
"Fuimos construyendo el proyecto por etapas:

1. **Sin niebla:** la escena base.
2. **Niebla homogénea con dispersión simple:** aparecen los haces de luz.
3. **Dispersión múltiple:** la luz del cielo rellena las sombras de la niebla; se aclara mucho y
   los haces pierden contraste.
4. **Estudio de parámetros:** una cuadrícula de `g` × `μs`. Con `g` alto el halo a contraluz es
   más fuerte; con `μs` alto la escena se blanquea y desaparece el fondo.
5. **Niebla heterogénea con caída en altura:** el render final. La niebla forma bancos a ras de
   suelo y los haces se recortan contra ella. Son 720×512 píxeles a 512 muestras por píxel:
   unos 21 minutos con 16 hilos."

---

## 10. Validación: cómo sabemos que está bien (1 min)

**Decir:**
"Para no fiarnos solo de que la imagen *se ve bien*, hicimos cuatro tests:

- **Transmitancia:** una niebla que solo absorbe delante de un fondo de color. El resultado
  tiene que ser fondo × `e^(−μa·grosor)`. Error del 0,03 %.
- **White furnace:** una niebla que no absorbe nada, dentro de un cielo blanco. No puede crear
  ni perder luz, así que todos los píxeles deben dar 1. Da 0,9994 en homogénea y 1,00001 en
  heterogénea.
- **Simple vs. múltiple:** con más rebotes hay más luz en las sombras, como se espera.
- **Convergencia:** con 4 veces más muestras, el error baja a la mitad. Es decir, el error va
  como `1/√N`, que es lo que predice Monte Carlo. La pendiente medida es −0,5.

También comparamos el ray marching con una integral exacta: con 32 pasos fijos, el
`lightTransmittance` del lab subestima la transmitancia hasta un 5 % en rayos largos. Se
arregla subiendo el número de pasos."

---

## 11. Cierre (0,5 min)

**Decir:**
"En resumen: partimos del ray marching de los labs, que solo hacía un rebote y era
determinista, y lo convertimos en un path tracer volumétrico con Monte Carlo, que soporta
dispersión múltiple, niebla heterogénea, un sol, un cielo y una escena procedural completa, y
lo validamos con tests cuantitativos. Gracias."

---

## Anexo: preguntas que os pueden hacer

**¿Por qué no usáis free-flight sampling en la niebla heterogénea?**
Sí lo usamos. En la homogénea es la fórmula cerrada `−ln(1−ξ)/μt`. En la heterogénea se
generaliza: lo que se sortea es el espesor óptico `−ln(1−ξ)` y se avanza con ray marching
hasta alcanzarlo. Delta tracking también es free-flight, pero contra una densidad máxima.

**¿Para qué usáis Monte Carlo y para qué ray marching?**
Monte Carlo decide *qué caminos de luz exploramos*: dónde choca el rayo, hacia dónde rebota, si
sigue o se para. Ray marching solo sirve para *medir cuánta niebla hay* en un segmento
(la integral de la densidad), porque con ruido no tiene fórmula cerrada. En la niebla
homogénea no hace falta.

**¿Qué diferencia hay con el lab?**
En el lab el ray marching lo hacía todo: recorría el rayo de cámara sumando luz en cada paso,
sin aleatoriedad y con un solo rebote. Aquí la base es Monte Carlo (dispersión múltiple,
converge al resultado correcto), y el ray marching queda como herramienta para calcular el
espesor óptico.

**¿El ray marching introduce error?**
Sí, un pequeño sesgo que depende del tamaño de paso (`stepLength`) y del número de pasos
hacia la luz (`lightSteps`). Delta tracking no tiene ese error. Lo medimos: hasta un 5 % con
32 pasos en rayos de 30 m.

**¿Por qué desaparece la transmitancia hasta el punto de choque?**
Porque elegimos el punto con probabilidad `extinción · transmitancia`. En el estimador de Monte
Carlo se divide por esa probabilidad, la transmitancia se cancela y solo queda
`scattering / extinción`, el albedo.

**¿Por qué el white furnace demuestra que está bien?**
Si la niebla no absorbe y todo el entorno vale 1, la luz que entra es la misma que sale. Si el
resultado no da 1, estamos creando o perdiendo energía en algún sitio: un peso de Monte Carlo
mal puesto, una pdf incorrecta, etc.

**¿Qué hace la ruleta rusa y por qué no introduce sesgo?**
Corta caminos con poca energía de forma aleatoria. Los que sobreviven se dividen por la
probabilidad de sobrevivir, así que en media el resultado es el mismo.
