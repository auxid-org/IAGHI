// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

// A window of SDL for the examples. Include it before the imports.

#pragma once

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <utility>

class Window
{
  public:
  static constexpr int WIDTH = 800;
  static constexpr int HEIGHT = 600;

  explicit Window(const char *title)
  {
    if (SDL_Init(SDL_INIT_VIDEO))
      m_window = SDL_CreateWindow(title, WIDTH, HEIGHT, SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);
  }

  Window(const Window &) = delete;
  auto operator=(const Window &) -> Window & = delete;

  ~Window()
  {
    SDL_DestroyWindow(m_window);
    SDL_Quit();
  }

  // Null if it failed. SDL_GetError() knows why.
  [[nodiscard]] auto handle() const -> SDL_Window *
  {
    return m_window;
  }

  // For DeviceOptions::create_surface, with handle() as the user data.
  static auto create_surface(void *instance, void *window) -> void *
  {
    VkSurfaceKHR surface{};
    if (!SDL_Vulkan_CreateSurface(static_cast<SDL_Window *>(window), static_cast<VkInstance>(instance), nullptr,
                                  &surface))
      return nullptr;
    return surface;
  }

  // False once somebody has closed it or pressed Escape.
  auto handle_events() -> bool
  {
    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
      if (event.type == SDL_EVENT_QUIT ||
          (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE))
        return false;
      if (event.type == SDL_EVENT_WINDOW_RESIZED)
        m_has_new_size = true;
    }
    return true;
  }

  // Whether the size has changed since the last call.
  [[nodiscard]] auto take_new_size(int &width, int &height) -> bool
  {
    SDL_GetWindowSizeInPixels(m_window, &width, &height);
    return std::exchange(m_has_new_size, false) && width > 0 && height > 0;
  }

  private:
  SDL_Window *m_window{};
  bool m_has_new_size{false};
};
