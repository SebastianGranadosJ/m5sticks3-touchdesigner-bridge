#include "fusion.h"

static constexpr float RAD2DEG = 57.29577951f;

static float invSqrt(float v) { return 1.0f / sqrtf(v); }

// S. Madgwick's algorithm (2010), IMU variant without magnetometer.
void Madgwick::update(float gx, float gy, float gz, float ax, float ay, float az, float dt) {
  float q0 = q_.w, q1 = q_.x, q2 = q_.y, q3 = q_.z;

  // Quaternion rate of change from the gyroscope
  float qDot1 = 0.5f * (-q1 * gx - q2 * gy - q3 * gz);
  float qDot2 = 0.5f * ( q0 * gx + q2 * gz - q3 * gy);
  float qDot3 = 0.5f * ( q0 * gy - q1 * gz + q3 * gx);
  float qDot4 = 0.5f * ( q0 * gz + q1 * gy - q2 * gx);

  // Accelerometer correction (if the reading is valid)
  if (!(ax == 0.0f && ay == 0.0f && az == 0.0f)) {
    float r = invSqrt(ax * ax + ay * ay + az * az);
    ax *= r; ay *= r; az *= r;

    float _2q0 = 2.0f * q0, _2q1 = 2.0f * q1, _2q2 = 2.0f * q2, _2q3 = 2.0f * q3;
    float _4q0 = 4.0f * q0, _4q1 = 4.0f * q1, _4q2 = 4.0f * q2;
    float _8q1 = 8.0f * q1, _8q2 = 8.0f * q2;
    float q0q0 = q0 * q0, q1q1 = q1 * q1, q2q2 = q2 * q2, q3q3 = q3 * q3;

    // Gradient of the error between estimated and measured gravity
    float s0 = _4q0 * q2q2 + _2q2 * ax + _4q0 * q1q1 - _2q1 * ay;
    float s1 = _4q1 * q3q3 - _2q3 * ax + 4.0f * q0q0 * q1 - _2q0 * ay - _4q1 + _8q1 * q1q1 + _8q1 * q2q2 + _4q1 * az;
    float s2 = 4.0f * q0q0 * q2 + _2q0 * ax + _4q2 * q3q3 - _2q3 * ay - _4q2 + _8q2 * q1q1 + _8q2 * q2q2 + _4q2 * az;
    float s3 = 4.0f * q1q1 * q3 - _2q1 * ax + 4.0f * q2q2 * q3 - _2q2 * ay;
    float n = s0 * s0 + s1 * s1 + s2 * s2 + s3 * s3;
    if (n > 0.0f) {
      r = invSqrt(n);
      qDot1 -= beta_ * s0 * r;
      qDot2 -= beta_ * s1 * r;
      qDot3 -= beta_ * s2 * r;
      qDot4 -= beta_ * s3 * r;
    }
  }

  q0 += qDot1 * dt; q1 += qDot2 * dt; q2 += qDot3 * dt; q3 += qDot4 * dt;
  float r = invSqrt(q0 * q0 + q1 * q1 + q2 * q2 + q3 * q3);
  q_.w = q0 * r; q_.x = q1 * r; q_.y = q2 * r; q_.z = q3 * r;
}

// StickS3 axes (screen facing up, nose = screen end):
//   +X = right, +Y = nose, +Z = out of the screen (up).
// Aircraft-style angles, in yaw (Z) -> pitch (X) -> roll (Y) order:
//   pitch = nose up (+) / down (-)    (rotation around X)
//   roll  = right wing down (+)        (rotation around Y, the long axis)
//   yaw   = turn right (+)             (rotation around Z)
// They are computed from the quaternion's rotation matrix R (stick -> world):
//   R = Rz(yaw) * Rx(pitch) * Ry(roll)
// Note: with the nose almost vertical (pitch ≈ ±90°) roll and yaw become
// unstable ("gimbal lock"); the quaternion does not have that problem.

float Madgwick::roll() const {
  const Quat& q = q_;
  float r20 = 2.0f * (q.x * q.z - q.w * q.y);
  float r22 = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
  return atan2f(-r20, r22) * RAD2DEG;
}

float Madgwick::pitch() const {
  const Quat& q = q_;
  float r21 = 2.0f * (q.y * q.z + q.w * q.x);
  if (r21 > 1.0f) r21 = 1.0f;
  if (r21 < -1.0f) r21 = -1.0f;
  return asinf(r21) * RAD2DEG;
}

// "Math" yaw: positive to the left (counter-clockwise seen from above).
float Madgwick::rawYawRad() const {
  const Quat& q = q_;
  float r01 = 2.0f * (q.x * q.y - q.w * q.z);
  float r11 = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);
  return atan2f(-r01, r11);
}

float Madgwick::yaw() const {
  float y = rawYawRad() - yawOffset_;
  // wrap to -180..180
  if (y > M_PI) y -= 2.0f * M_PI;
  if (y < -M_PI) y += 2.0f * M_PI;
  return -y * RAD2DEG;   // sign flipped: turning right = positive
}

Quat Madgwick::qZeroed() const {
  // rotation of -yawOffset around Z, applied before (on the left of) q
  float h = -0.5f * yawOffset_;
  float cw = cosf(h), sz = sinf(h);
  const Quat& q = q_;
  Quat o;
  o.w = cw * q.w - sz * q.z;
  o.x = cw * q.x - sz * q.y;
  o.y = cw * q.y + sz * q.x;
  o.z = cw * q.z + sz * q.w;
  return o;
}

void Madgwick::gravity(float& x, float& y, float& z) const {
  const Quat& q = q_;
  x = 2.0f * (q.x * q.z - q.w * q.y);
  y = 2.0f * (q.w * q.x + q.y * q.z);
  z = q.w * q.w - q.x * q.x - q.y * q.y + q.z * q.z;
}
