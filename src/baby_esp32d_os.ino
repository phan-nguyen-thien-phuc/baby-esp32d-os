#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <string.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDR 0x3C

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// Hardware pin mapping
const int PIN_UP     = 25;
const int PIN_DOWN   = 26;
const int PIN_LEFT   = 27;
const int PIN_RIGHT  = 14;
const int PIN_SELECT = 33;
const int PIN_BACK   = 18;
const int PIN_BUZZER = 32;

// Timing constants
const unsigned long DEBOUNCE_MS     = 35;
const unsigned long DOUBLE_CLICK_MS = 380;

enum ScreenState {
  SCREEN_MENU,
  SCREEN_GAMES_MENU,
  SCREEN_SNAKE,
  SCREEN_CATCH,
  SCREEN_PAD_TEST,
  SCREEN_BTN_MAP,
  SCREEN_SYNTH,
  SCREEN_SYS_INFO,
  SCREEN_CLOCK_MENU,
  SCREEN_RTC,
  SCREEN_STOPWATCH,
  SCREEN_TIMER
};

struct Button {
  int pin;
  bool stableDown;
  bool lastRawDown;
  unsigned long lastChange;
  bool justPressed;
};

Button btnUp     = {PIN_UP,     false, false, 0, false};
Button btnDown   = {PIN_DOWN,   false, false, 0, false};
Button btnLeft   = {PIN_LEFT,   false, false, 0, false};
Button btnRight  = {PIN_RIGHT,  false, false, 0, false};
Button btnSelect = {PIN_SELECT, false, false, 0, false};
Button btnBack   = {PIN_BACK,   false, false, 0, false};

ScreenState currentScreen = SCREEN_MENU;

// Main menu with scroll window
int menuIndex = 0;
int menuScrollOffset = 0;
const int MENU_COUNT = 6;
const int MENU_VISIBLE_ROWS = 3;
const char* menuItems[MENU_COUNT] = {
  "Games",
  "Clock",
  "Pad Test",
  "Button Map",
  "Beep Synth",
  "Sys Info"
};

// Games submenu
int gamesMenuIndex = 0;
const int GAMES_MENU_COUNT = 2;
const char* gamesMenuItems[GAMES_MENU_COUNT] = {
  "Snake",
  "Catch"
};

// Clock submenu
int clockMenuIndex = 0;
const int CLOCK_MENU_COUNT = 3;
const char* clockMenuItems[CLOCK_MENU_COUNT] = {
  "RTC Clock",
  "Stopwatch",
  "Timer"
};

// Synth state
int synthFreq = 880;

// RTC state
int rtcHour = 12, rtcMin = 0, rtcSec = 0;
bool rtcEditing = false;
int rtcField = 0; // 0 = HH, 1 = MM, 2 = SS
unsigned long lastRtcTickMs = 0;

// Stopwatch state
bool swRunning = false;
unsigned long swElapsedMs = 0;
unsigned long swLastMs = 0;

// Timer state
bool tmRunning = false;
bool tmAlarmActive = false;
bool tmEditing = true;
int tmField = 0; // 0 = Min, 1 = Sec
long tmRemainingMs = 60000; // Default: 01:00
unsigned long tmLastMs = 0;
unsigned long lastAlarmBeepMs = 0;

// Snake state (Blue zone: y = 16..63 -> 48 px height, 128 px width, 4x4 cells)
const int SNAKE_CELL_SIZE = 4;
const int SNAKE_TOP_Y     = 16;
const int SNAKE_COLS      = SCREEN_WIDTH / SNAKE_CELL_SIZE;
const int SNAKE_ROWS      = (SCREEN_HEIGHT - SNAKE_TOP_Y) / SNAKE_CELL_SIZE;
const int SNAKE_MAX_LEN   = 160;

enum Dir { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };

struct Point {
  int x;
  int y;
};

Point snakeBody[SNAKE_MAX_LEN];
int snakeLen = 4;
Dir snakeDir = DIR_RIGHT;
Dir queuedDir = DIR_RIGHT;
Point snakeFood = {20, 6};
int snakeScore = 0;
bool snakeRunning = false;
bool snakeGameOver = false;
unsigned long lastSnakeStepMs = 0;
const unsigned long SNAKE_STEP_MS = 140;

