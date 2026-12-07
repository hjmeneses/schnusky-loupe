# Schnusky Loupe for OBS

*English below.*

Filtro para OBS Studio que pone una **lupa** sobre una captura y la mueve con el mouse: amplía lo que está alrededor del cursor dentro de una lente de vidrio. Sirve para tutoriales, demos y transmisiones de código o diseño, donde lo importante es pequeño. Reemplaza al script `obs-zoom-to-mouse`, que dejó de funcionar en OBS 32. Está escrito desde cero como plugin nativo.

<img src="images/lupa.png" alt="Lupa squircle de vidrio con aumento 2x sobre un editor, con bisel, brillo en la orilla y sombra" width="900">

- **Sigue al cursor real** en captura de pantalla, captura de ventana y captura de juego (modo «ventana específica»). Toma la posición de monitores y ventanas del sistema, en pixeles físicos, así que funciona con varios monitores y con escala de pantalla. Para cualquier otra fuente, el área se pone a mano o se usa un punto fijo.
- **Orillas y esquinas:** la lente siempre queda completa dentro del cuadro. Cerca de una orilla el cursor se ve descentrado dentro de ella, pero lo ampliado sigue siendo lo que está junto al cursor y nunca aparece negro.
- **Forma:** círculo, squircle o rectángulo redondeado, con la orilla suavizada a cualquier tamaño.
- **Estilo vidrio** (bisel que dobla la imagen y brillo en la orilla) o **plano**, con marco, sombra y ojo de pez opcional.
- **Aparece y desaparece** con una animación corta. El aumento, el tamaño y el movimiento se suavizan.
- **Guía fuera del aire:** con la lupa oculta y la fuente fuera del programa (vista previa del modo estudio, vista previa de filtros, proyectores), un contorno punteado muestra dónde aparecería. Nunca sale en la transmisión ni en la grabación.

<img src="images/guia.png" alt="Contorno punteado de la lupa sobre la fuente, visible solo fuera del aire" width="900">

### Zoom a pantalla completa

Con una tecla, la lente crece desde donde está hasta llenar el cuadro. Las esquinas se enderezan, el vidrio se desvanece y una onda sale desde el cursor. En pantalla completa:

- **Aumento propio** (1.75× por defecto), más bajo que el de la lupa para que el cambio no maree.
- **Zona muerta** (50 % por defecto): el cursor se mueve libre en el centro de la vista; si sale de esa zona, la vista lo sigue con suavidad, sin rebote y sin salir nunca de la fuente.
- **Onda al cambiar**, con intensidad ajustable (0 la apaga). Al volver, la vista se encoge de regreso a la lupa o a la imagen normal.

<img src="images/pantalla-completa.png" alt="La lente creciendo hasta llenar el cuadro, con una onda que dobla el panel izquierdo" width="900">

**Estado:** versión 0.2.0, compilada para OBS 33 y probada en Windows. En macOS y Linux el plugin se compila, pero todavía no lee el cursor del sistema: ahí solo funciona con **Seguir: punto fijo**.

## Descarga e instalación

