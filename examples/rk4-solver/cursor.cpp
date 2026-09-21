#include "imgui.h"
#include "math/vector.hpp"
#include "physics/rigidbody.hpp"
#include "raylib.h"
#include "rlImGui.h"

int main() {
  const int screenWidth = 1200;
  const int screenHeight = 900;
  InitWindow(screenWidth, screenHeight, "winder");
  SetTargetFPS(60);

  rlImGuiSetup(true);

  float t = GetTime();
  RigidBody2 ballObj(math::Vector2<float>{10, (float)screenHeight / 2},
                     math::Vector2<float>{0, 0}, math::Vector2<float>{0, 0}, t,
                     1.0);

  RigidBody2 ballObj2(math::Vector2<float>{20, (float)screenHeight / 2},
                      math::Vector2<float>{0, 0}, math::Vector2<float>{0, 0}, t,
                      1.0);

  float ak = 5.0;
  float vk = 5.0;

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
    ImGui::SliderFloat("accel", &ak, 0.0, 5);
    ImGui::SliderFloat("vel", &vk, 0.0, 5);
    ImGui::End();

    Vector2 mousePos = GetMousePosition();
    math::Vector2<float> accel =
        math::Vector2<float>{mousePos.x, mousePos.y} - ballObj.position;
    accel *= ak;
    accel -= vk * ballObj.velocity;
    ballObj.add_force(accel);
    math::Vector2<float> accel2 = ballObj.position - ballObj2.position;
    accel2 *= ak;
    accel2 -= vk * ballObj2.velocity;
    ballObj2.add_force(accel2);
    ballObj.time_step(GetTime());
    ballObj2.time_step(GetTime());

    rlImGuiEnd();

    DrawCircleV(Vector2{ballObj.position.x, ballObj.position.y}, 50, BLACK);
    DrawCircleV(Vector2{ballObj2.position.x, ballObj2.position.y}, 50, BLACK);
    EndDrawing();
  }
  CloseWindow();

  return 0;
}
