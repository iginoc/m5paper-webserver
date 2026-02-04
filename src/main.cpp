#include <M5EPD.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <SPIFFS.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>

// Includi qui il file del font. Assicurati che il file Font72rle.h si trovi
// in una cartella 'Fonts' dentro la cartella 'src' o 'include' del tuo progetto.
// #include "Fonts/Font72rle.h"
// I font standard (come la famiglia FreeSans) sono già inclusi dalla libreria M5EPD.h.
// Aggiungere di nuovo gli #include qui causa errori di "ridefinizione" durante la compilazione.

// Oggetti per il display e le preferenze
M5EPD_Canvas canvas(&M5.EPD);
Preferences preferences;

// Oggetto per il server web
WebServer server(80);
DNSServer dnsServer;
M5EPD_Canvas clockCanvas(&M5.EPD);

// Variabili per le credenziali WiFi
String ssid = "";
String password = "";

// Variabili per le impostazioni meteo
String latitude = "";
String longitude = "";
String openWeatherApiKey = "";

// Variabili per l'ora
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 3600; // GMT+1
const int   daylightOffset_sec = 3600; // Ora legale
String lastWeatherUpdate = "N/A";
char timeStr[20]; // DD/MM HH:MM
int lastMinute = -1;

// Variabile globale per il font corrente (default)
String currentFontName = "FreeSansBold18pt7b";

// Prototipi delle funzioni (Necessari per PlatformIO/C++)
void setupAP(void);
void connectToWiFi(void);
void startWebServerAP();
void startWebServer();
void handleRootAP();
void handleScan();
void handleSave();
void handleRoot();
void handleDisplay();
void handleClear();
void handleScreenshot();
void handleEnableDeepSleep();
void handleWeather();
void handleSaveWeather();
void drawWindArrow(int x, int y, int degrees);
void drawWeatherIcon(int x, int y, String icon);
const GFXfont* getFontFromName(String fontName);
String normalizeText(String text);
void drawClock(m5epd_update_mode_t updateMode);
void updateWeather(bool sendResponse);

void setup() {
  // Inizializzazione del dispositivo M5Paper
  M5.begin();
  // Aggiorna lo stato dei pulsanti
  M5.update();

  bool reset_mode = M5.BtnP.isPressed();

  // Se il pulsante centrale (BtnP) è premuto all'avvio, cancella la configurazione WiFi
  if (reset_mode) {
    preferences.begin("wifi-creds", false);
    preferences.clear();
    preferences.end();
    preferences.begin("weather-creds", false);
    preferences.clear();
    preferences.end();
    preferences.begin("system-settings", false);
    preferences.clear();
    preferences.end();

    ssid = ""; // Forza la modalità AP
  } else {
    // Carica le credenziali WiFi salvate
    preferences.begin("wifi-creds", false);
    ssid = preferences.getString("ssid", "");
    password = preferences.getString("password", "");
    preferences.end();
    // Carica le credenziali meteo salvate
    preferences.begin("weather-creds", false);
    latitude = preferences.getString("lat", "");
    longitude = preferences.getString("lon", "");
    openWeatherApiKey = preferences.getString("apiKey", "");
    preferences.end();
    // Carica le impostazioni di sistema
    preferences.begin("system-settings", false);
    currentFontName = preferences.getString("font", "FreeSansBold18pt7b");
    preferences.end();
  }

  // Ora che la rotazione è definita, imposta il display e la canvas
  M5.EPD.SetRotation(0); // Sempre Portrait
  M5.EPD.Clear(true);
  canvas.createCanvas(M5EPD_PANEL_W, M5EPD_PANEL_H); // 540x960

  canvas.setTextSize(3);
  canvas.setTextWrap(true, false);

  // Ora è sicuro disegnare
  if(!SPIFFS.begin(true)){
      canvas.drawString("Errore SPIFFS", 20, 20);
      canvas.pushCanvas(0,0,UPDATE_MODE_GC16);
      return;
  }

  if (reset_mode) {
    canvas.fillCanvas(0);
    canvas.drawString("Tasto centrale premuto.", 20, 20);
    canvas.drawString("Configurazione cancellata.", 20, 60);
    canvas.drawString("Avvio hotspot...", 20, 100);
    canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);
    delay(2000);
  }

  // Logica Deep Sleep Loop
  if (ssid != "" && preferences.getBool("deepSleep", false)) { // Rileggi per sicurezza o usa var locale
      // Inizializza canvas orologio (necessaria per updateWeather)
      clockCanvas.createCanvas(220, 40);
      clockCanvas.setTextSize(3);
      clockCanvas.setTextDatum(TR_DATUM);

      // Connessione WiFi specifica per Deep Sleep (senza avviare server web)
      WiFi.begin(ssid.c_str(), password.c_str());
      int attempts = 0;
      while (WiFi.status() != WL_CONNECTED && attempts < 20) {
        delay(500);
        attempts++;
      }

      if (WiFi.status() == WL_CONNECTED) {
         configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
         updateWeather(false);
         
         struct tm timeinfo;
         getLocalTime(&timeinfo);
         // Calcola secondi alla prossima ora
         int secondsToSleep = 3600 - (timeinfo.tm_min * 60 + timeinfo.tm_sec);
         if (secondsToSleep <= 0) secondsToSleep = 60;

         esp_sleep_enable_timer_wakeup(secondsToSleep * 1000000ULL);
         esp_deep_sleep_start();
      } else {
         // Se fallisce la connessione, dormi 5 minuti e riprova
         esp_sleep_enable_timer_wakeup(300 * 1000000ULL);
         esp_deep_sleep_start();
      }
  }

  if (ssid == "") {
    // Se non ci sono credenziali o sono state cancellate, avvia l'hotspot
    setupAP();
  } else {
    // Altrimenti, connettiti al WiFi e avvia il server web
    connectToWiFi();
  }
}

