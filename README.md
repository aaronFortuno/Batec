# Batec

Reproductor d’àudio i vídeo per a Windows 11 x64. La finestra s’adapta al
que obres. Quan escoltes música pots buscar un passatge a la forma d’ona
o reduir el reproductor a una franja. Quan mires un vídeo pots amagar els
controls i recuperar-los acostant el ratolí a la vora.

**0.1.0 · Primera versió de prova.** Interfície en català. Fitxers locals.
Sense catàleg, compte, telemetria ni servei en segon pla.

## Primers passos

1. Obre Batec i arrossega-hi un fitxer o prem **Ctrl + O**. Pots triar-ne diversos.
2. Prem **Q** per triar una pista de la cua. **Ctrl + Maj + O** n’afegeix més.
3. Per escoltar un passatge en bucle, mantén **Maj** i arrossega sobre la barra.
   També pots prémer **B** a l’inici i al final del passatge. Una tercera pulsació l’esborra.
4. Amb **+** i **−** canvies la velocitat conservant l’afinació. **0** torna a la velocitat original.

| Acció | Drecera |
| --- | --- |
| Pausa o reproducció | Espai |
| Salta 5 s o 1 s | ← / → o Maj + ← / → |
| Ajusta el volum o silencia | ↑ / ↓ o M |
| Pista anterior o següent | H / N |
| Mode compacte d’àudio | C |
| Sempre al davant | P |
| Pantalla completa de vídeo | F o doble clic |
| Torna a la finestra | Esc |
| Ajuda | F1 |

La roda mou la posició sobre la barra temporal, ajusta la velocitat sobre
el multiplicador i canvia el volum a la resta de la finestra. El menú del
botó dret dona accés a les opcions de reproducció.

## Compilació des del codi font

Calen Visual Studio 2022 Build Tools amb C++ per a escriptori, l’SDK
de Windows 11, PowerShell i 7-Zip. Des d’una consola de PowerShell
a l’arrel del repositori:

```powershell
.\tools\dependencies.ps1
.\build.cmd
.\out\Batec.exe
```

El primer pas descarrega una versió concreta de libmpv, comprova el
SHA-256 de l’arxiu i n’extreu la capçalera i la biblioteca. També accepta
`-Cache C:\ruta\als\arxius` si ja tens els paquets. L’executable i
`libmpv-2.dll` van junts a la carpeta `out`. No cal instal·lar cap entorn
de .NET. Si substitueixes la DLL, utilitza una compilació compatible amb
l’API 2 de libmpv per a Windows x64.

## Disseny i límits

- C++17, Win32 i GDI+. libmpv reprodueix el contingut i gestiona la sortida
  de vídeo amb descodificació per maquinari quan està disponible.
- El motor avisa la interfície mitjançant missatges. Durant la reproducció,
  la barra consulta la posició vuit cops per segon. El temporitzador
  s’atura en pausa i amb la finestra minimitzada.
- Media Foundation calcula una vista aproximada de l’ona en un fil de
  baixa prioritat després d’iniciar la reproducció. El límit actual és de
  15 minuts. Els formats que Media Foundation no pot llegir i les peces més
  llargues mantenen la barra temporal.
- La cua funciona en memòria. En tancar es perden les preferències i
  la posició. Cada obertura des de l’Explorador crea una instància.
- Encara no hi ha associacions de fitxer automàtiques, gestió de biblioteques,
  editor de dreceres ni sincronització entre dispositius.

## Proves reproduïbles

```powershell
.\tools\dependencies.ps1 -Tests
.\build.cmd
.\tests\media.ps1
.\tests\check.ps1 -Runs 3
```

El segon paquet, FFmpeg, només s’utilitza per generar mostres locals.
Les proves obren finestres del reproductor amb el so silenciat. Comproven
MP3, WAV, MP4 amb H.264 i AAC, canvis de pista, pausa, salt, velocitat,
bucle, final de pista i un fitxer invàlid. Amb `-BenchmarkOnly -Runs 3`
s’ometen les comprovacions funcionals i es mesura el rendiment.

`ReadyMs` mesura des de l’inici del codi del procés fins al primer
esdeveniment `MPV_EVENT_PLAYBACK_RESTART`. Exclou la creació del procés i
no mesura el so físic ni el primer píxel a la pantalla. La CPU es calcula
sobre 3,5 segons de reproducció i es normalitza pel nombre de processadors
lògics. La memòria resident inclou pàgines compartides. El compromís privat
s’informa per separat. Els resultats depenen del dispositiu, del controlador,
de la càrrega de l’equip i de l’estat de la memòria cau.

## Llicències

El codi de Batec es publica amb [llicència MIT](LICENSE). La DLL és
independent i substituïble. Consulta [les llicències, les fonts i els
paquets de tercers](THIRD_PARTY.md) abans de redistribuir un binari.
