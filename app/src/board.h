#pragma once

#include <cstdint>

// What the console's "fw" commands can ask of the board. main.cc has the board itself.
class TestBoard {
 public:
  virtual void PrintFlags() const = 0;
  virtual void PrintStatus() const = 0;
  virtual void SendRareEvent() = 0;
  virtual void Blink(uint32_t times) = 0;

 protected:
  ~TestBoard() = default;
};

// Gives the console the board, once it runs. Until then, the commands say it is starting.
void SetTestBoard(TestBoard& board);