void loop() {
  if (ssid == "") {
    // In modalità Access Point, gestisci le richieste DNS
    // (necessario per il captive portal)
    dnsServer.processNextRequest();
  }
  // Gestisci le richieste del client al server web in entrambe le modalità
  server.handleClient();

  // Logica di aggiornamento dell'orologio
  if (WiFi.status() == WL_CONNECTED) {
    struct tm timeinfo;
    if(getLocalTime(&timeinfo)){
        if (timeinfo.tm_min != lastMinute) {
            drawClock(UPDATE_MODE_DU4);
            if (timeinfo.tm_min == 0) {
                updateWeather(false);
            }
        }
    }
  }
}

void setupAP(void) {
  // Configura l'M5Paper come Access Point
  WiFi.softAP("Config");

  // Avvia il server DNS per il captive portal.
  // Risponde a tutte le richieste con l'IP dell'AP.
  dnsServer.start(53, "*", WiFi.softAPIP());

  // Disegna le istruzioni sul display
  canvas.fillCanvas(0);
  canvas.drawString("1. Connettiti a 'M5Paper-Config'", 20, 20);
  canvas.drawString("2. Apri il browser all'indirizzo:", 20, 60);
  canvas.drawString("   192.168.4.1", 20, 100);
  canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);

  // Avvia il server web per la configurazione
  startWebServerAP();
}

void connectToWiFi(void) {
  // Connettiti alla rete WiFi
  WiFi.begin(ssid.c_str(), password.c_str());

  canvas.fillCanvas(0);
  canvas.drawString("Connessione a: " + ssid, 20, 20);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    canvas.drawString(".", 20 + (attempts * 10), 60);
    canvas.pushCanvas(0, 0, UPDATE_MODE_DU4);
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    // Configura e sincronizza l'ora
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
    clockCanvas.createCanvas(220, 40);
    clockCanvas.setTextSize(3);
    clockCanvas.setTextDatum(TR_DATUM);

    // Mostra sempre la schermata di connessione con IP
    canvas.fillCanvas(0);
    canvas.setTextDatum(TL_DATUM);
    canvas.setTextSize(3);
    canvas.drawString("Connesso!", 20, 100);
    canvas.drawString("IP: " + WiFi.localIP().toString(), 20, 140);

    // Se il meteo è configurato, mostralo subito
    if (latitude != "" && longitude != "" && openWeatherApiKey != "") {
        canvas.drawString("Caricamento meteo...", 20, 180);
        canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);
        drawClock(UPDATE_MODE_GC16);
        delay(3000); // Attendi 3 secondi per leggere l'IP
        updateWeather(false);
    } else {
        // Altrimenti mostra la schermata di connessione standard
        canvas.drawString("Configura il meteo via web.", 20, 180);
        canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);
        drawClock(UPDATE_MODE_GC16);
    }

    startWebServer();

  } else {
    // Se la connessione fallisce, cancella le credenziali e riavvia in modalità AP
    canvas.drawString("Connessione fallita.", 20, 100);
    canvas.drawString("Riavvio in modalità AP.", 20, 140);
    canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);
    delay(3000);
    preferences.begin("wifi-creds", false);
    preferences.clear();
    preferences.end();
    ESP.restart();
  }
}

void startWebServerAP() {
  server.on("/", HTTP_GET, handleRootAP);
  server.on("/scan", HTTP_GET, handleScan);
  server.on("/save", HTTP_POST, handleSave);
  // Gestisce il captive portal: reindirizza qualsiasi altra richiesta
  // alla pagina di configurazione principale.
  server.onNotFound([]() {
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString(), true);
    server.send(302, "text/plain", "Redirecting to configuration page");
  });
  server.begin();
}

void startWebServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/display", HTTP_POST, handleDisplay);
  server.on("/clear", HTTP_POST, handleClear);
  server.on("/screenshot", HTTP_GET, handleScreenshot);
  server.on("/enabledeepsleep", HTTP_POST, handleEnableDeepSleep);
  server.on("/weather", HTTP_POST, handleWeather);
  server.on("/saveweather", HTTP_POST, handleSaveWeather);
  server.begin();
}

// Gestisce la pagina principale dell'Access Point
void handleRootAP() {
  String html = "<html><head><title>Configurazione WiFi M5Paper</title></head><body>";
  html += "<h1>Configura il WiFi del tuo M5Paper</h1>";
  html += "<p><a href='/scan'><button>Scansiona Reti WiFi</button></a></p>";
  html += "</body></html>";
  server.send(200, "text/html", html);
}

