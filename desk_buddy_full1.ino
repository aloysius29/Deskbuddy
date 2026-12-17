#include <Arduino.h>
#include <math.h>
#include <Wire.h>
#include <U8g2lib.h>

// =====================================
// ESP32-C3 SUPERMINI + SH1106 OLED
// DESK BUDDY - all expressions combined
// =====================================
//
// Behaviour:
//   NEUTRAL   : default, most of the time
//   HAPPY     : while the touch sensor is touched
//   SAD       : after the hand is taken off (SAD_DURATION), then back to NEUTRAL
//   SLEEPY    : after SLEEP_AFTER of no interaction, lasts SLEEPY_DURATION, then back to NEUTRAL
//   SURPRISED : at a random time in between (SURPRISE_SHOW), then back to NEUTRAL

#define SDA_PIN 8
#define SCL_PIN 9
#define TOUCH_PIN 4

#define SCREEN_W 128
#define SCREEN_H 64

U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(
  U8G2_R0,
  U8X8_PIN_NONE
);

// =====================================
// BEHAVIOUR TIMING (new)
// =====================================

const unsigned long SAD_DURATION   = 10000;   // sad stays this long after touch is released
const unsigned long SLEEP_AFTER    = 30000;   // normal mode for this long -> sleepy
const unsigned long SLEEPY_DURATION = 10000;  // how long sleepy lasts, then back to normal
const unsigned long SURPRISE_SHOW  = 5000;    // how long a surprise lasts
const unsigned long SURPRISE_MIN   = 8000;    // random gap before a surprise (min)
const unsigned long SURPRISE_MAX   = 22000;   // random gap before a surprise (max)

// =====================================
// EYE CONFIGURATION (your settings)
// =====================================

const int EYE_W = 36;
const int EYE_H = 36;

const int RADIUS = 8;
const int GAP = 14;

const int EYE_Y = 0;

const bool CYCLOPS = false;
const bool PUPIL = false;

const int TOUCH_ENABLED = 1;

// =====================================
// BLINK CONFIGURATION (neutral)
// =====================================

const int CLOSED_HEIGHT = 2;

const unsigned long BLINK_MIN = 2200;
const unsigned long BLINK_MAX = 4200;

const unsigned long CLOSE_TIME = 220;
const unsigned long HOLD_TIME = 65;
const unsigned long OPEN_TIME = 260;

float blinkHeight = 1.0f;

bool blinking = false;

unsigned long blinkStart = 0;
unsigned long nextBlink = 0;

// =====================================
// HAPPY SETTINGS
// =====================================

const int HAPPY_BOTTOM = 45;
const int CENTER_Y = 32;

#define HEART_COUNT 3

struct Heart {
  float x;
  float y;
  float speed;
  int size;
  float phase;
};

Heart hearts[HEART_COUNT];

// =====================================
// SAD SETTINGS
// =====================================

const int SAD_LOOK_X = 18;
const int SAD_LOOK_Y = 13;

const bool SAD_LOOK_AROUND = true;

// width%, height%, top lid%, inner lid%,
// outer lid%, bottom lid%, left eye%, right eye%, heart
const int8_t SAD_MOOD[9] = {
  100, 90, 0, 0, 45, 0, 100, 100, 0
};

// =====================================
// SLEEPY / SURPRISED SETTINGS
// =====================================

const int LOOK_X = 14;
const int LOOK_Y = 5;

const float SPEED = 1.8f;

// Eye size variation during sideways gaze (surprised)
const float EYE_SIZE_CHANGE = 15.0f;

// Sleepy: top eyelid 62%
const int8_t SLEEPY_MOOD[9] = {
  100, 100, 62, 0, 0, 0, 100, 100, 0
};

// Surprised: larger eyes
const int8_t SURPRISED_MOOD[9] = {
  112, 120, 0, 0, 0, 0, 100, 100, 0
};

float cur[9];

float leftEyeScale = 100;
float rightEyeScale = 100;

// =====================================
// STATE
// =====================================

enum Mood {
  NEUTRAL,
  HAPPY,
  SAD,
  SLEEPY,
  SURPRISED
};

Mood mood = NEUTRAL;

unsigned long moodStart = 0;
unsigned long lastInteract = 0;
unsigned long nextSurprise = 0;

