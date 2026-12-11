# Bipolar — Specifica UI (versione 0, milestone 1)

Questo documento descrive **esattamente** la UI che c'è oggi nel codice, più le parti già previste
per le milestone successive, così puoi rifinirla in Figma. Quando il design Figma è pronto, il codice
verrà adattato al design (colori, misure, componenti).

Screenshot dello stato attuale: `docs/ui/canvas-v0.png` (1280 × 760, zoom 1).

---

## 1. Finestra

| Voce | Valore |
|---|---|
| Dimensione iniziale | **1200 × 760** px (lo screenshot è 1280 × 760) |
| Ridimensionabile | sì, da **900 × 560** a 3000 × 2000 |
| Struttura | **Barra globale** in alto (altezza **92 px**) + **Tela** sotto (tutto il resto) |
| Riferimento | ComfyUI (nodi come schede, knob dentro i nodi, cavi curvi colorati per tipo) |

Tutte le misure sono in pixel "logici" (a zoom 1, densità 1x). Su schermi Retina si raddoppia tutto
automaticamente: in Figma lavora a 1x.

---

## 2. Colori (da trasformare in *Variables* di Figma)

| Nome | Hex | Uso |
|---|---|---|
| `background` | `#121419` | sfondo della tela e della finestra |
| `grid` | `#1D2027` | puntini della griglia (ogni 24 px, 1.5 px) |
| `panel` | `#1A1D23` | barra globale, menu, tooltip |
| `nodeBody` | `#22252D` | corpo del nodo, sfondo del tuner |
| `nodeTitle` | `#2C3039` | barra titolo del nodo, pulsanti, combo |
| `border` | `#3A3F4B` | bordi, traccia dei knob, separatori |
| `text` | `#D9DDE6` | testo principale |
| `textDim` | `#858C9C` | etichette, nomi porte, testo secondario |
| `accent` | `#9B7DFF` | selezione, valore dei knob, nodi Input/Output (al 35%) |
| `audio` | `#4FC3F7` | cavi e porte **audio** |
| `cv` | `#FFB74D` | cavi e porte **CV** (controllo) |
| `on` | `#66E08A` | nodo attivo (icona power), meter |
| `error` | `#FF6B6B` | messaggi di errore, meter in clip |

Futuro: un terzo tipo di cavo **pitch/nota** (milestone 3) avrà un suo colore — proponilo tu.

---

## 3. Tipografia

Oggi: font di sistema di JUCE (sans-serif). Proponi tu il font (deve essere incluso nel plugin, quindi
con licenza libera, es. Inter, IBM Plex Sans, JetBrains Mono per i numeri).

| Elemento | Dimensione | Peso |
|---|---|---|
| Logo "BIPOLAR" | 20 | bold |
| Titolo nodo | 13 | bold |
| Titoli sezione barra (INPUT, TUNER…) | 10 | bold, maiuscolo, `textDim` |
| Etichette knob, nomi porte | 11 | regular, `textDim` |
| Testo combo | 11 | regular |
| Nome patch | 14 | bold |
| Nota del tuner | 22 | bold |
| Barra di stato | 12 | regular |

---

## 4. Barra globale (altezza 92 px)

Da sinistra a destra, margini 8 px orizzontali / 6 px verticali:

1. **Logo** "BIPOLAR" — area 130 px.
2. **INPUT** — 4 knob da 54 px di larghezza: `Gain` (−24…+24 dB), `Gate` (soglia −96…−20 dB,
   −96 = "Off"), `Hold` (0…500 ms), `Release` (5…1000 ms).
3. **TUNER** — riquadro 150 px: nota grande (verde `on` se entro ±3 cent, arancio `cv` se fuori),
   a destra cent e Hz; sotto una barra orizzontale ±50 cent con tacca centrale e indicatore. Senza
   nota: "--".
4. **OUTPUT** — 2 knob: `Slam` (0…1, compressore pesante), `Level` (−60…+12 dB).
5. **SCENE** — 8 pulsanti quadrati (34 × 30) numerati 1–8. Quello attivo è pieno `accent`.
   Le scene memorizzate hanno il numero chiaro (`text`), quelle vuote scuro.
   Sotto: pulsante largo **"Salva scena"** (memorizza knob e bypass di tutti i nodi nella scena attiva).
