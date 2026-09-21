#include <math/vector.hpp>

class RigidBody2 {
public:
  math::Vector2<float> position, velocity, forceAccumulator;
  float time, invMass;

  RigidBody2(math::Vector2<float> pos, math::Vector2<float> vel,
             math::Vector2<float> force, float t, float inverse_mass)
      : position(pos), velocity(vel), time(t), invMass(inverse_mass) {
    forceAccumulator = force;
  }

  void add_force(math::Vector2<float> force) { forceAccumulator += force; }

  void time_step(float t) {
    float dt = (t - time);
    if (dt < 0.0)
      return;
    velocity = velocity + (forceAccumulator * invMass) * (t - time);
    position = position + velocity * (t - time);
    time = t;
    forceAccumulator = {0, 0};
  }
};