bool wasTouched = false;

// Shared eye movement (sad / sleepy / surprised)
float gx = 0;
float gy = 0;

float tgx = 0;
float tgy = 0;

unsigned long nextLook = 0;
unsigned long lastTick = 0;

// =====================================
// HELPERS
// =====================================

static inline int I(float v) {
  return (int)floorf(v + 0.5f);
}

float smoothStep(float t) {

  t = constrain(t, 0.0f, 1.0f);

  return t * t * (3.0f - 2.0f * t);
}

void roundedRect(
  int x, int y,
  int w, int h,
  int r,
  uint8_t color
) {

  if (w <= 0 || h <= 0) return;

  int maxR = (min(w, h) - 1) / 2;

  r = constrain(r, 0, maxR);

  u8g2.setDrawColor(color);

  if (r == 0) {
    u8g2.drawBox(x, y, w, h);
  } else {
    u8g2.drawRBox(x, y, w, h, r);
  }
}

// Rectangle
void fRect(int x, int y, int w, int h, uint8_t c) {

  if (x < 0) {
    w += x;
    x = 0;
  }

  if (y < 0) {
    h += y;
    y = 0;
  }

  if (x + w > SCREEN_W) w = SCREEN_W - x;
  if (y + h > SCREEN_H) h = SCREEN_H - y;

  if (w <= 0 || h <= 0) return;

  u8g2.setDrawColor(c);
  u8g2.drawBox(x, y, w, h);
}

// Rounded rectangle
void fRRect(int x, int y, int w, int h, int r, uint8_t c) {

  if (x < 0) {
    w += x;
    x = 0;
  }

  if (y < 0) {
    h += y;
    y = 0;
  }

  if (w <= 0 || h <= 0) return;

  int m = ((w < h ? w : h) - 2) / 2;

  if (r > m) r = m;

  if (r < 1) {
    fRect(x, y, w, h, c);
    return;
  }

  u8g2.setDrawColor(c);
  u8g2.drawRBox(x, y, w, h, r);
}

// Triangle
void fTri(
  int x0, int y0,
  int x1, int y1,
  int x2, int y2,
  uint8_t c
) {
  u8g2.setDrawColor(c);
  u8g2.drawTriangle(x0, y0, x1, y1, x2, y2);
}

// =====================================
// NEUTRAL: BLINK + EYES
// =====================================

void startBlink() {

  blinking = true;

  blinkStart = millis();
}

void updateBlink() {

  unsigned long now = millis();

  if (!blinking) {

    blinkHeight = 1.0f;

    if (now >= nextBlink) {
      startBlink();
    }

    return;
  }

  unsigned long elapsed = now - blinkStart;

  float height = 1.0f;

  // Closing
  if (elapsed < CLOSE_TIME) {

    float t = (float)elapsed / CLOSE_TIME;

    height = 1.0f -
      (1.0f - (float)CLOSED_HEIGHT / EYE_H)
      * smoothStep(t);

  }

  // Fully closed
  else if (elapsed < CLOSE_TIME + HOLD_TIME) {

    height = (float)CLOSED_HEIGHT / EYE_H;

  }

  // Opening
  else if (elapsed < CLOSE_TIME + HOLD_TIME + OPEN_TIME) {

    float t = (float)(
      elapsed - CLOSE_TIME - HOLD_TIME
    ) / OPEN_TIME;

    height = (float)CLOSED_HEIGHT / EYE_H;

    height +=
      (1.0f - height) * smoothStep(t);

  }

  // Blink finished
  else {

    height = 1.0f;

    blinking = false;

    nextBlink = now + random(
      BLINK_MIN,
      BLINK_MAX
    );
  }

  // Never exceed normal eye size
  blinkHeight = constrain(height,
    (float)CLOSED_HEIGHT / EYE_H,
    1.0f
  );
}