// Gestisce la scansione delle reti WiFi
void handleScan() {
  String html = "<html><head><title>Reti WiFi</title></head><body>";
  html += "<h1>Seleziona una Rete</h1>";
  int n = WiFi.scanNetworks();
  if (n == 0) {
    html += "<p>Nessuna rete trovata</p>";
  } else {
    html += "<form action='/save' method='POST'>";
    for (int i = 0; i < n; ++i) {
      html += "<input type='radio' name='ssid' value='" + WiFi.SSID(i) + "'>" + WiFi.SSID(i) + " (" + WiFi.RSSI(i) + "dBm)<br>";
    }
    html += "<br>Password: <input type='password' name='password'><br>";
    html += "<input type='submit' value='Salva'>";
    html += "</form>";
  }
  html += "</body></html>";
  server.send(200, "text/html", html);
}

// Gestisce il salvataggio delle credenziali
void handleSave() {
  ssid = server.arg("ssid");
  password = server.arg("password");

  // Salva le credenziali nella memoria non volatile
  preferences.begin("wifi-creds", false); // false = read/write
  preferences.putString("ssid", ssid);
  preferences.putString("password", password);
  preferences.end();

  // Invia una risposta al browser prima di procedere
  String html = "<html><head><title>Salvataggio</title></head><body>";
  html += "<h1>Credenziali salvate!</h1>";
  html += "<p>Provo a connettermi alla rete: " + ssid + ".<br>Controlla lo schermo del dispositivo per l'indirizzo IP.</p>";
  html += "</body></html>";
  server.send(200, "text/html", html);
  delay(100); // Breve attesa per assicurarsi che la risposta sia inviata

  // Ferma i servizi della modalità AP e tenta la connessione al WiFi
  dnsServer.stop();
  server.stop();
  WiFi.softAPdisconnect(true);
  
  connectToWiFi();
}

// Gestisce la pagina di presentazione
void handleRoot() {
  String html = "<html><head><title>Benvenuto su M5Paper!</title>";
  html += "<style>body { font-family: sans-serif; text-align: center; padding: 30px; } input, select, button { padding: 10px; margin: 5px; } input[type=text] { width: 80%; max-width: 400px; } input[type=submit], button { cursor: pointer; }</style>";
  html += "</head><body>";
  html += "<h1>Ciao dal tuo M5Paper!</h1>";

  M5.SHT30.UpdateData();
  float temp = M5.SHT30.GetTemperature();
  float hum = M5.SHT30.GetRelHumidity();
  html += "<p>Questo &egrave; un server web ospitato su un M5Paper.</p>";
  html += "<p>Indirizzo IP: " + WiFi.localIP().toString() + "</p>";
  html += "<h2>Stato Sensori</h2>";
  html += "<p>Temperatura: " + String(temp, 1) + " &deg;C</p>";
  html += "<p>Umidit&agrave;: " + String(hum, 0) + " %</p>";
  html += "<h2>Scrivi sullo schermo</h2>";
  html += "<form action='/display' method='POST'>";
  html += "<input type='text' name='message' placeholder='Scrivi qui...' required><br><br>";
  html += "<label for='font-select'>Scegli un font:</label>";
  html += "<select name='font' id='font-select'>";
  html += "<option value='FreeSans12pt7b'" + String(currentFontName == "FreeSans12pt7b" ? " selected" : "") + ">FreeSans 12pt</option>";
  html += "<option value='FreeSansBold12pt7b'" + String(currentFontName == "FreeSansBold12pt7b" ? " selected" : "") + ">FreeSans Bold 12pt</option>";
  html += "<option value='FreeSans18pt7b'" + String(currentFontName == "FreeSans18pt7b" ? " selected" : "") + ">FreeSans 18pt</option>";
  html += "<option value='FreeSansBold18pt7b'" + String(currentFontName == "FreeSansBold18pt7b" ? " selected" : "") + ">FreeSans Bold 18pt</option>";
  html += "<option value='FreeSansBold24pt7b'" + String(currentFontName == "FreeSansBold24pt7b" ? " selected" : "") + ">FreeSans Bold 24pt</option>";
  html += "</select><br><br>";
  html += "<input type='submit' value='Visualizza'>";
  html += "</form>";
  html += "<h2>Azioni</h2>";
  html += "<form action='/clear' method='POST'>";
  html += "<input type='submit' value='Pulisci Schermo'>";
  html += "</form>";
  html += "<form action='/screenshot' method='GET' target='_blank'>";
  html += "<input type='submit' value='Screenshot'>";
  html += "</form>";

  html += "<h2>Risparmio Energetico</h2>";
  html += "<form action='/enabledeepsleep' method='POST'>";
  html += "<p>Attiva aggiornamento orario e deep sleep (Web server disattivato).</p>";
  html += "<input type='submit' value='Attiva Deep Sleep Loop'>";
  html += "</form>";

  html += "<h2>Impostazioni Meteo</h2>";
  html += "<form action='/saveweather' method='POST'>";
  html += "Latitudine: <input type='text' name='lat' value='" + latitude + "'><br>";
  html += "Longitudine: <input type='text' name='lon' value='" + longitude + "'><br>";
  html += "OpenWeather API Key: <input type='text' name='apiKey' value='" + openWeatherApiKey + "' style='width: 80%; max-width: 400px;'><br><br>";
  html += "<input type='submit' value='Salva Impostazioni Meteo'>";
  html += "</form>";

  html += "<h2>Meteo</h2>";
  html += "<form action='/weather' method='POST'>";
  html += "<input type='submit' value='Mostra Meteo'>";
  html += "</form>";

  html += "</body></html>";
  server.send(200, "text/html", html);
}

