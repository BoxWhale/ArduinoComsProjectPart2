#include <LiquidCrystal_I2C.h>
#include <math.h>
#include <WiFiS3.h>
#include <WiFiUdp.h>

enum GameState {
  ACTIVE,
  ENDED
};

enum WinState {
  WON,
  LOST,
  NOT_CONCLUDED
};

#define GAME_TIME 301
#define WIN_DIGIT 42
#define APin 2 
#define BPin 3
#define CPin 4
#define DPin 5
#define EPin 6
#define FPin 7
#define GPin 8
#define HPin 9
#define CheckPin A3

#define LED_PROX_1 10
#define LED_PROX_2 11
#define LED_PROX_3 12
#define LED_WIN A0
#define LED_LOSE A1
#define BUZZER_LOSE A2

#define WRONG_COUNTER 10
#define MAX_TIME_COUNTDOWN 1000
#define MIN_TIME_COUNTDOWN 1

#define UDP_PORT 8888
#define SSID "PF2_Embedded"
#define PASS "bLwgiVDMcePR!VkDGB2rziFmw3q6WK6r"

LiquidCrystal_I2C lcd(0x27, 16, 2);
WiFiUDP udp;

const IPAddress broadcastIp(192, 168, 4, 255);

int timeLeft;

const int bitPins[8] = {APin, BPin, CPin, DPin, EPin, FPin, GPin, HPin};
int bitState[8] = {
  0,
  (WIN_DIGIT >> 6) & 1, // B
  (WIN_DIGIT >> 5) & 1, // C
  (WIN_DIGIT >> 4) & 1, // D
  0, 0, 0, 0
};
int lastBitReads[8] = {HIGH, HIGH, HIGH, HIGH, HIGH, HIGH, HIGH, HIGH};
int LastReadCheck = HIGH;

int A{}, B{bitState[1]}, C{bitState[2]}, D{bitState[3]}, E{}, valF{}, G{}, H{}, Check{};

GameState currentState;
WinState currentWinState;
unsigned long readInputMs, constructBinaryMs, checkWinConditionMs, updateTimerMs, updateLCDDisplayMs, showWrongMessageMs, pushInfoMs, updateIndicatorsMs;
char binaryConstruct[9];
bool ShowWrong{};
int WrongCounter = WRONG_COUNTER;
int timerCountDown{};

int lastKnownTime{};
char lastKnownBinary[9] = "";
int currentDecimalValue{};
int Prox_1{}, Prox_2{}, Prox_3{};

bool waitMillis(unsigned long* t, long waitMillis) {
  if ((millis() - *t) > waitMillis) {
    *t = millis();
    return true;
  }
  if (millis() < *t) *t = millis();
  return false;
}

float getBellCurveValue(float x) {
  float w = 400.0;
  float diff = x - 42.0;
  return exp(-(diff * diff) / w);
}

void readInput() {
  for (int i = 0; i < 8; i++) {
    int currentRead = digitalRead(bitPins[i]);

    if (currentRead == LOW && lastBitReads[i] == HIGH) {
      bitState[i] = !bitState[i];
    }
    lastBitReads[i] = currentRead;
  }

  A = bitState[0];
  B = bitState[1];
  C = bitState[2];
  D = bitState[3];
  E = bitState[4];
  valF = bitState[5];
  G = bitState[6];
  H = bitState[7];

  int CheckRead = digitalRead(CheckPin);
  if (CheckRead == LOW && LastReadCheck == HIGH) {
    Check = HIGH;
  }
  LastReadCheck = CheckRead;
}

void constructBinary() {
  currentDecimalValue = (A << 7) | (B << 6) | (C << 5) | (D << 4) | (E << 3) | (valF << 2) | (G << 1) | H;
  snprintf(binaryConstruct, sizeof(binaryConstruct), "%d%d%d%d%d%d%d%d", A, B, C, D, E, valF, G, H);
}

void triggerLoseState() {
  currentState = ENDED;
  currentWinState = LOST;
  digitalWrite(LED_LOSE, HIGH);
  tone(BUZZER_LOSE, 500);
}

