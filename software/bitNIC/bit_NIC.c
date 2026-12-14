/**
BSD 3-Clause License

Copyright (c) 2026, bitaggregat GmbH

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include "ch32fun.h"
#include "songs/weihnachtslieder.h"
#include <stdint.h>
#include <stdlib.h>

/* GPIO pins */
#define LED_1 PC7
#define LED_2 PC4
#define LED_3 PC3
#define LED_4 PC2
#define LED_5 PC1

#define LED_RED PD6

#define PIN_BUZZER PD4

#define BUTTON PC0

/* LED MASK */
#define LED1_MASK 0x01
#define LED2_MASK 0x02
#define LED3_MASK 0x04
#define LED4_MASK 0x08
#define LED5_MASK 0x10

#define INTERVAL_LED_MS 200

// brightness levels 0..31
#define PWM_STEPS 32
// 32 × 150 µs = 4.8 ms → ~208 Hz, no visible flicker
#define PWM_SLOT_US 150
// how often brightness changes
#define FADE_STEP_MS 15
// steps per full breath (power of 2!) → 128 × 15 ms ≈ 1.9 s
#define FADE_PERIOD 128
// phase shift between LEDs → "wave"
#define FADE_OFFSET (FADE_PERIOD / 5)

static const int led_pin[5] = {LED_1, LED_2, LED_3, LED_4, LED_5};
static uint8_t led_level[5]; // 0..PWM_STEPS-1

#define SONG song_we_wish_you_a_merry_christmas
#define TEMPO 140

/* Global variables */

//********************************************************************************************

uint32_t cur_sys_tick = 0;
// STATE_PAUSING describes that moment where a song is playing, but there is a
// pause between two notes. This is necessary for a pleasant sound signature.
typedef enum { STATE_OFF, STATE_PLAYING, STATE_PAUSING } seq_state_t;
seq_state_t song_state = STATE_OFF;