void drawNeutralEyes() {

  int eyeHeight = I(EYE_H * blinkHeight);

  eyeHeight = constrain(
    eyeHeight,
    CLOSED_HEIGHT,
    EYE_H
  );

  int count = CYCLOPS ? 1 : 2;

  int offset = CYCLOPS ? 0 : (GAP / 2 + EYE_W / 2);

  int centerY = SCREEN_H / 2 + EYE_Y;

  for (int e = 0; e < count; e++) {

    int centerX = SCREEN_W / 2;

    if (!CYCLOPS) {
      centerX += (e == 0) ? -offset : offset;
    }

    int x = centerX - EYE_W / 2;

    int y = centerY - eyeHeight / 2;

    // Closed eyes: straight horizontal lines
    if (eyeHeight <= CLOSED_HEIGHT) {

      u8g2.setDrawColor(1);

      u8g2.drawHLine(
        x,
        centerY,
        EYE_W
      );

    } else {

      // Original rounded-square eyes
      roundedRect(
        x,
        y,
        EYE_W,
        eyeHeight,
        RADIUS,
        1
      );
    }
  }
}

// =====================================
// HAPPY: HEARTS + EYES
// =====================================

// All hearts stay on the right side
void resetHeart(int i, bool initial) {

  hearts[i].x = random(105, 124);

  hearts[i].y = initial
    ? random(0, 65)
    : 68 + random(0, 25);

  hearts[i].speed = 0.35f + random(0, 35) / 100.0f;

  hearts[i].size = random(7, 11);

  hearts[i].phase = random(0, 628) / 100.0f;
}

void drawHeart(int x, int y, int size) {

  int r = size / 4;

  if (r < 2) r = 2;

  // Two upper lobes
  u8g2.drawDisc(x - r, y - r / 2, r);
  u8g2.drawDisc(x + r, y - r / 2, r);

  // Lower pointed section
  u8g2.drawTriangle(
    x - 2 * r, y - r / 2,
    x + 2 * r, y - r / 2,
    x, y + size / 2
  );
}

void updateHearts() {

  unsigned long now = millis();

  for (int i = 0; i < HEART_COUNT; i++) {

    hearts[i].y -= hearts[i].speed;

    hearts[i].x +=
      0.18f * sinf(now * 0.002f + hearts[i].phase);

    if (hearts[i].y < -12) {
      resetHeart(i, false);
    }
  }
}

void drawHearts() {

  for (int i = 0; i < HEART_COUNT; i++) {

    int x = round(hearts[i].x);
    int y = round(hearts[i].y);

    if (y > -12 && y < SCREEN_H + 10) {
      drawHeart(x, y, hearts[i].size);
    }
  }
}

void drawHappyEyes() {

  const int leftX = 21;
  const int rightX = 71;

  for (int i = 0; i < 2; i++) {

    int x = (i == 0) ? leftX : rightX;
    int y = CENTER_Y - EYE_H / 2;

    // Original rounded-square eye
    u8g2.setDrawColor(1);

    u8g2.drawRBox(
      x, y,
      EYE_W, EYE_H,
      RADIUS
    );

    // Generator's original happy bottom eyelid
    int bh = EYE_H * HAPPY_BOTTOM / 100;

    int bw = EYE_W + 4;
    int bhh = EYE_H + bh;

    int radius = min(bw, bhh) / 2;

    u8g2.setDrawColor(0);

    u8g2.drawRBox(
      x - 2,
      y + EYE_H - bh,
      bw,
      bhh,
      radius
    );

    u8g2.setDrawColor(1);
  }
}

// =====================================
// SAD EYES
// =====================================

void drawSadEyes() {

  for (int e = 0; e < 2; e++) {

    float w = EYE_W * SAD_MOOD[0] / 100.0f;
    float h = EYE_H * SAD_MOOD[1] / 100.0f;

    float off = GAP / 2.0f + EYE_W / 2.0f;

    // Both eyes move together
    float cx = SCREEN_W / 2.0f
      + (e == 0 ? -off : off) + gx;

    float cy = SCREEN_H / 2.0f
      + EYE_Y + gy;

    int wi = I(w);
    int hi = I(h);

    int x = I(cx - w / 2.0f);
    int y = I(cy - h / 2.0f);

    // Main eye shape
    fRRect(x, y, wi, hi, RADIUS, 1);

    // SAD outer lid
    int oh = I(hi * SAD_MOOD[4] / 100.0f);

    if (oh > 1) {
      if (e == 0) {
        fTri(
          x + wi, y - 1,
          x - 1, y - 1,
          x - 1, y - 1 + oh,
          0
        );
      } else {
        fTri(
          x - 1, y - 1,
          x + wi, y - 1,
          x + wi, y - 1 + oh,
          0
        );
      }
    }
  }
}

