#include "imgui.h"
#include "math/vector.hpp"
#include "physics/rigidbody.hpp"
#include "raylib.h"
#include "rlImGui.h"

int main() {
  const int screenWidth = 1200;
  const int screenHeight = 900;
  const float ballRadius = 50;

  InitWindow(screenWidth, screenHeight, "winder");
  SetTargetFPS(60);
  rlImGuiSetup(true);

  float t = GetTime();

  const math::Vector2<float> gravityForce = {0.0, 800};
  RigidBody2 ballObj(math::Vector2<float>{10, (float)screenHeight / 2},
                     math::Vector2<float>{0, 0}, gravityForce, t, 1.0);

  RigidBody2 ballObj2(
      math::Vector2<float>{(float)screenWidth / 2, (float)screenHeight / 2},
      math::Vector2<float>{0, 0}, gravityForce, t, 1.0);

  float ak = 5.0;
  float vk = 1.0;

  while (!WindowShouldClose()) {
    BeginDrawing();
    ClearBackground(YELLOW);

    rlImGuiBegin();

    ImGui::GetIO().IniFilename = nullptr;
    ImGui::Begin("ball");
    ImGui::Text("xpos: %f", ballObj.position.x);
    ImGui::Text("xvel: %f", ballObj.velocity.x);
    ImGui::End();

    ImGui::Begin("constants");
    ImGui::SliderFloat("accel", &ak, 0.0, 10);
    ImGui::SliderFloat("vel", &vk, 0.0, 5);
    ImGui::End();

    rlImGuiEnd();

    Vector2 mousePos = GetMousePosition();
    math::Vector2<float> accel =
        math::Vector2<float>{mousePos.x, mousePos.y} - ballObj.position;
    accel *= ak;
    accel -= vk * ballObj.velocity;
    ballObj.add_force(accel);

    math::Vector2<float> accel2 =
        math::Vector2<float>{(float)screenWidth / 2, (float)screenHeight / 2} -
        ballObj2.position;
    accel2 *= ak;
    accel2 -= vk * ballObj2.velocity;
    ballObj2.add_force(accel2);

    ballObj.add_force(gravityForce);
    // ballObj2.add_force(gravityForce);

    ballObj.time_step(GetTime());
    ballObj2.time_step(GetTime());

    math::Vector2<float> dist = ballObj2.position - ballObj.position;
    if (dist.lengthSquared() <= 4 * ballRadius * ballRadius) {
      dist = dist.normalize();
      float v1 = dot(ballObj.velocity, dist);
      float v2 = dot(ballObj2.velocity, dist);
      ballObj2.velocity += (v1 - v2) * dist;
      ballObj.velocity += (v2 - v1) * dist;
    }

    DrawCircleV(Vector2{ballObj.position.x, ballObj.position.y}, ballRadius,
                BLACK);
    DrawCircleV(Vector2{ballObj2.position.x, ballObj2.position.y}, ballRadius,
                BLACK);
    EndDrawing();
  }
  CloseWindow();

  return 0;
}