// Catch state (Blue zone: y = 16..63)
const int CATCH_TOP_Y          = 16;
const int BASKET_W             = 22;
const int BASKET_H             = 4;
const int BASKET_Y             = 59;
const float BASKET_SPEED       = 2.6f;
const unsigned long BASKET_STEP_MS = 20;
const int ITEM_SIZE            = 4;
const float MAX_CATCH_DX       = 66.0f; // ~half screen width (64 px) +/- 2 px

float basketX = (SCREEN_WIDTH - BASKET_W) / 2.0f;
float itemX = SCREEN_WIDTH / 2.0f;
float lastItemX = SCREEN_WIDTH / 2.0f;
float itemY = CATCH_TOP_Y + 1;
float itemFallSpeed = 1.15f;
bool itemIsHazard = false; // Solid block = point (+10), hollow square = hazard (-1 life if caught)
int catchScore = 0;
int catchLives = 3;
bool catchRunning = false;
bool catchGameOver = false;
unsigned long lastBasketStepMs = 0;
unsigned long lastCatchStepMs = 0;
const unsigned long CATCH_STEP_MS = 22;

unsigned long lastBackClickMs = 0;
unsigned long lastDraw = 0;

void beep(int freq, int durationMs) {
  tone(PIN_BUZZER, freq, durationMs);
}

int centeredX(const char* text, int textSize = 1) {
  int charW = 6 * textSize;
  int w = (int)strlen(text) * charW;
  int x = (SCREEN_WIDTH - w) / 2;
  return max(0, x);
}

void drawCenteredText(int y, const char* text, int textSize = 1) {
  display.setTextSize(textSize);
  display.setCursor(centeredX(text, textSize), y);
  display.print(text);
  display.setTextSize(1);
}

void syncMenuScroll() {
  if (menuIndex < menuScrollOffset) {
    menuScrollOffset = menuIndex;
  } else if (menuIndex >= menuScrollOffset + MENU_VISIBLE_ROWS) {
    menuScrollOffset = menuIndex - MENU_VISIBLE_ROWS + 1;
  }
  int maxOffset = max(0, MENU_COUNT - MENU_VISIBLE_ROWS);
  if (menuScrollOffset < 0) menuScrollOffset = 0;
  if (menuScrollOffset > maxOffset) menuScrollOffset = maxOffset;
}

void updateOneButton(Button &b, unsigned long now) {
  b.justPressed = false;
  bool rawDown = (digitalRead(b.pin) == LOW);

  if (rawDown != b.lastRawDown) {
    b.lastRawDown = rawDown;
    b.lastChange = now;
  }

  if ((now - b.lastChange) >= DEBOUNCE_MS) {
    if (b.stableDown != rawDown) {
      b.stableDown = rawDown;
      if (b.stableDown) {
        b.justPressed = true;
      }
    }
  }
}

void pollButtons() {
  unsigned long now = millis();
  updateOneButton(btnUp, now);
  updateOneButton(btnDown, now);
  updateOneButton(btnLeft, now);
  updateOneButton(btnRight, now);
  updateOneButton(btnSelect, now);
  updateOneButton(btnBack, now);
}

bool backDoubleClicked(unsigned long now) {
  if (!btnBack.justPressed) return false;
  if (lastBackClickMs > 0 && (now - lastBackClickMs) <= DOUBLE_CLICK_MS) {
    lastBackClickMs = 0;
    return true;
  }
  lastBackClickMs = now;
  return false;
}

bool isCellOnSnake(int x, int y) {
  for (int i = 0; i < snakeLen; i++) {
    if (snakeBody[i].x == x && snakeBody[i].y == y) return true;
  }
  return false;
}

void spawnSnakeFood() {
  for (int attempt = 0; attempt < 200; attempt++) {
    int fx = random(0, SNAKE_COLS);
    int fy = random(0, SNAKE_ROWS);
    if (!isCellOnSnake(fx, fy)) {
      snakeFood.x = fx;
      snakeFood.y = fy;
      return;
    }
  }
}

void resetSnakeGame(bool startImmediately) {
  snakeLen = 4;
  snakeDir = DIR_RIGHT;
  queuedDir = DIR_RIGHT;
  snakeScore = 0;
  snakeGameOver = false;
  snakeRunning = startImmediately;

  int startX = SNAKE_COLS / 2;
  int startY = SNAKE_ROWS / 2;
  for (int i = 0; i < snakeLen; i++) {
    snakeBody[i].x = max(0, startX - i);
    snakeBody[i].y = startY;
  }
  spawnSnakeFood();
  lastSnakeStepMs = millis();
}