// =====================================
// SLEEPY / SURPRISED EYES
// =====================================

void loadExpression(const int8_t *target) {

  for (int i = 0; i < 9; i++) {
    cur[i] = target[i];
  }
}

void drawExpressionEyes() {

  for (int e = 0; e < 2; e++) {

    float eyeScale = (e == 0)
      ? leftEyeScale
      : rightEyeScale;

    float w = EYE_W * cur[0] / 100.0f;
    float h = EYE_H * cur[1] / 100.0f;

    // Apply individual eye size
    w *= eyeScale / 100.0f;
    h *= eyeScale / 100.0f;

    float off = GAP / 2.0f + EYE_W / 2.0f;

    // Both eyes move together
    float cx = SCREEN_W / 2.0f
      + (e == 0 ? -off : off) + gx;

    float cy = SCREEN_H / 2.0f
      + EYE_Y + gy;

    int wi = I(w);
    int hi = I(h);

    if (hi < 1) hi = 1;

    int x = I(cx - w / 2.0f);
    int y = I(cy - h / 2.0f);

    // Main eye
    fRRect(x, y, wi, hi, RADIUS, 1);

    // Sleepy top eyelid
    int th = I(hi * cur[2] / 100.0f);

    if (th > 0) {
      fRect(x - 1, y - 1, wi + 2, th + 1, 0);
    }
  }
}

// =====================================
// MOOD SWITCHING
// =====================================

void changeMood(Mood m) {

  unsigned long now = millis();

  Mood prev = mood;

  mood = m;
  moodStart = now;

  // Neutral / happy eyes are centred, so start gaze from the centre
  if (prev == NEUTRAL || prev == HAPPY) {
    gx = 0;
    gy = 0;
    tgx = 0;
    tgy = 0;
  }

  switch (m) {

    case NEUTRAL:
      blinking = false;
      blinkHeight = 1.0f;
      nextBlink = now + 1500;
      nextSurprise = now + random(SURPRISE_MIN, SURPRISE_MAX);
      break;

    case HAPPY:
      for (int i = 0; i < HEART_COUNT; i++) {
        resetHeart(i, true);
      }
      break;

    case SAD:
      tgx = 0;
      tgy = 0;
      nextLook = now + 500;
      break;

    case SLEEPY:
      loadExpression(SLEEPY_MOOD);
      leftEyeScale = 100;
      rightEyeScale = 100;
      tgx = 0;
      tgy = 0;
      nextLook = now + 500;
      break;

    case SURPRISED:
      loadExpression(SURPRISED_MOOD);
      leftEyeScale = 100;
      rightEyeScale = 100;
      tgx = LOOK_X;
      tgy = 0;
      nextLook = now + 300;
      break;
  }
}

// =====================================
// GAZE / MOVEMENT UPDATE
// =====================================

