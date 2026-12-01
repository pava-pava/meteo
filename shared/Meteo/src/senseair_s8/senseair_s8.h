#pragma once

namespace senseair_s8 {

struct Reading {
  int ppm;
  bool valid;
};

void begin();
Reading read();

}  // namespace senseair_s8
