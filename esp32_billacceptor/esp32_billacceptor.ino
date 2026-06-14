#include <Arduino.h>

/* =========================================================
   BILL ACCEPTOR PIN
========================================================= */
const int GPIO_BILL = 4;

/* =========================================================
   TIMING
========================================================= */
const unsigned long DEBOUNCE_US = 8000;
const unsigned long BILL_FINISH_TIMEOUT = 500;
const unsigned long BILL_LOCK_TIME = 1500;

/* =========================================================
   VARIABLES
========================================================= */
volatile unsigned long lastPulseMicros = 0;
volatile unsigned long lastPulseMillis = 0;
volatile int totalPulses = 0;

bool receivingBill = false;
unsigned long lastBillAcceptedTime = 0;

/* =========================================================
   BILL ACCEPTOR INTERRUPT
========================================================= */
void IRAM_ATTR onBillPulse()
{
    if (millis() - lastBillAcceptedTime < BILL_LOCK_TIME)
        return;

    unsigned long nowMicros = micros();

    if (nowMicros - lastPulseMicros > DEBOUNCE_US)
    {
        totalPulses++;
        lastPulseMicros = nowMicros;
        lastPulseMillis = millis();
        receivingBill = true;
    }
}

/* =========================================================
   SETUP
========================================================= */
void setup()
{
    Serial.begin(115200);

    pinMode(GPIO_BILL, INPUT_PULLUP);

    attachInterrupt(
        digitalPinToInterrupt(GPIO_BILL),
        onBillPulse,
        FALLING);

    Serial.println("Bill Acceptor Ready");
}

/* =========================================================
   LOOP
========================================================= */
void loop()
{
    if (receivingBill &&
        millis() - lastPulseMillis > BILL_FINISH_TIMEOUT)
    {
        noInterrupts();

        int pulses = totalPulses;
        totalPulses = 0;
        receivingBill = false;

        interrupts();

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

        if (billValue > 0)
        {
            lastBillAcceptedTime = millis();

            Serial.print("Detected Bill: ");
            Serial.print(billValue);
            Serial.println(" Riel");
        }
        else
        {
            Serial.println("Unknown Bill");
        }
    }
}