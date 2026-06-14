#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>  

/* ===========================================TIMING & variable============================================= */
//IO configure
const int GPIO_BILL = 4;  //pin bill acceptor
String machineId = "M1";  //machine id 

//http get timing
unsigned long lastHttpGetTime = 0;
const unsigned long httpGetInterval = 5000;  

// bill acceptor
const unsigned long DEBOUNCE_US = 8000;
const unsigned long BILL_FINISH_TIMEOUT = 500;
const unsigned long BILL_LOCK_TIME = 1500;
volatile unsigned long lastPulseMicros = 0;
volatile unsigned long lastPulseMillis = 0;
volatile int totalPulses = 0;
bool receivingBill = false;
unsigned long lastBillAcceptedTime = 0;

// Wifi pass
const char* ssid = "ESP32";
const char* password = "11112222";

// ULR Server
const String machine_id_url = "https://testing-api-8f5b9-default-rtdb.firebaseio.com/qr_code/machine_id.json";
const String postUrl = "https://testing-api-8f5b9-default-rtdb.firebaseio.com/bill_acceptor/transactions.json";
 
// Function prototype
void connectToWiFi();
void http_getapi();
void http_postAmount(int amount);
void IRAM_ATTR onBillPulse();
void processBill();

/* =========================================== SetUP ============================================= */
void setup() {
  Serial.begin(115200);
  connectToWiFi();
  // Bill acceptor pin
  pinMode(GPIO_BILL, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(GPIO_BILL), onBillPulse, FALLING);
}

/* =========================================== Main Loop ============================================= */
void loop() {
  unsigned long now = millis();
  // Task 1: Periodically fetch machine_id from Firebase
  if (now - lastHttpGetTime >= httpGetInterval) {
    lastHttpGetTime = now;
    http_getapi();
  }
  // Task 2: Check if a bill has finished being inserted
  if (receivingBill && (now - lastPulseMillis > BILL_FINISH_TIMEOUT)) {
    processBill();   // compute value and send POST
  }
}

/* =========================================== Wifi function ============================================= */
void connectToWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected! IP address: " + WiFi.localIP().toString());
}

/* =========================================== Bill acceptor ============================================= */
// checking pulse
void IRAM_ATTR onBillPulse() {
  if (millis() - lastBillAcceptedTime < BILL_LOCK_TIME)
    return;

  unsigned long nowMicros = micros();
  if (nowMicros - lastPulseMicros > DEBOUNCE_US) {
    totalPulses++;
    lastPulseMicros = nowMicros;
    lastPulseMillis = millis();
    receivingBill = true;
  }
}
// process the pulse
void processBill() {
  noInterrupts();
  int pulses = totalPulses;
  totalPulses = 0;
  receivingBill = false;
  interrupts();

  // Convert pulse count to Riel 
  int billValue = 0;
  if (abs(pulses - 2) <= 1)
    billValue = 100;
  else if (abs(pulses - 10) <= 2)
    billValue = 500;
  else if (abs(pulses - 20) <= 3)
    billValue = 1000;
  else if (pulses >= 70)
    billValue = 5000;

  Serial.print("Pulses: ");
  Serial.println(pulses);

  if (billValue > 0) {
    lastBillAcceptedTime = millis();
    Serial.print("Detected Bill: ");
    Serial.print(billValue);
    Serial.println(" Riel");

    // Send to Firebase immediately
    http_postAmount(billValue);
  } else {
    Serial.println("Unknown Bill (rejected)");
  }
}

/* =========================================== Get api ============================================= */

void http_getapi() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi reconnecting...");
    connectToWiFi();
    if (WiFi.status() != WL_CONNECTED) return;
  }

  HTTPClient http;
  http.begin(machine_id_url);
  int httpCode = http.GET();

  if (httpCode > 0) {
    Serial.print("HTTP GET Response code: ");
    Serial.println(httpCode);
    String payload = http.getString();
    Serial.println("Payload: " + payload);

    DynamicJsonDocument doc(256);
    DeserializationError error = deserializeJson(doc, payload);
    if (!error) {
      if (doc.containsKey("machine_id")) {
        machineId = doc["machine_id"].as<String>();
      } else if (doc.is<String>()) {
        machineId = payload;
        machineId.replace("\"", ""); // remove quotes if any
      }
      Serial.print("Machine ID updated to: ");
      Serial.println(machineId);
    } else {
      Serial.println("JSON parse error, keeping old machine ID");
    }
  } else {
    Serial.print("HTTP GET error: ");
    Serial.println(httpCode);
  }
  http.end();
}

/* =========================================== Post api ============================================= */
//Post(amount + id)
void http_postAmount(int amount) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi lost – cannot POST");
    connectToWiFi();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Reconnect failed, bill data not sent");
      return;
    }
  }

  HTTPClient http;
  http.begin(postUrl);
  http.addHeader("Content-Type", "application/json");

  String payload = "{\"machine_id\":\"" + machineId + "\",\"amount\":" + String(amount) + "}";

  Serial.print("Sending POST: ");
  Serial.println(payload);

  int httpResponseCode = http.POST(payload);

  if (httpResponseCode > 0) {
    Serial.print("POST Response code: ");
    Serial.println(httpResponseCode);
    String response = http.getString();
    Serial.println("Server response: " + response);
  } else {
    Serial.print("POST Error code: ");
    Serial.println(httpResponseCode);
    if (httpResponseCode == -1)
      Serial.println("Connection refused / timeout");
    else if (httpResponseCode == -11)
      Serial.println("Connection lost");
  }
  http.end();
}