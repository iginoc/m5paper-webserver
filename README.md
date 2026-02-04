# M5Paper Stazione Meteo Web

Questo progetto trasforma un M5Paper in una stazione meteo connessa, completamente configurabile tramite un'interfaccia web. Visualizza le condizioni meteorologiche attuali e le previsioni su un display e-ink a basso consumo, con una modalità di deep sleep per massimizzare la durata della batteria.

![Esempio Schermata Meteo](placeholder.jpg) <!-- Placeholder per un'immagine futura -->

## Caratteristiche

- **Interfaccia Web Completa**: Configura le credenziali WiFi, le coordinate geografiche e la chiave API di OpenWeather direttamente dal browser, senza dover modificare il codice.
- **Salvataggio Permanente**: Tutte le impostazioni vengono salvate nella memoria non volatile (Preferences) e persistono dopo il riavvio o il deep sleep.
- **Display Meteo Dettagliato**:
    - Condizioni attuali: temperatura, umidità, descrizione, icona meteo.
    - Qualità dell'aria (AQI).
    - Velocità e direzione del vento (con indicatore grafico).
    - Ora dell'ultimo aggiornamento.
- **Previsioni 24 Ore**: Un grafico a linee mostra l'andamento previsto della temperatura per le successive 24 ore, con icone meteo e probabilità di precipitazioni (POP).
- **Informazioni di Sistema**: Visualizza l'ora, la data e l'indirizzo IP corrente direttamente sul display.
- **Aggiornamento Automatico**: Il meteo si aggiorna automaticamente ogni ora.
- **Risparmio Energetico**: Modalità "Deep Sleep" che spegne il dispositivo tra un aggiornamento e l'altro per una durata della batteria estesa.
- **Layout Verticale**: L'interfaccia è ottimizzata per l'orientamento verticale (540x960).

## Hardware Richiesto

- [M5Stack M5Paper ESP32 Development Kit](https://shop.m5stack.com/products/m5paper-esp32-development-kit-960x540-4-7-e-ink-display-235-ppi)

## Dipendenze Software

Il progetto è sviluppato con [PlatformIO](https://platformio.org/). Le librerie necessarie vengono gestite automaticamente da `platformio.ini`:
- `M5EPD`
- `ArduinoJson`
- Librerie standard ESP32 (WiFi, WebServer, HTTPClient, etc.)

## Installazione e Configurazione

1.  **Clona il Repository**:
    ```bash
    git clone <URL_DEL_TUO_REPOSITORY>
    ```
2.  **Apri con PlatformIO**: Apri la cartella del progetto con Visual Studio Code e l'estensione PlatformIO.
3.  **Compila e Carica**: Compila e carica il firmware sul tuo M5Paper.

### Configurazione Iniziale (WiFi)

Alla prima accensione, o dopo un reset, il dispositivo avvierà una modalità Access Point (AP):
1.  Dal tuo smartphone o computer, connettiti alla rete WiFi chiamata **"Config"**.
2.  Apri un browser e naviga all'indirizzo `http://192.168.4.1`.
3.  Clicca su **"Scansiona Reti WiFi"**, seleziona la tua rete domestica, inserisci la password e clicca su **"Salva"**.
4.  Il dispositivo si riavvierà e tenterà di connettersi alla tua rete WiFi.

### Configurazione Meteo

1.  Dopo il riavvio, lo schermo del M5Paper mostrerà il nuovo indirizzo IP.
2.  Apri un browser sullo stesso network e naviga a quell'indirizzo IP.
3.  Nella sezione **"Impostazioni Meteo"**:
    - Inserisci la tua **Latitudine** e **Longitudine**.
    - Inserisci la tua **chiave API** ottenuta da OpenWeatherMap.
    - Clicca su **"Salva Impostazioni Meteo"**.
4.  Una volta salvate le impostazioni, puoi cliccare su **"Mostra Meteo"** per visualizzare immediatamente i dati, oppure attendere l'aggiornamento orario automatico.

## Utilizzo dell'Interfaccia Web

L'interfaccia web principale offre diverse funzionalità:

- **Scrivi sullo schermo**: Permette di inviare un testo personalizzato al display.
- **Azioni**:
    - `Pulisci Schermo`: Cancella il contenuto del display.
- **Risparmio Energetico**:
    - `Attiva Deep Sleep Loop`: Attiva la modalità di ibernazione profonda. **Attenzione**: una volta attivata, il server web non sarà più disponibile. Per disattivarla, è necessario riavviare il dispositivo tenendo premuto il pulsante centrale per resettare tutte le configurazioni.
- **Impostazioni Meteo**: Per inserire e salvare le coordinate e la chiave API.
- **Meteo**:
    - `Mostra Meteo`: Forza un aggiornamento manuale dei dati meteo sul display.

## Crediti

- I dati meteorologici sono forniti da OpenWeatherMap.