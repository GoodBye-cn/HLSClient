#include <Log/Log.h>

#include <iostream>

int main() {
  std::cout << "Hello, World!" << std::endl;
  std::cout << "Hello, World!" << std::endl;
  setLogLevel(LogLevel::LOG_LEVEL_DEBUG);
  DEBUG("main", "This is a debug message\n");

  return 0;
}