void stepSnake(unsigned long now) {
  if (currentScreen != SCREEN_SNAKE || !snakeRunning || snakeGameOver) return;
  if ((now - lastSnakeStepMs) < SNAKE_STEP_MS) return;
  lastSnakeStepMs = now;

  snakeDir = queuedDir;
  Point nextHead = snakeBody[0];

  if (snakeDir == DIR_UP)    nextHead.y--;
  if (snakeDir == DIR_DOWN)  nextHead.y++;
  if (snakeDir == DIR_LEFT)  nextHead.x--;
  if (snakeDir == DIR_RIGHT) nextHead.x++;

  if (nextHead.x < 0 || nextHead.x >= SNAKE_COLS ||
      nextHead.y < 0 || nextHead.y >= SNAKE_ROWS) {
    snakeRunning = false;
    snakeGameOver = true;
    beep(220, 180);
    return;
  }

  bool willEat = (nextHead.x == snakeFood.x && nextHead.y == snakeFood.y);
  int checkLimit = willEat ? snakeLen : (snakeLen - 1);
  for (int i = 0; i < checkLimit; i++) {
    if (snakeBody[i].x == nextHead.x && snakeBody[i].y == nextHead.y) {
      snakeRunning = false;
      snakeGameOver = true;
      beep(220, 180);
      return;
    }
  }

  int newLen = willEat ? min(SNAKE_MAX_LEN, snakeLen + 1) : snakeLen;
  for (int i = newLen - 1; i > 0; i--) {
    snakeBody[i] = snakeBody[i - 1];
  }
  snakeBody[0] = nextHead;
  snakeLen = newLen;

  if (willEat) {
    snakeScore += 10;
    beep(1046, 45);
    spawnSnakeFood();
  }
}

void spawnCatchItem() {
  float minAllowedX = 4.0f;
  float maxAllowedX = (float)(SCREEN_WIDTH - ITEM_SIZE - 4);

  float lowX  = max(minAllowedX, lastItemX - MAX_CATCH_DX);
  float highX = min(maxAllowedX, lastItemX + MAX_CATCH_DX);

  if (highX < lowX) {
    lowX = minAllowedX;
    highX = maxAllowedX;
  }

  itemX = (float)random((int)lowX, (int)highX + 1);
  lastItemX = itemX;

  itemY = (float)(CATCH_TOP_Y + 1);
  itemIsHazard = (random(0, 5) == 0); // ~20% chance for hazard
  float speedBonus = min(1.3f, catchScore * 0.004f);
  itemFallSpeed = (itemIsHazard ? 1.25f : 1.05f) + speedBonus;
}

void resetCatchGame(bool startImmediately) {
  basketX = (SCREEN_WIDTH - BASKET_W) / 2.0f;
  lastItemX = SCREEN_WIDTH / 2.0f;
  catchScore = 0;
  catchLives = 3;
  catchGameOver = false;
  catchRunning = startImmediately;
  spawnCatchItem();
  unsigned long now = millis();
  lastBasketStepMs = now;
  lastCatchStepMs = now;
}

void stepCatch(unsigned long now) {
  if (currentScreen != SCREEN_CATCH || !catchRunning || catchGameOver) return;

  // Smooth basket movement
  if ((now - lastBasketStepMs) >= BASKET_STEP_MS) {
    lastBasketStepMs = now;
    if (btnLeft.stableDown && !btnRight.stableDown) {
      basketX = max(0.0f, basketX - BASKET_SPEED);
    }
    if (btnRight.stableDown && !btnLeft.stableDown) {
      basketX = min((float)(SCREEN_WIDTH - BASKET_W), basketX + BASKET_SPEED);
    }
  }

  if ((now - lastCatchStepMs) < CATCH_STEP_MS) return;
  lastCatchStepMs = now;

  itemY += itemFallSpeed;

  // Check basket catch zone
  if (itemY + ITEM_SIZE >= BASKET_Y &&
      itemY <= BASKET_Y + BASKET_H &&
      itemX + ITEM_SIZE >= basketX &&
      itemX <= basketX + BASKET_W) {
    if (itemIsHazard) {
      catchLives--;
      beep(240, 130);
      if (catchLives <= 0) {
        catchLives = 0;
        catchRunning = false;
        catchGameOver = true;
      } else {
        spawnCatchItem();
      }
    } else {
      catchScore += 10;
      beep(980, 40);
      spawnCatchItem();
    }
    return;
  }

  // Item hit bottom without being caught
  if (itemY + ITEM_SIZE >= SCREEN_HEIGHT) {
    if (!itemIsHazard) {
      catchLives--;
      beep(320, 110);
      if (catchLives <= 0) {
        catchLives = 0;
        catchRunning = false;
        catchGameOver = true;
        return;
      }
    }
    spawnCatchItem();
  }
}