void updateGaze(unsigned long now) {

  // Smooth movement factor
  float k = 0.22f * SPEED;

  if (k > 1) k = 1;

  // ----- SAD: look all around -----
  if (mood == SAD) {

    if (SAD_LOOK_AROUND && now >= nextLook) {

      const int dirX[9] = { -1, 1, 0, 0, -1, 1, -1, 1, 0 };
      const int dirY[9] = {  0, 0, -1, 1, -1, -1, 1, 1, 0 };

      int d = random(0, 9);

      tgx = dirX[d] * SAD_LOOK_X;
      tgy = dirY[d] * SAD_LOOK_Y;

      nextLook = now + random(700, 1800);
    }
  }

  // ----- SLEEPY: gentle movement -----
  else if (mood == SLEEPY) {

    if (now >= nextLook) {

      int direction = random(0, 5);

      switch (direction) {

        case 0:
          tgx = -LOOK_X * 0.45f;
          tgy = 0;
          break;

        case 1:
          tgx = LOOK_X * 0.45f;
          tgy = 0;
          break;

        case 2:
          tgx = 0;
          tgy = -LOOK_Y;
          break;

        case 3:
          tgx = 0;
          tgy = LOOK_Y;
          break;

        case 4:
          tgx = 0;
          tgy = 0;
          break;
      }

      nextLook = now + random(900, 1800);
    }
  }

  // ----- SURPRISED: focus mainly left and right -----
  else if (mood == SURPRISED) {

    if (now >= nextLook) {

      int direction = random(0, 5);

      switch (direction) {

        case 0:
        case 2:
          tgx = -LOOK_X;
          tgy = 0;
          break;

        case 1:
        case 3:
          tgx = LOOK_X;
          tgy = 0;
          break;

        case 4:
          tgx = 0;
          tgy = 0;
          break;
      }

      nextLook = now + random(700, 1400);
    }
  }

  // Smooth shared movement
  gx += (tgx - gx) * k;
  gy += (tgy - gy) * k;

  // Individual eye sizes (sleepy / surprised only)
  if (mood == SLEEPY || mood == SURPRISED) {

    float gaze = gx / (float)LOOK_X;

    if (gaze > 1) gaze = 1;
    if (gaze < -1) gaze = -1;

    float targetLeft;
    float targetRight;

    if (mood == SURPRISED) {

      // Looking right: right eye bigger
      // Looking left: left eye bigger
      targetLeft = 100.0f - gaze * EYE_SIZE_CHANGE;
      targetRight = 100.0f + gaze * EYE_SIZE_CHANGE;

    } else {

      targetLeft = 100;
      targetRight = 100;
    }

    leftEyeScale += (targetLeft - leftEyeScale) * k;
    rightEyeScale += (targetRight - rightEyeScale) * k;
  }
}

// =====================================
// SETUP
// =====================================

void setup() {

  Serial.begin(115200);

  // ESP32-C3 SuperMini I2C pins
  Wire.begin(SDA_PIN, SCL_PIN);

  u8g2.begin();
  u8g2.setContrast(255);

  randomSeed(micros());

  pinMode(TOUCH_PIN, INPUT);

  for (int i = 0; i < HEART_COUNT; i++) {
    resetHeart(i, true);
  }

  unsigned long now = millis();

  lastInteract = now;

  changeMood(NEUTRAL);

  Serial.println("Desk Buddy Started");
}

// =====================================
// MAIN LOOP
// =====================================

void loop() {

  unsigned long now = millis();

  // ---------- Touch handling ----------
  bool touched = TOUCH_ENABLED && (digitalRead(TOUCH_PIN) == HIGH);

  if (touched && !wasTouched) {

    // Touch started -> happy
    changeMood(HAPPY);
    lastInteract = now;

  } else if (!touched && wasTouched) {

    // Hand taken off -> sad
    changeMood(SAD);
    lastInteract = now;
  }

  if (touched) lastInteract = now;

  wasTouched = touched;

  // ---------- Automatic mood changes ----------
  if (mood == SAD && now - moodStart >= SAD_DURATION) {

    changeMood(NEUTRAL);

  } else if (mood == SURPRISED && now - moodStart >= SURPRISE_SHOW) {

    changeMood(NEUTRAL);

  } else if (mood == SLEEPY && now - moodStart >= SLEEPY_DURATION) {

    // Back to normal; the 30 s countdown to the next sleepy starts now
    changeMood(NEUTRAL);
    lastInteract = now;

  } else if (mood == NEUTRAL) {

    if (now - lastInteract >= SLEEP_AFTER) {

      changeMood(SLEEPY);

    } else if (now >= nextSurprise && !blinking) {

      changeMood(SURPRISED);
    }
  }

  // ---------- Approximately 30 FPS ----------
  if (now - lastTick < 33) return;

  lastTick = now;

  // ---------- Update ----------
  if (mood == NEUTRAL) {
    updateBlink();
  } else if (mood == HAPPY) {
    updateHearts();
  } else {
    updateGaze(now);
  }

  // ---------- Draw ----------
  u8g2.clearBuffer();

  switch (mood) {

    case NEUTRAL:
      drawNeutralEyes();
      break;

    case HAPPY:
      drawHearts();
      drawHappyEyes();
      break;

    case SAD:
      drawSadEyes();
      break;

    case SLEEPY:
    case SURPRISED:
      drawExpressionEyes();
      break;
  }

  u8g2.sendBuffer();
}
