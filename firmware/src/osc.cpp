#include "osc.h"

// ------------------------------------------------------------------ escritura

void OscWriter::putBytes(const void* p, size_t n) {
  if (len_ + n > CAPACITY) { overflow_ = true; return; }
  memcpy(buf_ + len_, p, n);
  len_ += n;
}

void OscWriter::putPad() {
  while (len_ % 4) {
    if (len_ >= CAPACITY) { overflow_ = true; return; }
    buf_[len_++] = 0;
  }
}

// Cadena OSC: texto + '\0' + relleno hasta múltiplo de 4
void OscWriter::putString(const char* s) {
  putBytes(s, strlen(s) + 1);
  putPad();
}

void OscWriter::putU32(uint32_t v) {
  uint8_t b[4] = { uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v) };
  putBytes(b, 4);
}

void OscWriter::beginBundle() {
  reset();
  putString("#bundle");
  putU32(0);   // marca de tiempo 0x0000000000000001 = "procesar ya"
  putU32(1);
  inBundle_ = true;
}

void OscWriter::beginMessage(const char* address, const char* typeTags) {
  if (inBundle_) {
    sizePos_ = len_;
    putU32(0);   // tamaño del mensaje: se completa en endMessage()
  } else {
    reset();
  }
  putString(address);
  putString(typeTags);
}

void OscWriter::pushInt(int32_t v) { putU32(uint32_t(v)); }

void OscWriter::pushFloat(float v) {
  uint32_t u;
  memcpy(&u, &v, 4);
  putU32(u);
}

void OscWriter::pushString(const char* s) { putString(s); }

void OscWriter::endMessage() {
  if (!inBundle_ || overflow_) return;
  uint32_t size = len_ - sizePos_ - 4;
  buf_[sizePos_ + 0] = size >> 24;
  buf_[sizePos_ + 1] = size >> 16;
  buf_[sizePos_ + 2] = size >> 8;
  buf_[sizePos_ + 3] = size;
}

void OscWriter::addFloat(const char* address, float v) {
  beginMessage(address, ",f");
  pushFloat(v);
  endMessage();
}

void OscWriter::addInt(const char* address, int32_t v) {
  beginMessage(address, ",i");
  pushInt(v);
  endMessage();
}

// ------------------------------------------------------------------ lectura

static uint32_t readU32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

int32_t OscMessage::getInt(int i, int32_t def) const {
  switch (type(i)) {
    case 'i': return int32_t(readU32(args[i]));
    case 'f': return int32_t(getFloat(i));
    case 'T': return 1;
    case 'F': return 0;
    default:  return def;
  }
}

float OscMessage::getFloat(int i, float def) const {
  switch (type(i)) {
    case 'f': { uint32_t u = readU32(args[i]); float f; memcpy(&f, &u, 4); return f; }
    case 'i': return float(int32_t(readU32(args[i])));
    case 'T': return 1;
    case 'F': return 0;
    default:  return def;
  }
}

const char* OscMessage::getString(int i, const char* def) const {
  return (type(i) == 's') ? reinterpret_cast<const char*>(args[i]) : def;
}

// Longitud de una cadena OSC con su relleno, o 0 si no termina dentro del buffer.
static size_t paddedStrLen(const uint8_t* p, size_t max) {
  size_t n = 0;
  while (n < max && p[n] != 0) n++;
  if (n >= max) return 0;
  return (n + 4) & ~size_t(3);
}

static bool parseMessage(const uint8_t* p, size_t len, OscHandler cb, void* ctx) {
  OscMessage m;
  size_t addrLen = paddedStrLen(p, len);
  if (!addrLen || p[0] != '/') return false;
  m.address = reinterpret_cast<const char*>(p);
  size_t pos = addrLen;

  if (pos >= len || p[pos] != ',') {   // mensaje sin argumentos ni etiquetas
    m.tags = "";
    cb(m, ctx);
    return true;
  }
  size_t tagLen = paddedStrLen(p + pos, len - pos);
  if (!tagLen) return false;
  m.tags = reinterpret_cast<const char*>(p + pos + 1);
  pos += tagLen;

  for (const char* t = m.tags; *t && m.argCount < OscMessage::MAX_ARGS; t++) {
    m.args[m.argCount] = p + pos;
    switch (*t) {
      case 'i': case 'f': pos += 4; break;
      case 'h': case 'd': case 't': pos += 8; break;
      case 's': case 'S': {
        size_t sl = paddedStrLen(p + pos, len - pos);
        if (!sl) return false;
        pos += sl;
        break;
      }
      case 'T': case 'F': case 'N': case 'I': break;   // sin datos
      default: return false;                           // tipo no soportado
    }
    if (pos > len) return false;
    m.argCount++;
  }
  cb(m, ctx);
  return true;
}

bool oscParse(const uint8_t* data, size_t len, OscHandler cb, void* ctx) {
  if (len < 4) return false;
  if (len >= 16 && memcmp(data, "#bundle", 8) == 0) {
    size_t pos = 16;   // "#bundle\0" + marca de tiempo
    while (pos + 4 <= len) {
      uint32_t size = readU32(data + pos);
      pos += 4;
      if (size > len - pos) return false;
      if (!oscParse(data + pos, size, cb, ctx)) return false;
      pos += size;
    }
    return true;
  }
  return parseMessage(data, len, cb, ctx);
}