void triggerWinState() {
  currentState = ENDED;
  currentWinState = WON;
  digitalWrite(LED_WIN, HIGH);
}

void updateTimer() {
  timeLeft -= 1;
  if (timeLeft <= 0) {
    timeLeft = 0;
    triggerLoseState();
  }
}

void updateLCDDisplay() {
  if (strcmp(binaryConstruct, lastKnownBinary) != 0) {
    strcpy(lastKnownBinary, binaryConstruct);
    lcd.setCursor(7, 0);
    lcd.print("        ");
    lcd.setCursor(7, 0);
    lcd.print(binaryConstruct);
  }

  if (timeLeft != lastKnownTime) {
    lastKnownTime = timeLeft;
    lcd.setCursor(11, 1);
    lcd.print("    ");
    lcd.setCursor(11, 1);
    lcd.print(timeLeft);
    lcd.print("s");
  }

  lcd.setCursor(0, 1);
  if (ShowWrong == false) {
    if (currentState != ENDED) lcd.print("READY  ");
    else if (currentWinState == WON) lcd.print("WIN!   ");
    else if (currentWinState == LOST) lcd.print("LOST!  ");
  }
}

void showWrongMessage() {
  if (ShowWrong == true && WrongCounter > 0) {
    lcd.setCursor(0, 1);
    lcd.print("WRONG  ");
    WrongCounter--;
  } else if (WrongCounter <= 0) {
    ShowWrong = false;
    WrongCounter = WRONG_COUNTER;
  }
}

void checkWinCondition() {
  if (Check == LOW) return;

  if (currentDecimalValue == WIN_DIGIT) {
    triggerWinState();
    return;
  }

  Check = LOW;
  timerCountDown = max(timerCountDown / 2, MIN_TIME_COUNTDOWN);
  if (timeLeft <= 0) {
    timeLeft = 0;
    triggerLoseState();
  }
  ShowWrong = true;

  updateLCDDisplay();
  showWrongMessage();
}

void updateProximityIndicators() {
  if (currentState == ENDED) {
    digitalWrite(LED_PROX_1, LOW);
    digitalWrite(LED_PROX_2, LOW);
    digitalWrite(LED_PROX_3, LOW);
    Prox_1 = Prox_2 = Prox_3 = LOW;
    return;
  }

  float proximity = getBellCurveValue((float)currentDecimalValue);

  Prox_1 = proximity > 0.1 ? HIGH : LOW;
  Prox_2 = proximity > 0.5 ? HIGH : LOW;
  Prox_3 = proximity > 0.8 ? HIGH : LOW;
  digitalWrite(LED_PROX_1, Prox_1);
  digitalWrite(LED_PROX_2, Prox_2);
  digitalWrite(LED_PROX_3, Prox_3);
}

void broadcastState() {
  if (WiFi.status() != WL_AP_CONNECTED) return;
  char jsonBuffer[128];
  snprintf(jsonBuffer, sizeof(jsonBuffer),
    "{\"state\":%d,\"win\":%d,\"wrong\":%d,\"time\":%d,\"val\":%d,\"p1\":%d,\"p2\":%d,\"p3\":%d}",
    currentState, currentWinState, ShowWrong, timeLeft, currentDecimalValue, Prox_1, Prox_2, Prox_3
  );

  udp.beginPacket(broadcastIp, UDP_PORT);
  udp.print(jsonBuffer);
  udp.endPacket();
  Serial.println("Sent packet...");
}