// Helper per ottenere il puntatore al font dal nome
const GFXfont* getFontFromName(String fontName) {
  if (fontName == "FreeSans12pt7b") return &FreeSans12pt7b;
  if (fontName == "FreeSansBold12pt7b") return &FreeSansBold12pt7b;
  if (fontName == "FreeSans18pt7b") return &FreeSans18pt7b;
  if (fontName == "FreeSansBold18pt7b") return &FreeSansBold18pt7b;
  if (fontName == "FreeSansBold24pt7b") return &FreeSansBold24pt7b;
  return &FreeSansBold18pt7b; // Default
}

// Sostituisce i caratteri accentati con apostrofi
String normalizeText(String text) {
  text.replace("à", "a'");
  text.replace("è", "e'");
  text.replace("é", "e'");
  text.replace("ì", "i'");
  text.replace("ò", "o'");
  text.replace("ù", "u'");
  text.replace("À", "A'");
  text.replace("È", "E'");
  text.replace("É", "E'");
  text.replace("Ì", "I'");
  text.replace("Ò", "O'");
  text.replace("Ù", "U'");
  return text;
}

// Disegna l'orologio
void drawClock(m5epd_update_mode_t updateMode) {
    struct tm timeinfo;
    if(getLocalTime(&timeinfo, 5000)){ // Attendi fino a 5s per l'ora
        strftime(timeStr, sizeof(timeStr), "%d/%m %H:%M", &timeinfo);
        clockCanvas.fillCanvas(0); // Pulisci la canvas dell'orologio
        clockCanvas.drawString(timeStr, 218, 10);
        clockCanvas.pushCanvas(canvas.width() - 220, 0, updateMode);
        lastMinute = timeinfo.tm_min;
    }
}

// Gestisce la visualizzazione del testo sullo schermo
void handleDisplay() {
  if (server.hasArg("message") && server.hasArg("font")) {
    String message = server.arg("message");
    currentFontName = server.arg("font"); // Aggiorna il font corrente

    // Salva il font nelle preferenze
    preferences.begin("system-settings", false);
    preferences.putString("font", currentFontName);
    preferences.end();

    const GFXfont *font = getFontFromName(currentFontName);

    canvas.fillCanvas(0); // Pulisce lo schermo

    // Mostra i dati del sensore in alto
    M5.SHT30.UpdateData();
    float temp = M5.SHT30.GetTemperature();
    float hum = M5.SHT30.GetRelHumidity();
    String headerText = "Int: " + String(temp, 1) + "C  " + String(hum, 0) + "%";
    int headerY = 10;
    int cursorY = 60;
    if (canvas.height() > canvas.width()) { headerY = 50; cursorY = 100; }
    canvas.setTextDatum(TC_DATUM);
    canvas.setFreeFont(font);
    canvas.setTextSize(1);
    canvas.drawString(headerText, canvas.width() / 2, headerY);

    // Scrive il messaggio richiesto
    canvas.setFreeFont(font);
    canvas.setTextSize(1);         // Usa la dimensione nativa del font
    canvas.setTextDatum(TL_DATUM); // Allineamento in alto a sinistra
    canvas.setCursor(10, cursorY);      // Posiziona il cursore sotto l'header più grande
    canvas.print(message);         // Scrive il testo gestendo l'a capo automatico
    canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);

    // Resetta il font a quello di default per non influenzare altre scritte
    canvas.setFreeFont(NULL);
    canvas.setTextSize(3); // Ripristina la dimensione per i messaggi di sistema

    String html = "<html><head><title>Messaggio Inviato</title><meta http-equiv='refresh' content='3;url=/'></head><body>";
    html += "<h1>Messaggio visualizzato!</h1><p>Verrai reindirizzato alla home page...</p></body></html>";
    server.send(200, "text/html", html);

    drawClock(UPDATE_MODE_GC16);
  } else {
    server.send(400, "text/plain", "Richiesta non valida");
  }
}

