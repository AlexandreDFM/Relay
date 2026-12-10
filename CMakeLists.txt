cmake_minimum_required(VERSION 3.25)

project(Relay LANGUAGES CXX)

# Relay WebSocket server (backend/). The frontend is an Expo app built with pnpm.
add_subdirectory(backend)
