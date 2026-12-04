// OSC mínimo, sin memoria dinámica.
//
// OSC (Open Sound Control) es un formato binario muy simple:
//   mensaje = dirección ("/s3/imu/acc/x") + etiquetas de tipo (",f") + valores
//   bundle  = "#bundle" + marca de tiempo + varios mensajes, cada uno con su tamaño
// Todo va alineado a múltiplos de 4 bytes y los números en big-endian.
// Escribirlo a mano (en vez de usar una librería) evita pedir memoria en cada
// envío, lo que a 100 Hz importa.
#pragma once
#include <Arduino.h>

class OscWriter {
 public:
  static constexpr size_t CAPACITY = 1400;   // cabe en un solo paquete Wi-Fi

  void reset() { len_ = 0; overflow_ = false; inBundle_ = false; }

  // Empieza un bundle. Los mensajes que agregues después quedan dentro.
  void beginBundle();

  // Mensaje con un valor float (lo más común para sensores).
  void addFloat(const char* address, float v);
  // Mensaje con un valor int.
  void addInt(const char* address, int32_t v);

  // Mensaje con varios argumentos: beginMessage(dir, ",sis") + push... + endMessage()
  // Ojo: después de beginBundle() todo mensaje se agrega al bundle. Para un
  // mensaje suelto, llama reset() antes de beginMessage().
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

// Vista de un mensaje recibido (apunta dentro del buffer del paquete).
struct OscMessage {
  const char* address = nullptr;
  const char* tags = nullptr;       // sin la coma inicial: "if" = int, float
  static constexpr int MAX_ARGS = 8;
  const uint8_t* args[MAX_ARGS] = {};
  int argCount = 0;

  bool is(const char* addr) const { return address && strcmp(address, addr) == 0; }
  char type(int i) const { return (i < argCount) ? tags[i] : 0; }
  int32_t getInt(int i, int32_t def = 0) const;
  float getFloat(int i, float def = 0) const;   // acepta int o float
  const char* getString(int i, const char* def = "") const;
};

// Lee un paquete (mensaje suelto o bundle) y llama a onMessage por cada mensaje.
// Devuelve false si el paquete está mal formado.
using OscHandler = void (*)(const OscMessage& msg, void* ctx);
bool oscParse(const uint8_t* data, size_t len, OscHandler onMessage, void* ctx);