// Gestisce la creazione e l'invio di uno screenshot in formato BMP
void handleScreenshot() {
    int16_t w = canvas.width();
    int16_t h = canvas.height();

    // La dimensione di una riga BMP deve essere un multiplo di 4 byte
    uint32_t rowSize = ((w * 4 + 31) / 32) * 4; // 4 bit per pixel
    uint32_t imageSize = rowSize * h;
    uint32_t fileSize = 118 + imageSize; // 14 (header) + 40 (info) + 16*4 (palette)

    server.setContentLength(fileSize);
    server.sendHeader("Content-Disposition", "attachment; filename=\"screenshot.bmp\"");
    server.send(200, "image/bmp", ""); // Invia prima gli header

    WiFiClient client = server.client();

    // BMP File Header (14 bytes)
    uint8_t bmpFileHeader[14] = {
        'B', 'M',
        (uint8_t)(fileSize), (uint8_t)(fileSize >> 8), (uint8_t)(fileSize >> 16), (uint8_t)(fileSize >> 24),
        0, 0, 0, 0,
        118, 0, 0, 0
    };
    client.write(bmpFileHeader, 14);

    // BMP Info Header (40 bytes)
    uint8_t bmpInfoHeader[40] = {
        40, 0, 0, 0,
        (uint8_t)(w), (uint8_t)(w >> 8), (uint8_t)(w >> 16), (uint8_t)(w >> 24),
        (uint8_t)(h), (uint8_t)(h >> 8), (uint8_t)(h >> 16), (uint8_t)(h >> 24),
        1, 0,
        4, 0, // 4-bit
        0, 0, 0, 0, // BI_RGB
        (uint8_t)(imageSize), (uint8_t)(imageSize >> 8), (uint8_t)(imageSize >> 16), (uint8_t)(imageSize >> 24),
        0, 0, 0, 0,
        0, 0, 0, 0,
        16, 0, 0, 0, // 16 colori usati
        16, 0, 0, 0  // 16 colori importanti
    };
    client.write(bmpInfoHeader, 40);

    // BMP Color Palette (16 colori, 4 bytes ciascuno)
    for (uint8_t i = 0; i < 16; i++) {
        uint8_t c = (15 - i) * 17; // INVERTITO: 0=bianco, 15=nero
        uint8_t color[4] = {c, c, c, 0};
        client.write(color, 4);
    }

    // Dati Pixel BMP
    uint8_t padding[4] = {0, 0, 0, 0};
    uint32_t paddingSize = rowSize - ((w + 1) / 2);
    
    uint8_t* buffer = (uint8_t*)canvas.frameBuffer(1);

    for (int16_t y = h - 1; y >= 0; y--) {
        uint32_t row_pos = (y * w) / 2;
        client.write(buffer + row_pos, (w + 1) / 2);
        if (paddingSize > 0) {
            client.write(padding, paddingSize);
        }
    }
}

// Gestisce il salvataggio delle impostazioni meteo
void handleSaveWeather() {
  latitude = server.arg("lat");
  longitude = server.arg("lon");
  openWeatherApiKey = server.arg("apiKey");

  preferences.begin("weather-creds", false);
  preferences.putString("lat", latitude);
  preferences.putString("lon", longitude);
  preferences.putString("apiKey", openWeatherApiKey);
  preferences.end();

  String html = "<html><head><title>Salvataggio</title><meta http-equiv='refresh' content='3;url=/'></head><body>";
  html += "<h1>Impostazioni Meteo salvate!</h1>";
  html += "<p>Verrai reindirizzato alla home page...</p></body></html>";
  server.send(200, "text/html", html);
}

// Abilita il deep sleep loop
void handleEnableDeepSleep() {
  preferences.begin("system-settings", false);
  preferences.putBool("deepSleep", true);
  preferences.end();

  String html = "<html><head><title>Deep Sleep</title></head><body><h1>Deep Sleep Attivato</h1><p>Il dispositivo si riavvier&agrave; e aggiorner&agrave; il meteo ogni ora. Per ripristinare il server web, tieni premuto il tasto centrale al riavvio.</p></body></html>";
  server.send(200, "text/html", html);
  delay(2000);
  ESP.restart();
}

// Disegna una freccia per la direzione del vento
void drawWindArrow(int x, int y, int degrees) {
    int cx = x + 15;
    int cy = y + 15;
    int radius = 12;

    // La direzione 0 (Nord) è verso l'alto. L'angolo matematico 0 è verso destra.
    // Quindi sottraiamo 90 gradi.
    float angle_rad = (degrees - 90) * 3.14159 / 180.0;
    int x1 = cx - radius * cos(angle_rad);
    int y1 = cy - radius * sin(angle_rad);
    int x2 = cx + radius * cos(angle_rad);
    int y2 = cy + radius * sin(angle_rad);
    canvas.drawLine(x1, y1, x2, y2, 15, 2);
    // Disegna la punta della freccia
    float arrow_angle = 30 * 3.14159 / 180.0;
    int x_arrow1 = x2 - 8 * cos(angle_rad - arrow_angle);
    int y_arrow1 = y2 - 8 * sin(angle_rad - arrow_angle);
    int x_arrow2 = x2 - 8 * cos(angle_rad + arrow_angle);
    int y_arrow2 = y2 - 8 * sin(angle_rad + arrow_angle);
    canvas.drawLine(x2, y2, x_arrow1, y_arrow1, 15, 1);
    canvas.drawLine(x2, y2, x_arrow2, y_arrow2, 15, 1);
}