Descarga el último [release](https://github.com/hjmeneses/schnusky-loupe/releases/latest) (compilado para OBS 33):

- **Windows:** con OBS cerrado, descomprime el `.zip` en `C:\ProgramData\obs-studio\plugins`.
- **Ubuntu:** `sudo apt install ./schnusky-loupe-<versión>-x86_64-linux-gnu.deb`.
- **macOS:** instala el `.pkg`.

En la fuente: clic derecho → **Filtros** → **+** en «Filtros de efectos» → **Lupa Schnusky**.

## Teclas rápidas

En **Configuración → Atajos de teclado**, bajo el nombre de la fuente que tiene el filtro:

| Tecla | Qué hace |
|---|---|
| Mostrar / ocultar lupa | La abre o la cierra. |
| Mostrar lupa mientras se mantiene | Solo se ve mientras la tecla está presionada. |
| Lupa: más aumento / menos aumento | Multiplica o divide el aumento por 1.25 (de 1.25× a 8×). |
| Lupa: más grande / más chica | Multiplica o divide el tamaño por 1.15 (de 40 a 2000 px). |
| Lupa: zoom a pantalla completa | Entra o sale de la pantalla completa. Funciona aunque la lupa esté oculta. |

Vienen sin tecla asignada. Para usar las de mostrar, desmarca **Mostrar la lupa** en el filtro y la lupa empieza oculta.

## Ajustes

- **Seguir:** el mouse o un punto fijo (en % de la fuente).
- **Área capturada:** automática (pantalla, ventana o juego) o manual, en pixeles de pantalla. **Ocultar cuando el cursor sale de la fuente.**
- **Forma**, **Ancho**, **Alto**, **Aumento** y **Ojo de pez**.
- **Estilo:** vidrio (bisel, refracción y brillo de la orilla) o plano.
- **Marco** y su color, **Sombra** y su tamaño, **Suavizado** del movimiento.
- **Mostrar un contorno donde aparecerá la lupa (solo fuera del aire).**
- **Zoom a pantalla completa**, **Aumento en pantalla completa**, **Zona muerta** y **Onda al cambiar**.

## Compilar

Requiere CMake 3.28+ y Visual Studio 2022 con C++.

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
cmake --install build_x64 --config RelWithDebInfo --prefix release
```

## Transparencia y uso de IA

Siguiendo las [directrices de recursos de OBS](https://obsproject.com/forum/resources/) y la [política de IA de OBS Studio](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **Asistencia de IA:** Este plugin se desarrolló con apoyo de asistentes de programación de IA para la implementación en C, el shader de GPU de la lente, la geometría de monitores y ventanas, el CI multiplataforma y la documentación, bajo dirección, revisión y pruebas del autor.
- **Verificación y pruebas:** Compilado en CI para Windows, macOS y Ubuntu, y probado en vivo en OBS Studio 33 en Windows (centro y esquinas, cursor real en captura de pantalla, guía, teclas de tamaño y de aumento). Los paquetes de macOS y Linux salen del mismo código sin pruebas en hardware.

---

## English

An OBS Studio filter that puts a **loupe** on a capture and moves it with the mouse: it magnifies what is around the cursor inside a glass lens. It is meant for tutorials, demos and code or design streams, where what matters is small. It replaces the `obs-zoom-to-mouse` script, which stopped working in OBS 32, and is written from scratch as a native plugin.

<img src="images/lupa.png" alt="Glass squircle loupe at 2x over an editor, with bezel, edge highlight and shadow" width="900">

- **Follows the real cursor** on display capture, window capture and game capture ("capture specific window" mode). It reads monitor and window positions from the system in physical pixels, so it works with several monitors and with display scaling. For any other source, set the area by hand or use a fixed point.
- **Edges and corners:** the lens always stays fully inside the frame. Near an edge the cursor sits off-center inside it, but what is magnified is still what is next to the cursor, and black never shows.
- **Shape:** circle, squircle or rounded rectangle, anti-aliased at any size.
- **Glass style** (a bezel that bends the image and an edge highlight) or **flat**, with border, shadow and optional fisheye.
- **Appears and disappears** with a short animation. Magnification, size and movement are smoothed.
- **Off-air guide:** while the loupe is hidden and the source is not on program (studio-mode preview, filter preview, projectors), a dashed outline shows where it would appear. It never shows on stream or in recordings.

<img src="images/guia.png" alt="Dashed outline of the loupe over the source, visible only off air" width="900">

#### Fullscreen zoom

With one hotkey, the lens grows from where it is until it fills the frame. The corners straighten, the glass fades out and a ripple spreads from the cursor. In fullscreen:

- **Its own magnification** (1.75× by default), lower than the loupe's so the switch does not make people dizzy.
- **Dead zone** (50 % by default): the cursor moves freely in the middle of the view; once it leaves that zone, the view follows smoothly, without bouncing and without ever leaving the source.
- **Ripple when switching**, with adjustable strength (0 turns it off). On the way back, the view shrinks back into the loupe or the normal image.

<img src="images/pantalla-completa.png" alt="The lens growing to fill the frame, with a ripple bending the left panel" width="900">

**Status:** version 0.2.0, built for OBS 33 and tested on Windows. On macOS and Linux the plugin builds, but it does not read the system cursor yet: there it only works with **Follow: fixed point**.

### Download and install

Download the latest [release](https://github.com/hjmeneses/schnusky-loupe/releases/latest) (built for OBS 33):

- **Windows:** with OBS closed, unzip the `.zip` into `C:\ProgramData\obs-studio\plugins`.
- **Ubuntu:** `sudo apt install ./schnusky-loupe-<version>-x86_64-linux-gnu.deb`.
- **macOS:** install the `.pkg`.

On the source: right-click → **Filters** → **+** under "Effect Filters" → **Schnusky Loupe**.

### Hotkeys

In **Settings → Hotkeys**, under the name of the source that has the filter:

| Hotkey | What it does |
|---|---|
| Show / hide loupe | Opens or closes it. |
| Show loupe while held | Visible only while the key is down. |
| Loupe: zoom in / zoom out | Multiplies or divides magnification by 1.25 (1.25× to 8×). |
| Loupe: bigger / smaller | Multiplies or divides the size by 1.15 (40 to 2000 px). |
| Loupe: fullscreen zoom | Enters or leaves fullscreen. Works even while the loupe is hidden. |

They come unbound. To use the show hotkeys, untick **Show the loupe** in the filter so it starts hidden.

### Settings

- **Follow:** the mouse or a fixed point (in % of the source).
- **Captured area:** automatic (display, window or game) or manual, in screen pixels. **Hide when the cursor leaves the source.**
- **Shape**, **Width**, **Height**, **Magnification** and **Fisheye**.
- **Style:** glass (bezel, refraction and edge highlight) or flat.
- **Border** and its color, **Shadow** and its size, movement **Smoothing**.
- **Show an outline where the loupe will appear (only off air).**
- **Fullscreen zoom**, **Fullscreen magnification**, **Dead zone** and **Ripple when switching**.

### Build

Requires CMake 3.28+ and Visual Studio 2022 with C++.

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
cmake --install build_x64 --config RelWithDebInfo --prefix release
```

### Development Transparency & AI Disclosure

In compliance with the [OBS Project Resource Guidelines](https://obsproject.com/forum/resources/) and the [OBS AI/Machine Learning Policy](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **AI Assistance:** This plugin was developed with the assistance of AI coding tools for the C implementation, the GPU lens shader, monitor and window geometry, cross-platform CI, and documentation, under the author's direction, review, and testing.
- **Verification & Testing:** Built in CI for Windows, macOS, and Ubuntu, and tested live in OBS Studio 33 on Windows (center and corners, real cursor on display capture, guide, size and zoom hotkeys). The macOS and Linux packages are built from the same code and untested on hardware.

## License

GPL-2.0, like the OBS plugin template it is based on.
