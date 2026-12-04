// Minimal OSC, no dynamic memory.
//
// OSC (Open Sound Control) is a very simple binary format:
//   message = address ("/s3/imu/acc/x") + type tags (",f") + values
//   bundle  = "#bundle" + timetag + several messages, each prefixed by its size
// Everything is aligned to 4-byte multiples and numbers are big-endian.
// Writing it by hand (instead of using a library) avoids allocating memory on
// every send, which matters at 100 Hz.
#pragma once
#include <Arduino.h>

class OscWriter {
 public:
  static constexpr size_t CAPACITY = 1400;   // fits in a single Wi-Fi packet

  void reset() { len_ = 0; overflow_ = false; inBundle_ = false; }

  // Starts a bundle. Messages added afterwards go inside it.
  void beginBundle();

  // Message with one float value (the usual case for sensors).
  void addFloat(const char* address, float v);
  // Message with one int value.
  void addInt(const char* address, int32_t v);

  // Message with several arguments: beginMessage(addr, ",sis") + push... + endMessage()
  // Note: after beginBundle() every message is added to the bundle. For a
  // standalone message, call reset() before beginMessage().
  void beginMessage(const char* address, const char* typeTags);
  void pushInt(int32_t v);
  void pushFloat(float v);
  void pushString(const char* s);
  void endMessage();

  const uint8_t* data() const { return buf_; }
  size_t size() const { return len_; }
  bool ok() const { return !overflow_; }

 private:
  void putBytes(const void* p, size_t n);
  void putPad();
  void putString(const char* s);
  void putU32(uint32_t v);

  uint8_t buf_[CAPACITY];
  size_t len_ = 0;
  size_t sizePos_ = 0;
  bool overflow_ = false;
  bool inBundle_ = false;
};

// View of a received message (points into the packet buffer).
struct OscMessage {
  const char* address = nullptr;
  const char* tags = nullptr;       // without the leading comma: "if" = int, float
  static constexpr int MAX_ARGS = 8;
  const uint8_t* args[MAX_ARGS] = {};
  int argCount = 0;

  bool is(const char* addr) const { return address && strcmp(address, addr) == 0; }
  char type(int i) const { return (i < argCount) ? tags[i] : 0; }
  int32_t getInt(int i, int32_t def = 0) const;
  float getFloat(int i, float def = 0) const;   // accepts int or float
  const char* getString(int i, const char* def = "") const;
};

// Reads a packet (single message or bundle) and calls onMessage for each message.
// Returns false if the packet is malformed.
using OscHandler = void (*)(const OscMessage& msg, void* ctx);
bool oscParse(const uint8_t* data, size_t len, OscHandler onMessage, void* ctx);