void restartGame() {
  timeLeft = GAME_TIME;
  currentState = ACTIVE;
  currentWinState = NOT_CONCLUDED;
  timerCountDown = MAX_TIME_COUNTDOWN;
  ShowWrong = false;
  WrongCounter = WRONG_COUNTER;
  Check = LOW;

  for (int i = 0; i < 8; i++) {
    bitState[i] = 0;
    lastBitReads[i] = digitalRead(bitPins[i]);
  }
  bitState[1] = (WIN_DIGIT >> 6) & 1; // B
  bitState[2] = (WIN_DIGIT >> 5) & 1; // C
  bitState[3] = (WIN_DIGIT >> 4) & 1; // D

  LastReadCheck = digitalRead(CheckPin);
  A = bitState[0];
  B = bitState[1];
  C = bitState[2];
  D = bitState[3];
  E = bitState[4];
  valF = bitState[5];
  G = bitState[6];
  H = bitState[7];

  Prox_1 = Prox_2 = Prox_3 = LOW;
  digitalWrite(LED_PROX_1, LOW);
  digitalWrite(LED_PROX_2, LOW);
  digitalWrite(LED_PROX_3, LOW);
  digitalWrite(LED_WIN, LOW);
  digitalWrite(LED_LOSE, LOW);
  noTone(BUZZER_LOSE);

  unsigned long now = millis();
  readInputMs = now;
  constructBinaryMs = now;
  checkWinConditionMs = now;
  updateTimerMs = now;
  updateLCDDisplayMs = now;
  showWrongMessageMs = now;
  pushInfoMs = now;
  updateIndicatorsMs = now;

  lastKnownBinary[0] = '\0';
  lastKnownTime = -1;
  constructBinary();
  updateLCDDisplay();

  Serial.println("Game restarted via UDP command.");
}

void listenForCommands() {
  if (WiFi.status() != WL_AP_CONNECTED) return;

  int packetSize = udp.parsePacket();
  if (packetSize > 0) {
    char packetBuffer[64];
    int len = udp.read(packetBuffer, sizeof(packetBuffer) - 1);
    if (len > 0) {
      packetBuffer[len] = '\0';
      // Strip trailing newline/carriage return if sent by Unity
      while (len > 0 && (packetBuffer[len - 1] == '\n' || packetBuffer[len - 1] == '\r')) {
        packetBuffer[--len] = '\0';
      }

      Serial.print("Received UDP command: ");
      Serial.println(packetBuffer);

      if (strcmp(packetBuffer, "RESTART") == 0) {
        restartGame();
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("1. Starting setup");

  timeLeft = GAME_TIME;
  currentState = ACTIVE;
  currentWinState = NOT_CONCLUDED;
  readInputMs = millis();
  constructBinaryMs = millis();
  checkWinConditionMs = millis();
  updateTimerMs = millis();
  updateLCDDisplayMs = millis();
  showWrongMessageMs = millis();
  pushInfoMs = millis();
  updateIndicatorsMs = millis();
  timerCountDown = MAX_TIME_COUNTDOWN;

  for (int i = 0; i < 8; i++) {
    pinMode(bitPins[i], INPUT_PULLUP);
  }
  pinMode(CheckPin, INPUT_PULLUP);

  pinMode(LED_PROX_1, OUTPUT);
  pinMode(LED_PROX_2, OUTPUT);
  pinMode(LED_PROX_3, OUTPUT);
  pinMode(LED_WIN, OUTPUT);
  pinMode(LED_LOSE, OUTPUT);
  pinMode(BUZZER_LOSE, OUTPUT);


  Serial.println("2. Init LCD");
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0); lcd.print("Value: ");
  lcd.setCursor(0, 1); lcd.print("READY");

  Serial.println("3. Starting AP");
  int status = WiFi.beginAP(SSID, PASS);
  Serial.print("AP status: ");
  Serial.println(status); // Should be 7 (WL_AP_LISTENING)

  udp.begin(UDP_PORT);
  Serial.println("4. Setup complete");

  Serial.println("WiFi Access Point has started.");
}

void loop() {
  listenForCommands();
  if (waitMillis(&readInputMs, 50) && currentState != ENDED) readInput();
  if (waitMillis(&constructBinaryMs, 100) && currentState != ENDED) constructBinary();
  if (waitMillis(&checkWinConditionMs, 100) && currentState != ENDED) checkWinCondition();
  if (waitMillis(&updateIndicatorsMs, 100)) updateProximityIndicators();
  if (waitMillis(&updateTimerMs, timerCountDown) && currentState != ENDED) updateTimer();
  if (waitMillis(&updateLCDDisplayMs, 200)) updateLCDDisplay();
  if (waitMillis(&showWrongMessageMs, 200)) showWrongMessage();
  if (waitMillis(&pushInfoMs, 50)) broadcastState();
}