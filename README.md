#  UAV Telemetry System

A full-stack, real-time telemetry monitoring system for Unmanned Aerial Vehicles. Built with a microservices architecture.

## Architecture
The project consists of three containerized components:
1. **C++ Telemetry Backend:** An asynchronous server built with `Boost.Asio`. Receives high-frequency UDP telemetry packets, caches state using a thread-safe `shared_mutex` pool, and distributes data to clients via WebSockets.
2. **React Dashboard:** A real-time frontend mapping interface connecting via WebSocket to render live drone positions and battery alerts.
3. **UAV Traffic Simulator:** A C++ utility that simulates drone flight paths and battery drain, blasting UDP packets to stress-test the backend.

## Quick Start
The entire stack is Dockerized for a zero-configuration launch.

```bash

git clone [https://github.com/bragiin/drone-system.git](https://github.com/bragiin/drone-system.git)
cd drone-system


docker compose up --build