// Disegna un'icona meteo semplificata
void drawWeatherIcon(int x, int y, String icon) {
  String code = icon.substring(0, 2);
  bool night = icon.endsWith("n");

  if (code == "01") { // Clear
    if (night) {
      canvas.fillCircle(x, y, 30, 15);
      canvas.fillCircle(x + 15, y - 15, 30, 0); // Luna (cutout)
    } else {
      canvas.fillCircle(x, y, 20, 15); // Sole
      for (int i = 0; i < 8; i++) {
        float angle = i * 45 * 3.14159 / 180;
        canvas.drawLine(x + cos(angle) * 25, y + sin(angle) * 25, x + cos(angle) * 35, y + sin(angle) * 35, 15, 3);
      }
    }
  } else if (code == "02" || code == "03" || code == "04") { // Clouds
    canvas.fillCircle(x, y, 20, 15);
    canvas.fillCircle(x + 25, y + 5, 15, 15);
    canvas.fillCircle(x - 25, y + 5, 15, 15);
    if (code == "02" && !night) { // Few clouds (Sole + Nuvola)
       canvas.fillCircle(x - 20, y - 20, 10, 15);
    }
  } else if (code == "09" || code == "10") { // Rain
    canvas.fillCircle(x, y, 20, 15);
    canvas.fillCircle(x + 25, y + 5, 15, 15);
    canvas.fillCircle(x - 25, y + 5, 15, 15);
    canvas.drawLine(x - 10, y + 25, x - 10, y + 40, 15, 3);
    canvas.drawLine(x + 10, y + 25, x + 10, y + 40, 15, 3);
    canvas.drawLine(x, y + 30, x, y + 45, 15, 3);
  } else if (code == "11") { // Thunder
    canvas.fillCircle(x, y, 20, 15);
    canvas.fillCircle(x + 25, y + 5, 15, 15);
    canvas.fillCircle(x - 25, y + 5, 15, 15);
    canvas.drawLine(x, y + 20, x - 10, y + 40, 15, 3);
    canvas.drawLine(x - 10, y + 40, x + 5, y + 40, 15, 3);
    canvas.drawLine(x + 5, y + 40, x - 5, y + 60, 15, 3);
  } else if (code == "13") { // Snow
    canvas.setTextSize(3);
    canvas.setTextDatum(MC_DATUM);
    canvas.drawString("*", x, y);
  } else if (code == "50") { // Mist
    canvas.drawLine(x - 20, y - 10, x + 20, y - 10, 15, 3);
    canvas.drawLine(x - 20, y, x + 20, y, 15, 3);
    canvas.drawLine(x - 20, y + 10, x + 20, y + 10, 15, 3);
  } else {
    canvas.setTextSize(2);
    canvas.setTextDatum(MC_DATUM);
    canvas.drawString("?", x, y);
  }
}

// Gestisce l'invio dei dati meteo
void handleWeather() {
  updateWeather(true);
}

