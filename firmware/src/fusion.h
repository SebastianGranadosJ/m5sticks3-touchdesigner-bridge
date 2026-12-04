// Fusión de sensores con el filtro de Madgwick (versión de 6 ejes).
//
// La idea, en simple:
//  - El giroscopio dice cuánto giró el stick en cada instante. Es suave y
//    rápido, pero si solo sumas giros, el error se acumula (deriva).
//  - El acelerómetro, cuando el stick no se mueve mucho, dice dónde está
//    "abajo" (la gravedad). Es ruidoso, pero no se acumula.
//  - Madgwick usa el giroscopio y corrige poco a poco con el acelerómetro.
//    beta = cuánto confía en el acelerómetro (más alto = corrige más rápido
//    pero tiembla más).
//
// El acelerómetro corrige pitch y roll, pero NO el yaw (girar sobre el eje
// vertical no cambia dónde está la gravedad). Sin magnetómetro, el yaw deriva
// lentamente: por eso existe zeroYaw() para fijar el "frente" con un botón.
#pragma once
#include <math.h>

struct Quat {
  float w = 1, x = 0, y = 0, z = 0;
};

class Madgwick {
 public:
  void setBeta(float b) { beta_ = b; }

  // gx,gy,gz en rad/s; ax,ay,az en cualquier unidad (se normaliza); dt en s.
  void update(float gx, float gy, float gz, float ax, float ay, float az, float dt);

  const Quat& q() const { return q_; }

  // Ángulos en grados, tipo avión (ver fusion.cpp para los ejes):
  // pitch = nariz arriba +, roll = ala derecha abajo +, yaw = a la derecha +.
  // El yaw ya trae aplicado zeroYaw().
  float roll() const;
  float pitch() const;
  float yaw() const;

  // Cuaternión con el yaw ya re-centrado.
  Quat qZeroed() const;

  // Gravedad estimada en el marco del stick (en g): sirve para quitarla del
  // acelerómetro y obtener la aceleración "lineal" (solo el movimiento).
  void gravity(float& x, float& y, float& z) const;

  // Toma el yaw actual como el nuevo cero.
  void zeroYaw() { yawOffset_ = rawYawRad(); }

 private:
  float rawYawRad() const;
  Quat q_;
  float beta_ = 0.1f;
  float yawOffset_ = 0;
};