6. **PATCH** — area 230 px a destra: nome della patch (centrato) e 3 pulsanti `Nuova` · `Apri` · `Salva`.

Ogni sezione ha il titolo in alto (altezza 14 px). I knob hanno l'etichetta sotto (14 px).

---

## 5. Tela

- Sfondo `background` con griglia a puntini ogni 24 px.
- **Pan**: trascina lo sfondo. **Zoom**: rotella, da 40% a 160%, centrato sul mouse.
- **Doppio clic** o **tasto destro** sullo sfondo: menu "Aggiungi nodo", con sezioni per categoria
  (oggi: *Utility*, *Bridge & Foundation*). In futuro (milestone 6) diventa una **casella di ricerca**
  come in ComfyUI: progettala già.
- **Barra di stato** in basso a sinistra (altezza 24 px, sopra la tela): mostra un suggerimento fisso
  (`textDim`) oppure, per 5 secondi, un messaggio (`text`) o un errore (`error`). Esempio di errore:
  *"Questo collegamento crea un anello: il suono può tornare indietro solo passando da un nodo Feedback"*.

### 5.1 Nodo (scheda)

```
   ┌──────────────────────────────┐
   │ Titolo                   ⏻  │  ← barra titolo 26 px, angoli 6 px
   │ ▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬  │  ← meter livello 2 px (in fondo al titolo)
  ●│ In                     Out  │●  ← righe porte, 18 px l'una
  ●│ Gain CV                      │
   │  ( )     ( )     ( )        │  ← griglia knob: celle 56 × 64
   │ Gain     Pan    CV Depth    │
   └──────────────────────────────┘
```

| Voce | Valore |
|---|---|
| Larghezza | max(150, colonne × 56 + 16) + 14 di margine per le porte (Input/Output: min 110) |
| Colonne knob | 3 (4 se il nodo ha più di 9 controlli, es. Mixer) |
| Cella controllo | 56 × 64: knob 48 × 46 in alto, etichetta 16 px sotto |
| Angoli | 6 px |
| Bordo | 1 px `border`; **selezionato**: 2 px `accent` |
| Titolo | 13 bold, padding sinistro 9 px |
| Icona power (bypass) | 18 × 18 a destra del titolo: verde `on` = attivo, grigio `textDim` = bypass |
| Meter | linea 2 px sotto il titolo: traccia `border`, riempimento `on` (−60…0 dB), `error` sopra −1 dB |
| Nodo in bypass | tutto sotto il titolo coperto da `background` al 55% |
| Nodi Input / Output | barra titolo `accent` al 35%, senza power |

**Porte**: cerchio 12 px centrato sul bordo della scheda (metà fuori), contorno 1.6 px nel colore del tipo
(`audio` o `cv`); **pieno** se collegato, vuoto se libero. Ingressi a sinistra, uscite a destra, prima le
porte audio poi quelle CV. Nome della porta accanto (11, `textDim`).

**Controlli dentro il nodo** (3 tipi):
- **Knob** rotativo: traccia 3 px `border` (arco ~300°), valore 3 px `accent`, centro pieno
  (`nodeTitle` schiarito), lancetta 2 px `text`. I parametri bipolari (es. Pan) partono dal centro.
  Durante il trascinamento compare una nuvoletta con il valore (es. "−4.0 dB", "1.20 kHz").
  Doppio clic = valore di default.
- **Interruttore** (es. Phase, Mute): pulsante 48 × 22, testo = prima parola del nome; acceso = `accent`.
- **Menu** (es. Mode del Splitter: Copie / 2 bande / 3 bande): combo 56 × 22, testo 11, triangolino a destra.

### 5.2 Cavi

- Curva di Bézier orizzontale: punti di controllo a ±max(40, metà distanza orizzontale).
- Due tratti sovrapposti: **alone** largo 5–9 px (alpha 0.18–0.43) + **linea** 2.2 px (alpha 0.55–1).
  Spessore e luminosità dell'alone seguono il livello del segnale del nodo sorgente: **il cavo "pulsa"
  con il suono**.
