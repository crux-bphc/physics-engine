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
  const math::Vector2<float> gravityForce = {0.0, 800};
  RigidBody2 ballObj(
      math::Vector2<float>{(float)screenWidth / 2, (float)screenHeight / 5},
      math::Vector2<float>{0, 0}, gravityForce, t, 1.0);

  while (!WindowShouldClose()) {
    BeginDrawing();
    ClearBackground(YELLOW);

    rlImGuiBegin();

    ImGui::GetIO().IniFilename = nullptr;
    ImGui::Begin("ball");
    ImGui::Text("ypos: %f", ballObj.position.y);
    ImGui::Text("yvel: %f", ballObj.velocity.y);
    ImGui::End();

    rlImGuiEnd();
    ballObj.add_force(gravityForce);
    ballObj.time_step(GetTime());
    ballObj.position.y = std::min((float)screenHeight, ballObj.position.y);

    DrawCircleV(Vector2{ballObj.position.x, ballObj.position.y}, 50, BLACK);
    EndDrawing();
  }
  CloseWindow();

  return 0;
}