void updateClocks(unsigned long now) {
  while ((now - lastRtcTickMs) >= 1000) {
    lastRtcTickMs += 1000;
    rtcSec++;
    if (rtcSec >= 60) {
      rtcSec = 0;
      rtcMin++;
      if (rtcMin >= 60) {
        rtcMin = 0;
        rtcHour = (rtcHour + 1) % 24;
      }
    }
  }

  if (swRunning) {
    swElapsedMs += (now - swLastMs);
  }
  swLastMs = now;

  if (tmRunning) {
    unsigned long dt = now - tmLastMs;
    if ((long)dt >= tmRemainingMs) {
      tmRemainingMs = 0;
      tmRunning = false;
      tmAlarmActive = true;
      lastAlarmBeepMs = 0;
    } else {
      tmRemainingMs -= dt;
    }
  }
  tmLastMs = now;

  if (tmAlarmActive && (now - lastAlarmBeepMs >= 450)) {
    lastAlarmBeepMs = now;
    beep(1320, 120);
  }
}

void drawHeader(const char* title) {
  display.setCursor(0, 2);
  display.print(title);
  display.drawFastHLine(0, 15, 128, SSD1306_WHITE);
}

void drawKeyBox(int x, int y, int w, int h, const char* label, bool pressed) {
  if (pressed) {
    display.fillRect(x, y, w, h, SSD1306_WHITE);
    display.setTextColor(SSD1306_BLACK);
  } else {
    display.drawRect(x, y, w, h, SSD1306_WHITE);
    display.setTextColor(SSD1306_WHITE);
  }
  display.setCursor(x + 3, y + 2);
  display.print(label);
  display.setTextColor(SSD1306_WHITE);
}

void printTwoDigits(int v) {
  if (v < 10) display.print('0');
  display.print(v);
}