- Colore per tipo: audio `#4FC3F7`, CV `#FFB74D`.
- **Cavo in costruzione** (mentre trascini): tratteggiato 6/4, 2 px.

### 5.3 Interazioni (oggi)

| Azione | Risultato |
|---|---|
| Trascina il titolo / il corpo del nodo | sposta il nodo |
| Trascina da una porta a un'altra | crea il cavo (in qualunque direzione) |
| Trascina da un ingresso già collegato | stacca il cavo e lo porti altrove (rilasciando nel vuoto lo elimini) |
| Tasto destro su un cavo | menu "Scollega cavo" |
| Tasto destro su un nodo | menu "Bypass/Attiva", "Elimina" |
| Clic sull'icona power | bypass on/off |
| Canc / Backspace | elimina il nodo selezionato (la catena si richiude da sola) |
| Collegamento non valido | non si crea, messaggio rosso nella barra di stato |

---

## 6. Nodi disponibili oggi e loro controlli

| Nodo | Porte | Controlli |
|---|---|---|
| **Input** / **Output** | Out / In | nessuno |
| **Splitter / Crossover** | In → Low/A, Mid/B, High/C | Mode (menu), Low X (40–1000 Hz), High X (300–8000 Hz) |
| **Mixer** | In 1–4 → Out | per ogni ingresso: Level, Pan, Phase, Mute; Master |
| **Gain / VCA** | In, Gain CV → Out | Gain, Pan, CV Depth |
| **Feedback** | In → Out | Amount (0–0.95), Extra Delay (0–500 ms), Tone |
| **Clean DI** | In → Out | Level, Phase, Align (0–5 ms), Low Cut, High Cut |

Nelle prossime milestone arrivano ~30 nodi (alcuni con molti controlli, come Dual Amp). Pensa a:
nodi **compressi/espandibili**, **pagine o sezioni** dentro i nodi grandi, e uno spazio per un
piccolo **display** (es. curva EQ, riduzione di gain del compressore, forma d'onda LFO).

---

## 7. Già previsto per le milestone successive (da progettare)

Così il design Figma può già tenerne conto:

1. **Tre livelli d'uso** (milestone 6): **Play** (solo patch, scene e Macro Bar, niente cavi — è la
   vista live), **Edit** (grafo visibile, knob e bypass), **Build** (aggiungere nodi, cavi, modulazioni).
   Serve un selettore di vista.
2. **Macro Bar** fissa: 16 macro (knob grandi con nome assegnabile), collegabili a qualsiasi knob.
3. **Modulazione "trascina sul knob"** (milestone 3): trascini da un'uscita CV (es. LFO) direttamente
   su un knob; il knob mostra un **anello** con la profondità della modulazione.
4. **Casella di ricerca** per aggiungere nodi (doppio clic).
5. **Gruppi colorati**, **nodi collassabili**, **punti di reroute** per i cavi lunghi, **minimappa**,
   **schermo intero**, **solo** per nodo.
6. **Morph tra scene** (tempo 0…qualche centinaio di ms).
7. **Live** (milestone 7): pulsanti grandi leggibili sul palco, tuner a tutto schermo con mute,
   setlist, "Panic bypass".
8. Pitch tracking: la UI deve dire che i nodi che seguono la nota rispondono dopo ~24–32 ms sulle
   corde basse (mai "istantaneo").

---

## 8. Come consegnare il design da Figma

Per poterlo usare direttamente:

- **Variables** per i colori (con gli stessi nomi della tabella §2, o nuovi nomi se li cambi) e per le
  misure principali (altezza barra, celle knob, raggi).
- **Componenti** con varianti: `Node` (normale / selezionato / bypass / collassato), `Port`
  (audio / cv / pitch × libero / collegato), `Knob` (normale / modulato / trascinato),
  `Toggle`, `Combo`, `SceneButton` (vuota / memorizzata / attiva), `Cable` (audio / cv, a riposo / con segnale).
- Un frame per vista: **Play**, **Edit**, **Build** a 1200 × 760 (e una versione piccola 900 × 560).
- Auto-layout dove possibile: mi dice come si comporta la UI quando la finestra cambia dimensione.
- Mandami il link al file Figma: lo leggo direttamente da qui (connettore Figma) per prendere colori,
  misure e componenti.
