// Sensor fusion with the Madgwick filter (6-axis version).
//
// The idea, in short:
//  - The gyroscope says how much the stick rotated at each instant. It is
//    smooth and fast, but if you only add up rotations the error accumulates
//    (drift).
//  - The accelerometer, when the stick is not moving much, says where "down"
//    is (gravity). It is noisy, but its error does not accumulate.
//  - Madgwick integrates the gyroscope and slowly corrects it with the
//    accelerometer. beta = how much it trusts the accelerometer (higher =
//    corrects faster but jitters more).
//
// The accelerometer corrects pitch and roll, but NOT yaw (turning around the
// vertical axis does not change where gravity is). Without a magnetometer yaw
// drifts slowly: that is why zeroYaw() exists, to set the "front" with a button.
#pragma once
#include <math.h>

struct Quat {
  float w = 1, x = 0, y = 0, z = 0;
};

class Madgwick {
 public:
  void setBeta(float b) { beta_ = b; }

  // gx,gy,gz in rad/s; ax,ay,az in any unit (normalized); dt in s.
  void update(float gx, float gy, float gz, float ax, float ay, float az, float dt);

  const Quat& q() const { return q_; }

  // Aircraft-style angles in degrees (see fusion.cpp for the axes):
  // pitch = nose up +, roll = right wing down +, yaw = turn right +.
  // Yaw already has zeroYaw() applied.
  float roll() const;
  float pitch() const;
  float yaw() const;

  // Quaternion with yaw already re-centered.
  Quat qZeroed() const;

  // Estimated gravity in the stick frame (in g): subtract it from the
  // accelerometer to get "linear" acceleration (motion only).
  void gravity(float& x, float& y, float& z) const;

  // Takes the current yaw as the new zero.
  void zeroYaw() { yawOffset_ = rawYawRad(); }

 private:
  float rawYawRad() const;
  Quat q_;
  float beta_ = 0.1f;
  float yawOffset_ = 0;
};
