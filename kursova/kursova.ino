#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <AccelStepper.h>

const char* ap_ssid     = "Kobryn";
const char* ap_password = "password123";

#define IN1_A 5   // D1
#define IN2_A 4   // D2
#define IN3_A 14  // D5
#define IN4_A 13  // D7

#define IN1_B 0   // D3
#define IN2_B 2   // D4
#define IN3_B 3   // RX
#define IN4_B 1   // TX

AccelStepper stepper1(AccelStepper::HALF4WIRE, IN1_A, IN3_A, IN2_A, IN4_A);
AccelStepper stepper2(AccelStepper::HALF4WIRE, IN1_B, IN3_B, IN2_B, IN4_B);

const float STEPS_PER_DEGREE = 2048.0 / 360.0;
const long STEPS_PER_REVOLUTION = 2048; 

const int N_REVOLUTIONS = 7; 

ESP8266WebServer server(80);

bool isStopped = false;

enum SystemState {
  IDLE,               
  RESETTING_BIN,      
  HOISTING,           
  WAITING_FOR_DROP,   
  MOVING_BIN          
};

SystemState currentState = IDLE;

unsigned long stateStartTime = 0;
unsigned long requiredWaitDelay = 0; 
long targetSteps2 = 0;               

void disableCoils1() {
  digitalWrite(IN1_A, LOW); digitalWrite(IN2_A, LOW);
  digitalWrite(IN3_A, LOW); digitalWrite(IN4_A, LOW);
}
void disableCoils2() {
  digitalWrite(IN1_B, LOW); digitalWrite(IN2_B, LOW);
  digitalWrite(IN3_B, LOW); digitalWrite(IN4_B, LOW);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
    
  pinMode(IN1_A, OUTPUT); pinMode(IN2_A, OUTPUT);
  pinMode(IN3_A, OUTPUT); pinMode(IN4_A, OUTPUT);
  pinMode(IN1_B, OUTPUT); pinMode(IN2_B, OUTPUT);
  pinMode(IN3_B, OUTPUT); pinMode(IN4_B, OUTPUT);

  disableCoils1();
  disableCoils2();

  stepper1.setMaxSpeed(500);
  stepper1.setAcceleration(250); 

  stepper2.setMaxSpeed(400);
  stepper2.setAcceleration(250); 


  stepper2.setCurrentPosition(0);

  WiFi.softAP(ap_ssid, ap_password);

  server.on("/api-control", []() {
    if (currentState != IDLE) {
      Serial.println("can not change presets while in progress!");
      server.send(423, "text/plain", "BUSY_LOCKED"); 
      return; 
    }

    isStopped = false;
    int speed1 = server.arg("speed1").toInt();
    int angle2 = server.arg("angle2").toInt();
    
    Serial.printf("\n--- preset start --- M1 speed: %d, M2 angle: %d\n", speed1, angle2);

    stepper1.setMaxSpeed(speed1);
    targetSteps2 = angle2 * STEPS_PER_DEGREE;

    if (speed1 < 150) {
      requiredWaitDelay = 4000; 
    } else {
      requiredWaitDelay = 1500; 
    }

    stepper2.moveTo(0);
    
    currentState = RESETTING_BIN;
    server.send(200, "text/plain", "OK_STARTING");
  });

  server.on("/api-stop", []() {
    isStopped = true;
    currentState = IDLE;
    stepper1.stop();
    stepper2.stop();
    disableCoils1();
    disableCoils2();
    server.send(200, "text/plain", "STOPPED");
  });

  server.begin();
}

void loop() {
  server.handleClient();

  if (isStopped) return;

  switch (currentState) {
    
    case RESETTING_BIN:
      if (stepper2.distanceToGo() != 0) {
        stepper2.run();
      } else {
        disableCoils2(); 
        
        long targetSteps1 = N_REVOLUTIONS * STEPS_PER_REVOLUTION;
        stepper1.move(targetSteps1); 
        
        currentState = HOISTING;
        Serial.println("bin is on the place. lifting starts");
      }
      break;

    case HOISTING:
      if (stepper1.distanceToGo() != 0) {
        stepper1.run();
      } else {
        disableCoils1(); 
        stateStartTime = millis(); 
        currentState = WAITING_FOR_DROP;
        Serial.println("waiting for fall");
      }
      break;

    case WAITING_FOR_DROP:
      if (millis() - stateStartTime >= requiredWaitDelay) {
        // Вантаж упав, відводимо кошик на кут поточного пресету
        stepper2.moveTo(targetSteps2);
        currentState = MOVING_BIN;
        Serial.println("Запуск відведення кошика.");
      }
      break;

    case MOVING_BIN:
      if (stepper2.distanceToGo() != 0) {
        stepper2.run();
      } else {
        disableCoils2(); 
        currentState = IDLE; // ТІЛЬКИ ТЕПЕР система звільняється і замок знімається
        Serial.println("cycle is done");
      }
      break;

    case IDLE:
      break;
  }
}