static void pin_init(void) {
  funPinMode(BUTTON, GPIO_CNF_IN_FLOATING);
  funPinMode(LED_1, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
  funPinMode(LED_2, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
  funPinMode(LED_3, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
  funPinMode(LED_4, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
  funPinMode(LED_5, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);
  funPinMode(LED_RED, GPIO_Speed_10MHz | GPIO_CNF_OUT_PP);

  // The buzzer is driven by hardware PWM on TIM2_CH1. For register details see
  // https://github.com/cnlohr/ch32fun/blob/master/ch32fun/ch32v003hw.h

  // Buzzer: PIN_BUZZER = PD4 = TIM2_CH1 (default AF, no remap)
  funPinMode(PIN_BUZZER, GPIO_CFGLR_OUT_10Mhz_AF_PP);
  RCC->APB1PCENR |= RCC_APB1Periph_TIM2; // TIM2 lives on APB1
  TIM2->PSC = 47;                        // 48 MHz / 48 = 1 MHz tick
  TIM2->CHCTLR1 |= TIM_OC1M_2 | TIM_OC1M_1;
  TIM2->CHCTLR1 |= TIM_OC1PE;
  TIM2->CCER |= TIM_CC1E;
  TIM2->CTLR1 |= TIM_ARPE | TIM_CEN;
}

static void pwm_tone(int freq_hz) {
  if (freq_hz <= 0) {
    TIM2->CH1CVR = 0;
    TIM2->SWEVGR = TIM_UG;
    return;
  }

  uint32_t period = 1000000UL / (uint32_t)freq_hz;
  TIM2->ATRLR = period - 1;
  TIM2->CH1CVR = period / 2;
  TIM2->SWEVGR = TIM_UG;
}

static void melody_update(void) {
  static uint32_t current_note = 0;
  static uint32_t note_start_tick = 0;
  static uint32_t note_duration_ticks = 0;
  static uint32_t current_pause_ms = 0;

  // CASE: Not playing.
  if (song_state == STATE_OFF) {
    return;
  }

  // CASE: Note still playing or pause still active.
  if (cur_sys_tick - note_start_tick < note_duration_ticks) {
    return;
  }

  // CASE: Song is over.
  if (current_note >= sizeof(SONG) / sizeof(SONG[0])) {
    // Turn off everything:
    pwm_tone(0);
    funDigitalWrite(LED_RED, FUN_LOW);

    // Reset all state:
    song_state = STATE_OFF;
    current_note = 0;
    note_start_tick = 0;
    note_duration_ticks = 0;
    current_pause_ms = 0;

    return;
  }

  // CASE: Note just finished, starting pause.
  if (song_state == STATE_PLAYING) {
    funDigitalWrite(LED_RED, FUN_LOW);
    pwm_tone(0);
    note_duration_ticks = Ticks_from_Ms(current_pause_ms);
    note_start_tick = cur_sys_tick;
    song_state = STATE_PAUSING;
    return;
  }

  // CASE: Pause finished, starting next note.
  note n = SONG[current_note];
  // invalid entry: skip it instead of dividing by zero
  // Otherwise funny things start to happen.
  if (n.duration == 0) {
    current_note++;
    return;
  }
  funDigitalWrite(LED_RED, FUN_HIGH);
  pwm_tone(n.frequency);

  int note_duration_ms = ((60000 * 4) / TEMPO) / abs(n.duration);
  // negative duration encodes dotted notes: base + half of base
  if (n.duration < 0)
    note_duration_ms += note_duration_ms / 2;

  current_pause_ms = note_duration_ms / 4;
  note_duration_ticks = Ticks_from_Ms(note_duration_ms - current_pause_ms);

  note_start_tick = cur_sys_tick;
  song_state = STATE_PLAYING;
  current_note++;
}

// Software PWM: call as often as possible from the main loop
static void soft_pwm_update(void) {
  static uint32_t last = 0;
  static uint8_t phase = 0;
  if (TimeElapsed32(cur_sys_tick, last) < (uint32_t)Ticks_from_Us(PWM_SLOT_US))
    return;
  last = cur_sys_tick;
  phase = (phase + 1) & (PWM_STEPS - 1);
  for (int i = 0; i < 5; i++)
    funDigitalWrite(led_pin[i], phase < led_level[i] ? FUN_HIGH : FUN_LOW);
}

static void fade_update(void) {
  static uint32_t last = 0;
  static uint8_t t = 0;
  if (TimeElapsed32(cur_sys_tick, last) < (uint32_t)Ticks_from_Ms(FADE_STEP_MS))
    return;
  last = cur_sys_tick;
  t++;
  for (int i = 0; i < 5; i++) {
    uint8_t p = (t + i * FADE_OFFSET) & (FADE_PERIOD - 1);           // 0..127
    uint8_t tri = (p < FADE_PERIOD / 2) ? p : (FADE_PERIOD - 1 - p); // 0..63
    led_level[i] = (uint16_t)(tri * tri) >> 7;                       // 0..31
  }
}

static void blink_white_leds(void) {
  static uint32_t led_cluster_last_change = 0;
  static const uint8_t pattern[] = {
      7, 22, 26, 7,  12, 25, 23, 24, 29, 30, 21, 24, 20, 12, 3,  25,
      6, 20, 3,  27, 21, 15, 18, 13, 17, 18, 29, 22, 26, 6,  29, 15,
      6, 23, 14, 20, 9,  26, 28, 14, 3,  28, 17, 20, 19, 6,  18, 24,
  };
  static uint8_t i = 0;

  if (TimeElapsed32(cur_sys_tick, led_cluster_last_change) >=
      (uint32_t)Ticks_from_Ms(INTERVAL_LED_MS)) {
    led_cluster_last_change = cur_sys_tick;
    uint8_t r = pattern[i];
    i = (i + 1) % sizeof(pattern);

    funDigitalWrite(LED_1, (r & LED1_MASK) ? FUN_HIGH : FUN_LOW);
    funDigitalWrite(LED_2, (r & LED2_MASK) ? FUN_HIGH : FUN_LOW);
    funDigitalWrite(LED_3, (r & LED3_MASK) ? FUN_HIGH : FUN_LOW);
    funDigitalWrite(LED_4, (r & LED4_MASK) ? FUN_HIGH : FUN_LOW);
    funDigitalWrite(LED_5, (r & LED5_MASK) ? FUN_HIGH : FUN_LOW);
  }
}

static void handle_button(void) {
  static int buttonState;     // the current reading from the input pin
  static int lastButtonState; // the previous reading from the input pin
  static uint32_t lastDebounceTime = 0; // the debounce time
  const uint32_t debounceDelay = (uint32_t)Ticks_from_Ms(50);

  // Source: https://docs.arduino.cc/built-in-examples/digital/Debounce/
  // read the state of the switch into a local variable:
  int reading = funDigitalRead(BUTTON);

  // check to see if you just pressed the button
  // (i.e. the input went from HIGH to LOW), and you've waited long enough
  // since the last press to ignore any noise:

  // If the switch changed, due to noise or pressing:
  if (reading != lastButtonState) {
    // reset the debouncing timer
    lastDebounceTime = cur_sys_tick;
  }

  if ((cur_sys_tick - lastDebounceTime) > debounceDelay) {
    // whatever the reading is at, it's been there for longer than the
    // debounce delay, so take it as the actual current state:

    // if the button state has changed:
    if (reading != buttonState) {
      buttonState = reading;

      // Active-low: external pull-up, pressing pulls the pin to GND.
      if (buttonState == FUN_LOW) {
        funDigitalWrite(LED_RED, FUN_HIGH);
        if (song_state == STATE_OFF) {
          song_state = STATE_PAUSING;
        } else {
          song_state = STATE_OFF;
          pwm_tone(0);
          funDigitalWrite(LED_RED, FUN_LOW);
        }
      }
    }
  }
  // save the reading. Next time through the loop, it'll be the
  // lastButtonState:
  lastButtonState = reading;
}

int main(void) {
  SystemInit();
  funGpioInitAll();
  pin_init();

  while (1) {
    cur_sys_tick = funSysTick32();

    melody_update();
    if (song_state == STATE_OFF) {
      fade_update();
      soft_pwm_update();
    } else {
      blink_white_leds();
    }

    handle_button();
  }
}
