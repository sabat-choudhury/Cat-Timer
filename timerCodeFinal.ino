#include <stdint.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);

const int stopButton = 2;
const int catButton = 3;
const int pawButtons[] = {4, 5, 6};
const int buzzer = 12;

const int studyMinutes[] = {15, 30, 45};
const int breakMinutes[] = {5, 10, 15};
const int growthTargets[] = {45, 135, 270};
const uint32_t ratingWindow = 60000;
const uint32_t exitWindow = 10000;

const char* const catNames[] = {
  "Kitten", "Young cat", "Adult cat", "Senior cat"
};

unsigned char catIcon[] = {
  0b00000, 0b10001, 0b11011, 0b11111,
  0b10101, 0b11111, 0b01110, 0b00000
};

enum Screen { HOME, CAT_INFO, STUDY, BREAK, RATING, RESULTS, EXIT_CONFIRM };
void startTimer(Screen next, int minutes, uint32_t now);

Screen screen = HOME;
int session = 0;
bool paused = false;
uint32_t startedAt = 0;
uint32_t duration = 0;
int lastDisplayedSeconds = -1;

uint32_t ratedSessions = 0;
uint32_t ratingTotal = 0;
int growthPoints = 0;

int readButton(uint32_t now) {
  static int lastReading = 0;
  static int stableReading = 0;
  static uint32_t changedAt = 0;

  int reading = 0;
  for (int pin = stopButton; pin <= pawButtons[2]; pin++) {
    if (digitalRead(pin) == LOW) {
      reading = pin;
      break;
    }
  }

  if (reading != lastReading) {
    lastReading = reading;
    changedAt = now;
  }

  if (now - changedAt < 30 || reading == stableReading) {
    return 0;
  }

  stableReading = reading;
  return stableReading;
}

void showCat() {
  int stage = 0;
  while (stage < 3 && growthPoints >= growthTargets[stage]) {
    stage++;
  }

  lcd.setCursor(0, 1);
  lcd.write(static_cast<unsigned char>(0));
  lcd.print(' ');
  lcd.print(stage + 1);
  lcd.print("/4 ");
  lcd.print(catNames[stage]);
}

void showHome() {
  screen = HOME;
  lcd.clear();
  lcd.print("Choose 15/30/45");
  showCat();
}

void showCatInfo() {
  screen = CAT_INFO;
  lcd.clear();
  lcd.print("Cat: ");
  lcd.print(growthPoints);
  lcd.print('/');
  lcd.print(growthTargets[2]);
  lcd.print(" pts");
  showCat();
}

void showTimerTitle() {
  lcd.setCursor(0, 0);
  if (screen == STUDY) {
    lcd.print("Study Session   ");
  } else {
    lcd.print(paused ? "Break Paused    " : "Break Time      ");
  }
}

void showTime(uint32_t timeLeft) {
  int totalSeconds = (timeLeft + 999) / 1000;
  if (totalSeconds == lastDisplayedSeconds) {
    return;
  }

  lastDisplayedSeconds = totalSeconds;
  int minutes = totalSeconds / 60;
  int seconds = totalSeconds % 60;

  lcd.setCursor(0, 1);
  lcd.print("Time: ");
  if (minutes < 10) lcd.print('0');
  lcd.print(minutes);
  lcd.print(':');
  if (seconds < 10) lcd.print('0');
  lcd.print(seconds);
}

void startTimer(Screen next, int minutes, uint32_t now) {
  screen = next;
  startedAt = now;
  duration = static_cast<uint32_t>(minutes) * 60 * 1000;
  paused = false;
  lastDisplayedSeconds = -1;

  lcd.clear();
  showTimerTitle();
  showTime(duration);
}

void resumeTimer(uint32_t now) {
  paused = false;
  startedAt = now;
  lastDisplayedSeconds = -1;
  lcd.clear();
  showTimerTitle();
  showTime(duration);
}

void promptRating() {
  lcd.clear();
  lcd.print("Session Done!");

  for (int i = 0; i < 3; i++) {
    tone(buzzer, 1000, 250);
    delay(350);
  }

  screen = RATING;
  lcd.clear();
  lcd.print("Rate it: 1-3");
  lcd.setCursor(0, 1);
  lcd.print("Paws / Stop=skip");
  startedAt = millis();
}

void showRatingResult(int rating, uint32_t now) {
  ratingTotal += rating;
  ratedSessions++;

  growthPoints += studyMinutes[session] * rating;
  if (growthPoints > growthTargets[2]) {
    growthPoints = growthTargets[2];
  }

  screen = RESULTS;
  startedAt = now;
  lcd.clear();
  lcd.print("Avg: ");
  lcd.print(static_cast<float>(ratingTotal) / ratedSessions, 1);
  lcd.print("/3");

  lcd.setCursor(0, 1);
  lcd.print("Points: ");
  lcd.print(growthPoints);
  lcd.print('/');
  lcd.print(growthTargets[2]);
}

void setup() {
  pinMode(stopButton, INPUT_PULLUP);
  pinMode(catButton, INPUT_PULLUP);
  for (int pin : pawButtons) {
    pinMode(pin, INPUT_PULLUP);
  }
  pinMode(buzzer, OUTPUT);

  lcd.init();
  lcd.backlight();
  lcd.createChar(0, catIcon);
  showHome();
}

void loop() {
  uint32_t now = millis();
  int button = readButton(now);
  int paw = -1;

  for (int i = 0; i < 3; i++) {
    if (button == pawButtons[i]) {
      paw = i;
      break;
    }
  }

  switch (screen) {
    case HOME:
      if (button == catButton) {
        showCatInfo();
      } else if (paw >= 0) {
        session = paw;
        startTimer(STUDY, studyMinutes[session], now);
      }
      break;

    case CAT_INFO:
      if (button == catButton) {
        showHome();
      }
      break;

    case STUDY:
    case BREAK: {
      if (paused) {
        if (screen == STUDY && button == stopButton) {
          screen = EXIT_CONFIRM;
          startedAt = now;
          lcd.clear();
          lcd.print("Are you sure?");
          lcd.setCursor(0, 1);
          lcd.print("2:Yes  3:No");
        } else if ((screen == STUDY && button == catButton) ||
                   (screen == BREAK && button == stopButton)) {
          resumeTimer(now);
        }
        break;
      }

      uint32_t elapsed = now - startedAt;
      if (elapsed >= duration) {
        if (screen == STUDY) {
          promptRating();
        } else {
          tone(buzzer, 1300, 300);
          showHome();
        }
        break;
      }

      uint32_t timeLeft = duration - elapsed;
      if (button == stopButton) {
        duration = timeLeft;
        paused = true;

        if (screen == STUDY) {
          lcd.clear();
          lcd.print("Study paused");
          lcd.setCursor(0, 1);
          lcd.print("2:Exit 3:Resume");
          break;
        }

        showTimerTitle();
      }

      showTime(timeLeft);
      break;
    }

    case EXIT_CONFIRM:
      if (button == catButton || now - startedAt >= exitWindow) {
        screen = STUDY;
        resumeTimer(now);
      } else if (button == stopButton) {
        paused = false;
        showHome();
      }
      break;

    case RATING:
      if (button == stopButton || now - startedAt >= ratingWindow) {
        startTimer(BREAK, breakMinutes[session], now);
      } else if (paw >= 0) {
        showRatingResult(paw + 1, now);
      }
      break;

    case RESULTS:
      if (now - startedAt >= 3000) {
        startTimer(BREAK, breakMinutes[session], now);
      }
      break;
  }
}