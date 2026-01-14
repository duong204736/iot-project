# IoT Backend — Documentation

**Purpose**
- Small NestJS-based backend for controlling IoT devices via MQTT.
- Provides account management (register/login), device pairing (via MQTT pair code), device listing, and control of two entities per device: a Relay (on/off) and an LED with brightness (0-255).

**Quick Start**
- Install dependencies: `npm install`
- Start the server: `npm run start:dev` (defaults to port 3000)

Environment variables
- `MQTT_URL` — MQTT broker URL (default: `mqtt://localhost:1883`)
- `JWT_SECRET` — JWT signing secret (default: `changeme`)
- `PORT` — port for the HTTP server (server currently listens on 3000 by code)

Storage
- Data is persisted as JSON files in the `data/` folder inside the backend project:
  - `data/users.json` — registered users (id, username, password) — created/updated by the server.
  - `data/devices.json` — devices and pair codes and last-known state.

MQTT topics
- Subscribed:
  - `pair_code` — devices will post pairing announcements here. Expected payload: JSON {"deviceId":"<id>","code":"<pair-secret>"}.
  - `devices/{deviceId}/state` — devices publish their current state here. Expected payload: JSON {"relay": true|false, "led": <number>}.
- Published by backend (commands to device):
  - `devices/{deviceId}/set` — backend publishes command objects, e.g. {"relay": true} or {"led": 128}.

API (HTTP)
All endpoints are served from the same server (frontend static files are served from `/public`).

- POST /auth/register
  - Body: { "username": "string", "password": "string" }
  - Response: created user object (id and username). Users are persisted to `data/users.json`.

- POST /auth/login
  - Body: { "username": "string", "password": "string" }
  - Response: { "access_token": "<jwt>" } on success; use this token in `Authorization: Bearer <token>` for protected endpoints.

- GET /devices
  - Protected (requires Bearer token)
  - Response: array of devices owned by the authenticated user. Each device object:
    - id: string
    - ownerId: string | null
    - secret: string (pair secret) | undefined
    - state: { relay: boolean, led: number }

- POST /devices/pair
  - Protected
  - Body: { "code": "<pair-code>" }
  - Behavior: backend maps the `code` to a deviceId (set when a device announces on `pair_code`) and assigns the device to the authenticated user. Persists `data/devices.json`.
  - Response: paired device object or { error: 'Invalid code' }.

- DELETE /devices/:id
  - Protected
  - Behavior: deletes the device from the server storage if owned by the authenticated user; saves `data/devices.json`.
  - Response: { success: true|false }

- PUT /devices/:id/relay
  - Protected
  - Body: { "on": true|false }
  - Behavior: updates device state in memory and publishes `{ "relay": <on> }` to `devices/{id}/set`.
  - Response: updated state object (relay, led) or { error }.

- PUT /devices/:id/led
  - Protected
  - Body: { "brightness": <number 0-255> }
  - Behavior: updates device `led` value (clamped to 0-255); publishing `{ "led": <value> }` to `devices/{id}/set`. If brightness is 0, Relay may be set to false in local state.
  - Response: updated state object (relay, led) or { error }.

Frontend
- A minimal SPA is served from the backend root (`/`) and lives under `public/`:
  - `public/index.html` — root page with a small navigation and app container
  - `public/app.js` — frontend logic: register, login, pair, list, control devices
  - `public/style.css` — styles

Examples (curl)
- Register:
```
curl -X POST http://localhost:3000/auth/register -H 'Content-Type: application/json' -d '{"username":"alice","password":"secret"}'
```
- Login:
```
curl -X POST http://localhost:3000/auth/login -H 'Content-Type: application/json' -d '{"username":"alice","password":"secret"}'
```
- List devices (replace <token>):
```
curl -H "Authorization: Bearer <token>" http://localhost:3000/devices
```
- Pair device:
```
curl -X POST -H "Authorization: Bearer <token>" -H 'Content-Type: application/json' -d '{"code":"PAIR123"}' http://localhost:3000/devices/pair
```
- Set relay on:
```
curl -X PUT -H "Authorization: Bearer <token>" -H 'Content-Type: application/json' -d '{"on":true}' http://localhost:3000/devices/<deviceId>/relay
```

Notes & next steps
- Currently the users' passwords are stored in plaintext inside `data/users.json` — replace with hashed passwords before production.
- For persistence scaling use a proper DB (Postgres, MongoDB) and replace the in-memory Maps with DB queries.
- Add input validation and improved error responses as needed.

File references
- Main server: `src/main.ts`
- Auth: `src/auth/*`
- Devices: `src/devices/*`
- MQTT integration: `src/mqtt/mqtt.service.ts`
- Frontend: `public/index.html`, `public/app.js`, `public/style.css`
- Data files: `data/users.json`, `data/devices.json`