void updateWeather(bool sendResponse) {
  if (latitude != "" && longitude != "" && openWeatherApiKey != "") {
    int screenW = canvas.width();
    int screenH = canvas.height();
    bool isPortrait = (screenH > screenW);

    canvas.fillCanvas(0);

    M5.SHT30.UpdateData();
    float temp = M5.SHT30.GetTemperature();
    float hum = M5.SHT30.GetRelHumidity();
    String headerText = "Int: " + String(temp, 1) + "C  " + String(hum, 0) + "%";
    int headerY = 10;
    canvas.setTextDatum(TC_DATUM);
    canvas.setFreeFont(getFontFromName(currentFontName));
    canvas.setTextSize(1);
    canvas.drawString(headerText, screenW / 2, headerY);

    canvas.setFreeFont(NULL);
    canvas.setTextDatum(TL_DATUM);
    canvas.setTextSize(3);
    canvas.drawString("Richiesta Meteo...", 20, 80);
    canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);

    if (WiFi.status() == WL_CONNECTED) {
      // 1. Meteo Corrente
      HTTPClient http;
      String url = "http://api.openweathermap.org/data/2.5/weather?lat=" + latitude + "&lon=" + longitude + "&appid=" + openWeatherApiKey + "&units=metric&lang=it";
      
      http.begin(url);
      int httpCode = http.GET();

      if (httpCode == HTTP_CODE_OK) {
        String payload = http.getString();
        
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, payload);

        if (!error) {
          String cityName = normalizeText(doc["name"].as<String>());
          float weatherTemp = doc["main"]["temp"];
          int weatherHum = doc["main"]["humidity"];
          String weatherDesc = normalizeText(doc["weather"][0]["description"].as<String>());
          String weatherIcon = doc["weather"][0]["icon"].as<String>();

          // Estrai dati vento
          String windStr = "";
          int windDeg = 0;
          if (doc["wind"].is<JsonObject>()) {
              float windSpeed = doc["wind"]["speed"];
              windDeg = doc["wind"]["deg"];
              
              float speed_kmh = windSpeed * 3.6;
              String windDirStr;
              if (windDeg >= 338 || windDeg < 23) windDirStr = "N";
              else if (windDeg < 68) windDirStr = "NE";
              else if (windDeg < 113) windDirStr = "E";
              else if (windDeg < 158) windDirStr = "SE";
              else if (windDeg < 203) windDirStr = "S";
              else if (windDeg < 248) windDirStr = "SW";
              else if (windDeg < 293) windDirStr = "W";
              else if (windDeg < 338) windDirStr = "NW";
              windStr = "Vento: " + windDirStr + " " + String(speed_kmh, 0) + " km/h";
          }

          // Fetch AQI
          String aqiStr = "";
          http.end(); // Chiudi la connessione meteo corrente
          String urlAir = "http://api.openweathermap.org/data/2.5/air_pollution?lat=" + latitude + "&lon=" + longitude + "&appid=" + openWeatherApiKey;
          http.begin(urlAir);
          if (http.GET() == HTTP_CODE_OK) {
             String payloadAir = http.getString();
             JsonDocument docAir;
             if (!deserializeJson(docAir, payloadAir)) {
                 int aqi = docAir["list"][0]["main"]["aqi"];
                 switch(aqi) {
                     case 1: aqiStr = "AQI: Ottima"; break;
                     case 2: aqiStr = "AQI: Buona"; break;
                     case 3: aqiStr = "AQI: Moderata"; break;
                     case 4: aqiStr = "AQI: Scarsa"; break;
                     case 5: aqiStr = "AQI: Pessima"; break;
                     default: aqiStr = "AQI: " + String(aqi); break;
                 }
             }
          }

          // Salva l'ora dell'aggiornamento
          struct tm timeinfo;
          getLocalTime(&timeinfo);
          char buffer[80];
          strftime(buffer, sizeof(buffer), "Ultimo agg: %d/%m %H:%M", &timeinfo);
          lastWeatherUpdate = String(buffer);

          canvas.fillCanvas(0);
          
          // Header con font di default
          canvas.setTextDatum(TC_DATUM);
          canvas.setFreeFont(getFontFromName(currentFontName));
          canvas.setTextSize(1);
          canvas.drawString(headerText, screenW / 2, headerY); // Ridisegna header sensori interni

          // Disegna Meteo Corrente con il font scelto
          canvas.setFreeFont(getFontFromName(currentFontName));
          canvas.setTextSize(1);
          
          int contentY = 0;

          if (isPortrait) {
             canvas.setTextDatum(TC_DATUM);
             canvas.drawString("Meteo a " + cityName, screenW / 2, 100);
             canvas.setTextDatum(TL_DATUM);
             canvas.drawString("Temp: " + String(weatherTemp, 1) + " C", 20, 150);
             canvas.drawString("Umid: " + String(weatherHum) + " %", 20, 190);
             canvas.drawString("Desc: " + weatherDesc, 20, 230);
             contentY = 280;
             if (aqiStr != "") {
                 canvas.drawString(aqiStr, 20, contentY);
                 contentY += 40;
             }
             if (windStr != "") {
                 drawWindArrow(20, contentY, windDeg);
                 canvas.drawString(windStr, 60, contentY + 5);
                 contentY += 40;
             }
             drawWeatherIcon(screenW - 80, 190, weatherIcon);
          } else {
             canvas.setTextDatum(TL_DATUM);
             canvas.drawString("Meteo a " + cityName, 20, 80);
             canvas.drawString("Temp: " + String(weatherTemp, 1) + " C", 20, 120);
             canvas.drawString("Umid: " + String(weatherHum) + " %", 20, 160);
             canvas.drawString("Desc: " + weatherDesc, 20, 200);
             contentY = 240;
             if (aqiStr != "") {
                 canvas.drawString(aqiStr, 20, contentY);
                 contentY += 40;
             }
             if (windStr != "") {
                 drawWindArrow(20, contentY, windDeg);
                 canvas.drawString(windStr, 60, contentY + 5);
                 contentY += 40;
             }
             drawWeatherIcon(800, 150, weatherIcon);
          }

          // Disegna l'ora dell'aggiornamento con un font più piccolo
          canvas.setFreeFont(NULL);
          canvas.setTextSize(2);
          canvas.drawString(lastWeatherUpdate, 20, contentY);
          contentY += 30;

          // 2. Previsioni 24h (Forecast)
          http.end(); // Chiudi la precedente connessione
          String urlForecast = "http://api.openweathermap.org/data/2.5/forecast?lat=" + latitude + "&lon=" + longitude + "&appid=" + openWeatherApiKey + "&units=metric&lang=it&cnt=8";
          http.begin(urlForecast);
          httpCode = http.GET();

          if (httpCode == HTTP_CODE_OK) {
             String payloadForecast = http.getString();
             JsonDocument docForecast;
             DeserializationError errorForecast = deserializeJson(docForecast, payloadForecast);

             if (!errorForecast) {
                // Ripristina font di default per il grafico per leggibilità
                canvas.setFreeFont(NULL);

                canvas.setTextSize(2);
                canvas.setTextDatum(TL_DATUM);
                canvas.drawString("Prossime 24 ore:", 20, contentY);
                
                JsonArray list = docForecast["list"].as<JsonArray>();
                
                float temps[8];
                String times[8];
                String icons[8];
                float pops[8];
                int i = 0;
                float minTemp = 100.0;
                float maxTemp = -100.0;

                for (JsonVariant item : list) {
                   if (i >= 8) break; 
                   
                   String dt_txt = item["dt_txt"].as<String>(); // "YYYY-MM-DD HH:MM:SS"
                   times[i] = dt_txt.substring(11, 16); // "HH:MM"
                   temps[i] = item["main"]["temp"];
                   icons[i] = item["weather"][0]["icon"].as<String>();
                   pops[i] = item["pop"].as<float>();

                   if (temps[i] < minTemp) minTemp = temps[i];
                   if (temps[i] > maxTemp) maxTemp = temps[i];
                   
                   i++;
                }

                // Assicura che la temperatura attuale sia inclusa nel range del grafico
                if (weatherTemp < minTemp) minTemp = weatherTemp;
                if (weatherTemp > maxTemp) maxTemp = weatherTemp;

                int chartX, chartY, chartW, chartH;
                if (isPortrait) {
                   chartX = 30;
                   chartW = screenW - 60;
                   chartY = contentY + 40;
                   chartH = 400;
                } else {
                   chartX = 60;
                   chartW = 840;
                   chartY = contentY + 40;
                   chartH = 150;
                }
                
                minTemp = floor(minTemp) - 1;
                maxTemp = ceil(maxTemp) + 1;
                if (maxTemp <= minTemp) maxTemp = minTemp + 1;

                // Disegna linea di riferimento per la temperatura attuale (tratteggiata)
                int currentTempY = chartY + chartH - (int)((weatherTemp - minTemp) / (maxTemp - minTemp) * chartH);
                for (int k = chartX; k < chartX + chartW; k += 10) {
                    canvas.drawLine(k, currentTempY, k + 5, currentTempY, 15, 1);
                }

                float xStep = (i > 1) ? (float)chartW / (i - 1) : 0;
                int prevX = 0;
                int prevY = 0;

                for (int j = 0; j < i; j++) {
                   int x = chartX + (int)(j * xStep);
                   int y = chartY + chartH - (int)((temps[j] - minTemp) / (maxTemp - minTemp) * chartH);

                   if (j > 0) {
                      canvas.drawLine(prevX, prevY, x, y, 15, 3);
                   }

                   canvas.fillCircle(x, y, 5, 15);

                   canvas.setTextDatum(BC_DATUM);
                   canvas.setTextSize(2);
                   canvas.drawString(String(temps[j], 1), x, y - 10);

                   canvas.setTextDatum(TC_DATUM);
                   canvas.drawString(times[j], x, chartY + chartH + 10);

                   drawWeatherIcon(x, chartY + chartH + 50, icons[j]);

                   int popVal = (int)(pops[j] * 100);
                   if (popVal > 0) {
                       canvas.setTextDatum(TC_DATUM);
                       canvas.setTextSize(2);
                       canvas.drawString(String(popVal) + "%", x, chartY + chartH + 85);
                   }

                   prevX = x;
                   prevY = y;
                }
             }
          }
          
          canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);
          if (sendResponse) {
            server.send(200, "text/html", "<html><body><h1>Meteo Aggiornato!</h1><p>Dati ricevuti per " + cityName + " e previsioni.</p><a href='/'>Indietro</a></body></html>");
          }

          drawClock(UPDATE_MODE_GC16);
        } else {
          if (sendResponse) {
            server.send(500, "text/plain", "Errore parsing JSON");
          }
        }
      } else {
        if (sendResponse) {
          server.send(500, "text/plain", "Errore HTTP: " + String(httpCode));
        }
      }
      http.end();
    } else {
      if (sendResponse) {
        server.send(500, "text/plain", "WiFi non connesso");
      }
    }
  } else {
    if (sendResponse) {
      String html = "<html><head><title>Errore</title><meta http-equiv='refresh' content='5;url=/'></head><body>";
      html += "<h1>Impostazioni Meteo non trovate!</h1>";
      html += "<p>Per favore, imposta latitudine, longitudine e API key dalla pagina principale.</p>";
      html += "<p>Verrai reindirizzato alla home page...</p></body></html>";
      server.send(400, "text/html", html);
    }
  }
}

// Gestisce la pulizia dello schermo
void handleClear() {
  canvas.fillCanvas(0);

  // Mostra i dati del sensore in alto
  M5.SHT30.UpdateData();
  float temp = M5.SHT30.GetTemperature();
  float hum = M5.SHT30.GetRelHumidity();
  String headerText = "Int: " + String(temp, 1) + "C  " + String(hum, 0) + "%";
  int headerY = 10;
  if (canvas.height() > canvas.width()) headerY = 50;
  canvas.setTextDatum(TC_DATUM);
  canvas.setFreeFont(getFontFromName(currentFontName));
  canvas.setTextSize(1);
  canvas.drawString(headerText, canvas.width() / 2, headerY);
  canvas.setFreeFont(NULL);
  canvas.setTextDatum(TL_DATUM); // Ripristina datum
  canvas.setTextSize(3);         // Ripristina dimensione

  canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);
  server.sendHeader("Location", "/", true);
  server.send(302, "text/plain", "Redirecting...");

  drawClock(UPDATE_MODE_GC16);
}