void handleLogic() {
  unsigned long now = millis();

  if (tmAlarmActive && (btnSelect.justPressed || btnBack.justPressed)) {
    tmAlarmActive = false;
    noTone(PIN_BUZZER);
    beep(520, 50);
    return;
  }

  if (currentScreen == SCREEN_MENU) {
    lastBackClickMs = 0;
    if (btnUp.justPressed) {
      menuIndex = (menuIndex - 1 + MENU_COUNT) % MENU_COUNT;
      syncMenuScroll();
      beep(650, 35);
    }
    if (btnDown.justPressed) {
      menuIndex = (menuIndex + 1) % MENU_COUNT;
      syncMenuScroll();
      beep(520, 35);
    }
    if (btnSelect.justPressed) {
      beep(980, 50);
      if (menuIndex == 0)      currentScreen = SCREEN_GAMES_MENU;
      else if (menuIndex == 1) currentScreen = SCREEN_CLOCK_MENU;
      else if (menuIndex == 2) currentScreen = SCREEN_PAD_TEST;
      else if (menuIndex == 3) currentScreen = SCREEN_BTN_MAP;
      else if (menuIndex == 4) currentScreen = SCREEN_SYNTH;
      else if (menuIndex == 5) currentScreen = SCREEN_SYS_INFO;
    }
    return;
  }

  if (currentScreen == SCREEN_GAMES_MENU) {
    if (btnBack.justPressed) {
      beep(440, 40);
      currentScreen = SCREEN_MENU;
      return;
    }
    if (btnUp.justPressed) {
      gamesMenuIndex = (gamesMenuIndex - 1 + GAMES_MENU_COUNT) % GAMES_MENU_COUNT;
      beep(650, 35);
    }
    if (btnDown.justPressed) {
      gamesMenuIndex = (gamesMenuIndex + 1) % GAMES_MENU_COUNT;
      beep(520, 35);
    }
    if (btnSelect.justPressed) {
      beep(980, 50);
      if (gamesMenuIndex == 0) {
        resetSnakeGame(false);
        currentScreen = SCREEN_SNAKE;
      } else if (gamesMenuIndex == 1) {
        resetCatchGame(false);
        currentScreen = SCREEN_CATCH;
      }
    }
    return;
  }

  if (currentScreen == SCREEN_SNAKE) {
    if (btnBack.justPressed) {
      snakeRunning = false;
      beep(440, 40);
      currentScreen = SCREEN_GAMES_MENU;
      return;
    }

    if (btnUp.justPressed && snakeDir != DIR_DOWN)    queuedDir = DIR_UP;
    if (btnDown.justPressed && snakeDir != DIR_UP)     queuedDir = DIR_DOWN;
    if (btnLeft.justPressed && snakeDir != DIR_RIGHT)  queuedDir = DIR_LEFT;
    if (btnRight.justPressed && snakeDir != DIR_LEFT)  queuedDir = DIR_RIGHT;

    if (btnSelect.justPressed) {
      if (snakeGameOver || !snakeRunning) {
        resetSnakeGame(true);
        beep(880, 50);
      }
    }
    return;
  }

  if (currentScreen == SCREEN_CATCH) {
    if (btnBack.justPressed) {
      catchRunning = false;
      beep(440, 40);
      currentScreen = SCREEN_GAMES_MENU;
      return;
    }

    if (btnSelect.justPressed) {
      if (catchGameOver || !catchRunning) {
        resetCatchGame(true);
        beep(880, 50);
      }
    }
    return;
  }

  if (currentScreen == SCREEN_CLOCK_MENU) {
    if (btnBack.justPressed) {
      beep(440, 40);
      currentScreen = SCREEN_MENU;
      return;
    }
    if (btnUp.justPressed) {
      clockMenuIndex = (clockMenuIndex - 1 + CLOCK_MENU_COUNT) % CLOCK_MENU_COUNT;
      beep(650, 35);
    }
    if (btnDown.justPressed) {
      clockMenuIndex = (clockMenuIndex + 1) % CLOCK_MENU_COUNT;
      beep(520, 35);
    }
    if (btnSelect.justPressed) {
      beep(980, 50);
      if (clockMenuIndex == 0) {
        rtcEditing = false;
        currentScreen = SCREEN_RTC;
      } else if (clockMenuIndex == 1) {
        currentScreen = SCREEN_STOPWATCH;
      } else if (clockMenuIndex == 2) {
        tmEditing = (tmRemainingMs > 0 && !tmRunning);
        currentScreen = SCREEN_TIMER;
      }
    }
    return;
  }

  if (currentScreen == SCREEN_PAD_TEST || currentScreen == SCREEN_BTN_MAP) {
    if (backDoubleClicked(now)) {
      beep(440, 45);
      currentScreen = SCREEN_MENU;
      return;
    }
    if (btnBack.justPressed) {
      beep(494, 35);
    }
  } else if (currentScreen == SCREEN_RTC || currentScreen == SCREEN_STOPWATCH || currentScreen == SCREEN_TIMER) {
    if (btnBack.justPressed) {
      rtcEditing = false;
      beep(440, 40);
      currentScreen = SCREEN_CLOCK_MENU;
      return;
    }
  } else {
    if (btnBack.justPressed) {
      lastBackClickMs = 0;
      beep(440, 40);
      currentScreen = SCREEN_MENU;
      return;
    }
  }

  if (currentScreen == SCREEN_PAD_TEST) {
    if (btnUp.justPressed)     beep(523, 35);
    if (btnDown.justPressed)   beep(392, 35);
    if (btnLeft.justPressed)   beep(466, 35);
    if (btnRight.justPressed)  beep(659, 35);
    if (btnSelect.justPressed) beep(880, 55);
  } else if (currentScreen == SCREEN_SYNTH) {
    if (btnUp.justPressed) {
      synthFreq = min(2400, synthFreq + 100);
      beep(synthFreq, 35);
    }
    if (btnDown.justPressed) {
      synthFreq = max(150, synthFreq - 100);
      beep(synthFreq, 35);
    }
    if (btnSelect.justPressed || btnRight.justPressed) {
      beep(synthFreq, 140);
    }
  } else if (currentScreen == SCREEN_RTC) {
    if (btnSelect.justPressed) {
      rtcEditing = !rtcEditing;
      rtcField = 0;
      beep(820, 45);
    }
    if (rtcEditing) {
      if (btnLeft.justPressed)  { rtcField = (rtcField + 2) % 3; beep(580, 30); }
      if (btnRight.justPressed) { rtcField = (rtcField + 1) % 3; beep(660, 30); }
      if (btnUp.justPressed) {
        if (rtcField == 0) rtcHour = (rtcHour + 1) % 24;
        else if (rtcField == 1) rtcMin = (rtcMin + 1) % 60;
        else rtcSec = (rtcSec + 1) % 60;
        beep(740, 30);
      }
      if (btnDown.justPressed) {
        if (rtcField == 0) rtcHour = (rtcHour + 23) % 24;
        else if (rtcField == 1) rtcMin = (rtcMin + 59) % 60;
        else rtcSec = (rtcSec + 59) % 60;
        beep(540, 30);
      }
    }
  } else if (currentScreen == SCREEN_STOPWATCH) {
    if (btnSelect.justPressed) {
      swRunning = !swRunning;
      swLastMs = now;
      beep(swRunning ? 880 : 620, 45);
    }
    if (!swRunning && btnRight.justPressed) {
      swElapsedMs = 0;
      beep(480, 45);
    }
  } else if (currentScreen == SCREEN_TIMER) {
    if (btnSelect.justPressed) {
      if (tmRemainingMs > 0) {
        tmRunning = !tmRunning;
        tmEditing = !tmRunning;
        tmLastMs = now;
        beep(tmRunning ? 920 : 600, 45);
      }
    }
    if (!tmRunning && tmEditing) {
      if (btnLeft.justPressed || btnRight.justPressed) {
        tmField = 1 - tmField;
        beep(640, 30);
      }
      long mins = tmRemainingMs / 60000;
      long secs = (tmRemainingMs % 60000) / 1000;
      if (btnUp.justPressed) {
        if (tmField == 0) mins = min(99L, mins + 1);
        else secs = (secs + 5) % 60;
        tmRemainingMs = (mins * 60 + secs) * 1000L;
        beep(760, 30);
      }
      if (btnDown.justPressed) {
        if (tmField == 0) mins = max(0L, mins - 1);
        else secs = (secs + 55) % 60;
        tmRemainingMs = (mins * 60 + secs) * 1000L;
        beep(520, 30);
      }
    }
  }
}

