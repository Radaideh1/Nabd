// SPDX-License-Identifier: GPL-3.0-or-later
// Three numbers of a direction, and four of a rotation. A program writes the first
// one as imu::Vector<3>.

struct imu {
  struct Vector {
    Vector() { }
    Vector(double a, double b, double c) {
      a_ = a;
      b_ = b;
      c_ = c;
    }
    double x() { return a_; }
    double y() { return b_; }
    double z() { return c_; }
    double magnitude() { return sqrt(a_ * a_ + b_ * b_ + c_ * c_); }
    double a_ = 0, b_ = 0, c_ = 0;
  };

  struct Quaternion {
    Quaternion() { }
    Quaternion(double w, double x, double y, double z) {
      w_ = w;
      x_ = x;
      y_ = y;
      z_ = z;
    }
    double w() { return w_; }
    double x() { return x_; }
    double y() { return y_; }
    double z() { return z_; }
    double magnitude() { return sqrt(w_ * w_ + x_ * x_ + y_ * y_ + z_ * z_); }
    // Radians around z, y and x.
    Vector toEuler() {
      return Vector(atan2(2 * (x_ * y_ + z_ * w_), x_ * x_ - y_ * y_ - z_ * z_ + w_ * w_),
                    asin(constrain(-2 * (x_ * z_ - y_ * w_), -1.0, 1.0)),
                    atan2(2 * (y_ * z_ + x_ * w_), z_ * z_ - x_ * x_ - y_ * y_ + w_ * w_));
    }
    double w_ = 1, x_ = 0, y_ = 0, z_ = 0;
  };
};
