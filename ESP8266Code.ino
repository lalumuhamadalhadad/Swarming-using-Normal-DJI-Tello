/**
 * @file TelloSerialBridge.ino
 * @brief Hardware-in-the-Loop Serial-to-Wi-Fi Bridge for DJI Tello Swarm Missions
 * 
 * This firmware flashes onto an ESP8266 to serve as an independent communications node.
 * It intercepts high-level flight commands via Serial (USB) from a central Python host 
 * and forwards them as UDP packets directly to the individual DJI Tello Access Point.
 */

#include <ESP8266WiFi.h>
#include <WiFiUdp.h>

// ==========================================
// Network & Target Drone Configuration
// ==========================================
const char *SSID = "TELLO-5B0C31"; // Target Tello AP SSID
const char *Pass = "";             // Standard Tello AP has no password

// Network Addressing & Ports
const char *TELLO_IP     = "192.168.10.1"; // Static factory IP of DJI Tello
const unsigned int LOCAL_PORT = 8889;          // Inbound local UDP listening port
const unsigned int TELLO_PORT = 8889;          // Outbound Tello command port

WiFiUDP udp;
String commandFromPC;

// Forward Declarations
void sendTelloCommand(const char *command);
void awaitTelloResponse();

void setup() {
  Serial.begin(115200);
  delay(10);
  Serial.println("\n[INIT] Initializing Tello Serial-to-Wi-Fi Node...");

  // Force Station mode and clean up existing connections
  WiFi.disconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.begin(SSID, Pass);

  // Block until connection is established with the target Tello AP
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  
  Serial.println("\n[SUCCESS] Connected to Target Tello Access Point.");
  Serial.print("[INFO] Node IP Address: ");
  Serial.println(WiFi.localIP());

  // Bind local UDP port to listen for incoming drone telemetry/handshakes
  udp.begin(LOCAL_PORT);
}

void loop() {
  // Parse incoming commands sent from the central Python coordinator over Serial
  if (Serial.available() > 0) {
    commandFromPC = Serial.readStringUntil('\n');
    commandFromPC.trim(); // Strip any hidden carriage returns or whitespace
    
    if (commandFromPC.length() > 0) {
      sendTelloCommand(commandFromPC.c_str());
    }
  }
}

/**
 * @brief Packages and dispatches a text-based SDK command to the Tello via UDP.
 * @param command The null-terminated character array representing the SDK instruction.
 */
void sendTelloCommand(const char *command) {
  Serial.print("Dispatched: ");
  Serial.print(command);

  udp.beginPacket(TELLO_IP, telloPort);
  udp.print(command);
  udp.endPacket();

  // For safety and sync execution, wait for an explicit "ok" or status from Tello, 
  // except during a critical landing sequence to prevent blocking.
  if (strcmp(command, "land") != 0) {
    awaitTelloResponse();
  } else {
    Serial.println(", landing command issued immediately.");
  }
}

/**
 * @brief Blocks execution until the Tello returns a UDP status packet or a timeout occurs.
 */
void awaitTelloResponse() {
  bool waiting = true;
  unsigned long startTime = millis();
  const unsigned long TIMEOUT_MS = 30000; // 30-second synchronization window

  while (waiting) {
    // Prevent locking the processor and trigger the background Wi-Fi stack
    yield(); 

    if (millis() - startTime > TIMEOUT_MS) {
      Serial.println(", [TIMEOUT] No response from Tello within 30s.");
      waiting = false;
    } else {
      int packetSize = udp.parsePacket();
      if (packetSize) {
        char telloResponse[255];
        int len = udp.read(telloResponse, sizeof(telloResponse) - 1);
        
        if (len > 0) {
          telloResponse[len] = '\0'; // Ensure safe null-termination
          Serial.print(", Response: ");
          Serial.println(telloResponse);
        }
        waiting = false;
      }
    }
  }
}