void drawUI() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);

  if (currentScreen == SCREEN_MENU) {
    drawHeader("BABY ESP32 OS v0.8");
    syncMenuScroll();

    for (int row = 0; row < MENU_VISIBLE_ROWS; row++) {
      int idx = menuScrollOffset + row;
      if (idx >= MENU_COUNT) break;

      int y = 20 + row * 13;
      if (idx == menuIndex) {
        display.fillRect(0, y - 2, 120, 11, SSD1306_WHITE);
        display.setTextColor(SSD1306_BLACK);
        display.setCursor(4, y);
        display.print("> ");
        display.print(menuItems[idx]);
        display.setTextColor(SSD1306_WHITE);
      } else {
        display.setCursor(4, y);
        display.print("  ");
        display.print(menuItems[idx]);
      }
    }

    display.drawFastVLine(125, 19, 41, SSD1306_WHITE);
    int thumbH = max(8, 41 / MENU_COUNT);
    int thumbY = 19 + (menuIndex * (41 - thumbH)) / max(1, MENU_COUNT - 1);
    display.fillRect(123, thumbY, 5, thumbH, SSD1306_WHITE);
  } else if (currentScreen == SCREEN_GAMES_MENU) {
    drawHeader("GAMES [BCK:OS]");

    for (int i = 0; i < GAMES_MENU_COUNT; i++) {
      int y = 22 + i * 14;
      if (i == gamesMenuIndex) {
        display.fillRect(0, y - 1, 128, 11, SSD1306_WHITE);
        display.setTextColor(SSD1306_BLACK);
        display.setCursor(4, y + 1);
        display.print("> ");
        display.print(gamesMenuItems[i]);
        display.setTextColor(SSD1306_WHITE);
      } else {
        display.setCursor(4, y + 1);
        display.print("  ");
        display.print(gamesMenuItems[i]);
      }
    }
  } else if (currentScreen == SCREEN_SNAKE) {
    display.setCursor(0, 2);
    display.print("SNAKE  PTS:");
    display.print(snakeScore);
    display.drawFastHLine(0, 15, 128, SSD1306_WHITE);

    if (snakeRunning) {
      int fx = snakeFood.x * SNAKE_CELL_SIZE;
      int fy = SNAKE_TOP_Y + snakeFood.y * SNAKE_CELL_SIZE;
      display.fillRect(fx, fy, SNAKE_CELL_SIZE, SNAKE_CELL_SIZE, SSD1306_WHITE);

      for (int i = 0; i < snakeLen; i++) {
        int sx = snakeBody[i].x * SNAKE_CELL_SIZE;
        int sy = SNAKE_TOP_Y + snakeBody[i].y * SNAKE_CELL_SIZE;
        if (i == 0) {
          display.fillRect(sx, sy, SNAKE_CELL_SIZE, SNAKE_CELL_SIZE, SSD1306_WHITE);
        } else {
          display.drawRect(sx, sy, SNAKE_CELL_SIZE, SNAKE_CELL_SIZE, SSD1306_WHITE);
        }
      }
    } else if (snakeGameOver) {
      drawCenteredText(28, "GAME OVER");
      drawCenteredText(42, "SEL: Retry");
    } else {
      drawCenteredText(35, "SEL: Start");
    }
  } else if (currentScreen == SCREEN_CATCH) {
    display.setCursor(0, 2);
    display.print("CATCH S:");
    display.print(catchScore);
    display.print(" L:");
    display.print(catchLives);
    display.drawFastHLine(0, 15, 128, SSD1306_WHITE);

    if (catchRunning) {
      if (itemIsHazard) {
        display.drawRect((int)itemX, (int)itemY, ITEM_SIZE, ITEM_SIZE, SSD1306_WHITE);
      } else {
        display.fillRect((int)itemX, (int)itemY, ITEM_SIZE, ITEM_SIZE, SSD1306_WHITE);
      }

      int bx = (int)basketX;
      display.fillRect(bx, BASKET_Y, BASKET_W, BASKET_H, SSD1306_WHITE);
      display.drawFastVLine(bx, BASKET_Y - 2, 2, SSD1306_WHITE);
      display.drawFastVLine(bx + BASKET_W - 1, BASKET_Y - 2, 2, SSD1306_WHITE);
    } else if (catchGameOver) {
      drawCenteredText(28, "GAME OVER");
      drawCenteredText(42, "SEL: Retry");
    } else {
      drawCenteredText(35, "SEL: Start");
    }
  } else if (currentScreen == SCREEN_CLOCK_MENU) {
    drawHeader("CLOCK [BCK:OS]");

    for (int i = 0; i < CLOCK_MENU_COUNT; i++) {
      int y = 21 + i * 12;
      if (i == clockMenuIndex) {
        display.fillRect(0, y - 1, 128, 10, SSD1306_WHITE);
        display.setTextColor(SSD1306_BLACK);
        display.setCursor(4, y);
        display.print("> ");
        display.print(clockMenuItems[i]);
        display.setTextColor(SSD1306_WHITE);
      } else {
        display.setCursor(4, y);
        display.print("  ");
        display.print(clockMenuItems[i]);
      }
    }
  } else if (currentScreen == SCREEN_RTC) {
    drawHeader(rtcEditing ? "RTC SET [L/R U/D]" : "RTC CLOCK [SEL:Set]");

    int xStart = 16;
    int yClock = 24;
    display.setTextSize(2);
    display.setCursor(xStart, yClock);
    printTwoDigits(rtcHour);
    display.print(":");
    printTwoDigits(rtcMin);
    display.print(":");
    printTwoDigits(rtcSec);

    if (rtcEditing) {
      int lineX = xStart + rtcField * 36;
      display.drawFastHLine(lineX, yClock + 17, 24, SSD1306_WHITE);
    }

    display.setTextSize(1);
    display.setCursor(0, 52);
    display.print(rtcEditing ? "SEL:OK   BCK:Exit" : "BCK:Clock Menu");
  } else if (currentScreen == SCREEN_STOPWATCH) {
    drawHeader(swRunning ? "STOPWATCH [RUN]" : "STOPWATCH [PAUSED]");

    unsigned long totalTenths = swElapsedMs / 100;
    unsigned long mins = totalTenths / 600;
    unsigned long secs = (totalTenths % 600) / 10;
    unsigned long tenths = totalTenths % 10;

    display.setTextSize(2);
    display.setCursor(12, 24);
    printTwoDigits((int)mins);
    display.print(":");
    printTwoDigits((int)secs);
    display.print(".");
    display.print(tenths);

    display.setTextSize(1);
    display.setCursor(0, 52);
    display.print("SEL:Start/Stop R:Clr");
  } else if (currentScreen == SCREEN_TIMER) {
    drawHeader(tmAlarmActive ? "TIMER DONE! [SEL]" : (tmRunning ? "TIMER [RUNNING]" : "TIMER [SET/PAUSE]"));

    long totalSec = (tmRemainingMs + 999) / 1000;
    long mins = totalSec / 60;
    long secs = totalSec % 60;

    display.setTextSize(2);
    display.setCursor(22, 24);
    if (!tmRunning && tmEditing && tmField == 0) display.print("[");
    printTwoDigits((int)mins);
    if (!tmRunning && tmEditing && tmField == 0) display.print("]");
    display.print(":");
    if (!tmRunning && tmEditing && tmField == 1) display.print("[");
    printTwoDigits((int)secs);
    if (!tmRunning && tmEditing && tmField == 1) display.print("]");

    display.setTextSize(1);
    display.setCursor(0, 52);
    if (tmAlarmActive) {
      display.print("Press SEL or BCK!");
    } else if (!tmRunning && tmEditing) {
      display.print("L/R:Fld U/D:Adj Go");
    } else {
      display.print("SEL:Pause  BCK:Exit");
    }
  } else if (currentScreen == SCREEN_PAD_TEST) {
    drawHeader("PAD TEST [2x BCK]");

    display.setCursor(0, 20);
    display.print("U:"); display.print(btnUp.stableDown ? "1 " : "0 ");
    display.print("D:"); display.print(btnDown.stableDown ? "1 " : "0 ");
    display.print("L:"); display.print(btnLeft.stableDown ? "1 " : "0 ");
    display.print("R:"); display.print(btnRight.stableDown ? "1" : "0");

    display.setCursor(0, 35);
    display.print("SEL:");
    display.print(btnSelect.stableDown ? "1   " : "0   ");
    display.print("BCK:");
    display.print(btnBack.stableDown ? "1" : "0");

    display.setCursor(0, 52);
    display.print("6 Keys Ready");
  } else if (currentScreen == SCREEN_BTN_MAP) {
    drawHeader("BTN MAP [2x BCK]");

    drawKeyBox(18, 18, 14, 11, "U", btnUp.stableDown);
    drawKeyBox(4,  29, 14, 11, "L", btnLeft.stableDown);
    drawKeyBox(32, 29, 14, 11, "R", btnRight.stableDown);
    drawKeyBox(18, 40, 14, 11, "D", btnDown.stableDown);

    drawKeyBox(4,  52, 26, 11, "BCK", btnBack.stableDown);
    drawKeyBox(34, 52, 26, 11, "SEL", btnSelect.stableDown);

    display.setCursor(68, 19); display.print("U:25 D:26");
    display.setCursor(68, 29); display.print("L:27 R:14");
    display.setCursor(68, 39); display.print("SEL: 33");
    display.setCursor(68, 49); display.print("BCK: 18");
  } else if (currentScreen == SCREEN_SYNTH) {
    drawHeader("BEEP SYNTH");

    display.setCursor(0, 20);
    display.print("Freq (U/D):");
    display.setTextSize(2);
    display.setCursor(0, 32);
    display.print(synthFreq);
    display.print(" Hz");

    display.setTextSize(1);
    display.setCursor(0, 54);
    display.print("[SEL] Play Tone");
  } else if (currentScreen == SCREEN_SYS_INFO) {
    drawHeader("SYS INFO");

    display.setCursor(0, 20);
    display.print("Up: ");
    display.print(millis() / 1000);
    display.print(" s");

    display.setCursor(0, 34);
    display.print("Free Heap: ");
    display.print(ESP.getFreeHeap());
    display.print(" B");

    display.setCursor(0, 50);
    display.print("MCU: ESP32-D");
  }

  display.display();
}

void setup() {
  Serial.begin(115200);
  randomSeed(esp_random());

  pinMode(PIN_UP, INPUT_PULLUP);
  pinMode(PIN_DOWN, INPUT_PULLUP);
  pinMode(PIN_LEFT, INPUT_PULLUP);
  pinMode(PIN_RIGHT, INPUT_PULLUP);
  pinMode(PIN_SELECT, INPUT_PULLUP);
  pinMode(PIN_BACK, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);

  Wire.begin(21, 22);
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    while (true) {
      delay(500);
    }
  }

  unsigned long startMs = millis();
  lastRtcTickMs = startMs;
  swLastMs = startMs;
  tmLastMs = startMs;

  resetSnakeGame(false);
  resetCatchGame(false);
  beep(784, 70);
  drawUI();
}

void loop() {
  unsigned long now = millis();
  pollButtons();
  updateClocks(now);
  handleLogic();
  stepSnake(now);
  stepCatch(now);

  if (now - lastDraw >= 45) {
    lastDraw = now;
    drawUI();
  }
}
